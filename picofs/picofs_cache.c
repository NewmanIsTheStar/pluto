/**
 * Copyright (c) 2025 NewmanIsTheStar
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <fcntl.h> 
#include <string.h>
#include "pico/flash.h"
#include <hardware/flash.h>
#include "FreeRTOS.h"
#include "picofs.h"

//prototypes
int picofs_fd_new(int fd, int flags, char *name);
int picofs_find_file_in_flash(const char *filename, uint8_t fid, FILE_TRAILER_T **trailer);


// external variables
extern PICOFS_FD_T custom_fds[FS_MAX_FILE_DESCRIPTORS];
extern FILE_STATUS_T picofs_files[FS_NUM_FID]; 

// global variable


//static variables

/*!
 * \brief Allocate RAM cache (and flash reservation for large files) for file writes
 *
 * \param fd          file descriptor index
 * \param flags       open flags
 * \param known_size  expected file size in bytes (0 if unknown)
 * \return 0 on success, negative error code on failure
 */
int picofs_cache_allocate(int fd, int flags, size_t known_size)
{
    if (!((fd >= 0) && (fd < FS_MAX_FILE_DESCRIPTORS)))
    {
        return -1;
    }

    if (!known_size && !(flags & O_TRUNC))
    {
        // use existing file size (already includes 32-byte trailer + any tail padding)
        known_size = custom_fds[fd].flash_file_len;
    }

    // allocate RAM cache (and pre-allocate flash if known_size exceeds cache threshold)
    return picofs_cache_realloc(fd, known_size, FS_ERASED_CELL_VALUE);
}

/*!
 * \brief Expand RAM cache by one 4KB sector
 *
 * \param fd     file descriptor index
 * \return 0 on success, negative error code on failure
 */
int picofs_cache_expand(int fd)
{
    if ((fd < 0) || (fd >= FS_MAX_FILE_DESCRIPTORS) || !custom_fds[fd].in_use)
    {
        return -1;
    }

    // Target one 4KB sector larger than current cache_len
    size_t target_cache_size = ((custom_fds[fd].cache_len / FS_SECTOR_SIZE) + 1u) * FS_SECTOR_SIZE;

    // Pass the max logical payload that fits inside target_cache_size (reserving room for trailer + max tail pad)
    size_t max_payload = (target_cache_size > (sizeof(FILE_TRAILER_T) + 3u))
                         ? (target_cache_size - sizeof(FILE_TRAILER_T) - 3u)
                         : 0u;

    return picofs_cache_realloc(fd, max_payload, FS_ERASED_CELL_VALUE);
}

/*!
 * \brief Allocate or expand RAM cache (or reserve 64KB-aligned flash for large files)
 *
 * \param fd              file descriptor index
 * \param requested_size  desired logical payload size in bytes
 * \param fill            byte value used to initialize newly allocated cache space
 * \return 0 on success, negative error code on failure
 */
int picofs_cache_realloc(int fd, size_t requested_size, uint8_t fill)
{
    int err = -1;
    size_t new_cache_size = 0;
    uint8_t *new_cache = NULL;
    size_t flash_reservation_size = 0;
    size_t actual_reservation_size = 0;

    // validate file descriptor bounds (must use ||, not &&)
    if ((fd < 0) || (fd >= FS_MAX_FILE_DESCRIPTORS) || !custom_fds[fd].in_use)
    {
        return -1;
    }

    // reject resizing an active large-file stream or actively mmap'd cache
    if (!picofs_cache_contains_entire_file(fd))
    {
        picofs_printf("picofs: ERROR attempted to expand the size of a large file. You must truncate and overwrite the entire file.\n");
        return -3;
    }

    if (custom_fds[fd].mmap_ref_count > 0)
    {
        picofs_printf("picofs: ERROR cannot reallocate cache while mmap is active on fd %d\n", fd);
        return -7;
    }

    // enforce max file size (leaving room for trailer + max 3B tail pad)
    if (requested_size > (FS_MAX_FILE_SIZE - sizeof(FILE_TRAILER_T) - 3u))
    {
        picofs_printf("picofs: ERROR attempted to create a file larger than %d bytes.\n", (int)FS_MAX_FILE_SIZE);
        return -6;
    }

    // include trailer + max tail-padding overhead so regular files always fit their trailer in cache
    size_t required_total = requested_size + sizeof(FILE_TRAILER_T) + 3u;
    new_cache_size = ((required_total + FS_SECTOR_SIZE - 1u) / FS_SECTOR_SIZE) * FS_SECTOR_SIZE;

    if (new_cache_size > FS_FILE_CACHE_MAX)
    {
        if (custom_fds[fd].cache)
        {
            picofs_printf("picofs: WARNING attempted to expand normal file cache beyond %d bytes.\n", (int)FS_FILE_CACHE_MAX);
            return -2;
        }

        // round flash reservation up to a full erase sector boundary so no partial sectors are shared
        flash_reservation_size = ((required_total + FS_SECTOR_SIZE - 1u) / FS_SECTOR_SIZE) * FS_SECTOR_SIZE;

        // use minimal streaming cache window for large files
        new_cache_size = FS_FILE_CACHE_MIN;

        // reserve 64KB-aligned flash for large files (e.g. XIP executables)
        if (!picofs_find_contiguous_free_area(flash_reservation_size, &(custom_fds[fd].flash_reserved_start), &actual_reservation_size, PFS_ALIGN_BLOCK))
        {
            if ((actual_reservation_size >= flash_reservation_size) &&
                ((char *)custom_fds[fd].flash_reserved_start >= FS_START) &&
                ((char *)custom_fds[fd].flash_reserved_start < FS_END))
            {
                custom_fds[fd].flash_reserved_end = custom_fds[fd].flash_reserved_start + flash_reservation_size;
                custom_fds[fd].cache_offset = 0;
                custom_fds[fd].file_status |= STS_EXECUTABLE;
            }
            else
            {
                picofs_printf("picofs_cache_realloc: Internal error. picofs_find_contiguous_free_area returned invalid data\n");
                custom_fds[fd].flash_reserved_start = NULL;
                custom_fds[fd].flash_reserved_end = NULL;
                return -4;
            }
        }
        else
        {
            picofs_printf("picofs_cache_realloc: failed to find a contiguous area of flash with size 0x%zx\n", flash_reservation_size);
            custom_fds[fd].flash_reserved_start = NULL;
            custom_fds[fd].flash_reserved_end = NULL;
            return -4;
        }
    }

    // allocate or resize RAM cache if necessary
    if (new_cache_size && (new_cache_size != custom_fds[fd].cache_len))
    {
        new_cache = pvPortMalloc(new_cache_size);

        if (new_cache)
        {
            if (custom_fds[fd].cache)
            {
                size_t copy_len = (custom_fds[fd].data_len < new_cache_size) ? custom_fds[fd].data_len : new_cache_size;
                if (copy_len > 0)
                {
                    memcpy(new_cache, custom_fds[fd].cache, copy_len);
                }
                if (new_cache_size > copy_len)
                {
                    memset(new_cache + copy_len, fill, new_cache_size - copy_len);
                }

                vPortFree(custom_fds[fd].cache);
            }
            else
            {
                memset(new_cache, fill, new_cache_size);
            }

            custom_fds[fd].cache = new_cache;
            custom_fds[fd].cache_len = new_cache_size;
            custom_fds[fd].data = new_cache;

            if (picofs_cache_contains_entire_file(fd))
            {
                CLIP(custom_fds[fd].data_len, 0, custom_fds[fd].cache_len);
            }

            err = 0;
        }
        else
        {
            picofs_printf("picofs_cache_realloc: failed to allocate new memory while adjusting cache size\n");

            // roll back any large-file flash reservation made in step 3
            if (custom_fds[fd].flash_reserved_start)
            {
                custom_fds[fd].flash_reserved_start = NULL;
                custom_fds[fd].flash_reserved_end = NULL;
                custom_fds[fd].file_status &= ~STS_EXECUTABLE;
            }

            err = -5;
        }
    }
    else if (new_cache_size && (new_cache_size == custom_fds[fd].cache_len))
    {
        err = 0;
    }

    return err;
}

/*!
 * \brief Check if cache holds entire file (false when streaming to a flash reservation)
 *
 * \param fd     file descriptor index
 * \return true if entire file is managed in RAM cache, false if streaming via flash reservation
 */
inline bool picofs_cache_contains_entire_file(int fd)
{
    if ((fd < 0) || (fd >= FS_MAX_FILE_DESCRIPTORS))
    {
        return false;
    }

    if (custom_fds[fd].flash_reserved_start && custom_fds[fd].flash_reserved_end)
    {
        return false;
    }

    return true;
}


/*!
 * \brief Convert an open file from fully cached in RAM to a partially cached large streaming file
 *
 * \param fd                      file descriptor index
 * \param offset                  current write offset (must equal cache_len and be sector-aligned)
 * \param flash_reservation_size  requested flash reservation size in bytes
 * \param flash_alignment         alignment requirement (e.g. PFS_ALIGN_SECTOR or PFS_ALIGN_BLOCK)
 * \return 0 on success, negative error code on failure
 */
int picofs_cache_convert_to_large_file(int fd, size_t offset, size_t flash_reservation_size, PFS_ALIGNMENT_TYPE_T flash_alignment)
{
    uint8_t *new_cache = NULL;
    size_t actual_reservation_size = 0;

    if ((fd < 0) || (fd >= FS_MAX_FILE_DESCRIPTORS) || !custom_fds[fd].in_use)
    {
        return -1;
    }

    if (!picofs_cache_contains_entire_file(fd))
    {
        picofs_printf("picofs: error: file %s is already in large-file mode\n", custom_fds[fd].cache_trailer.name);
        return -1;
    }

    if (custom_fds[fd].mmap_ref_count > 0)
    {
        picofs_printf("picofs: error: cannot convert mmap'd file %s to large file\n", custom_fds[fd].cache_trailer.name);
        return -1;
    }

    picofs_printf("picofs: transitioning file %s from fully cached to partially cached\n", custom_fds[fd].cache_trailer.name);

    if ((offset % FS_PAGE_SIZE) != 0)
    {
        picofs_printf("picofs: error: conversion to large file at non-page boundary. aborted.\n");
        return -1;
    }

    if ((offset % FS_SECTOR_SIZE) != 0)
    {
        picofs_printf("picofs: error: conversion to large file at non-sector boundary. aborted.\n");
        return -2;
    }

    if (offset != custom_fds[fd].cache_len)
    {
        picofs_printf("picofs: error: conversion to large file when cache is neither full nor empty. aborted.\n");
        return -3;
    }

    // round reservation up to a full sector boundary and ensure room for existing offset + new data + trailer
    size_t min_required = offset + FS_FILE_CACHE_MIN + sizeof(FILE_TRAILER_T) + 3u;
    if (flash_reservation_size < min_required)
    {
        flash_reservation_size = min_required;
    }
    flash_reservation_size = ((flash_reservation_size + FS_SECTOR_SIZE - 1u) / FS_SECTOR_SIZE) * FS_SECTOR_SIZE;

    if (flash_reservation_size > FS_MAX_FILE_SIZE)
    {
        picofs_printf("picofs: error: requested reservation exceeds FS_MAX_FILE_SIZE\n");
        return -4;
    }

    // allocate minimal streaming cache BEFORE modifying flash so OOM fails cleanly
    new_cache = pvPortMalloc(FS_FILE_CACHE_MIN);
    if (!new_cache)
    {
        picofs_printf("picofs: error: failed to allocate minimal cache for large file conversion\n");
        return -5;
    }

    // Reserve contiguous flash
    if (picofs_find_contiguous_free_area(flash_reservation_size, &(custom_fds[fd].flash_reserved_start), &actual_reservation_size, flash_alignment) != 0)
    {
        picofs_printf("picofs_cache_convert_to_large_file: failed to find contiguous flash of size 0x%zx\n", flash_reservation_size);
        vPortFree(new_cache);
        custom_fds[fd].flash_reserved_start = NULL;
        custom_fds[fd].flash_reserved_end = NULL;
        return -4;
    }

    if ((actual_reservation_size < flash_reservation_size) ||
        ((char *)custom_fds[fd].flash_reserved_start < FS_START) ||
        ((char *)custom_fds[fd].flash_reserved_start >= FS_END))
    {
        picofs_printf("picofs_cache_convert_to_large_file: invalid free area returned\n");
        vPortFree(new_cache);
        custom_fds[fd].flash_reserved_start = NULL;
        custom_fds[fd].flash_reserved_end = NULL;
        return -4;
    }

    uint32_t prev_status = custom_fds[fd].file_status;
    custom_fds[fd].flash_reserved_end = custom_fds[fd].flash_reserved_start + flash_reservation_size;
    custom_fds[fd].cache_offset = 0;

    if (flash_alignment == PFS_ALIGN_BLOCK)
    {
        custom_fds[fd].file_status |= STS_EXECUTABLE;
    }

    if (offset > 0)
    {
        // flush existing RAM cache contents to the start of the flash reservation
        if (picofs_flash_program((char *)custom_fds[fd].flash_reserved_start,
                                 (char *)custom_fds[fd].cache,
                                 offset) != 0)
        {
            picofs_printf("picofs_cache_convert_to_large_file: flash program failed\n");
            vPortFree(new_cache);
            custom_fds[fd].flash_reserved_start = NULL;
            custom_fds[fd].flash_reserved_end = NULL;
            custom_fds[fd].file_status = prev_status;
            return -6;
        }
    }

    // shift cache window to `offset` and swap in the minimal streaming buffer
    custom_fds[fd].cache_offset = offset;

    if (custom_fds[fd].cache)
    {
        vPortFree(custom_fds[fd].cache);
    }

    custom_fds[fd].cache = new_cache;
    custom_fds[fd].cache_len = FS_FILE_CACHE_MIN;
    custom_fds[fd].data = new_cache;
    memset(custom_fds[fd].cache, FS_ERASED_CELL_VALUE, custom_fds[fd].cache_len);

    return 0;
}
