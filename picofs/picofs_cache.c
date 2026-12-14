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
// extern uint32_t unix_time;
// extern APP_CONFIG_T config;
// extern SYS_WEB_VARIABLES_T sys_web;
extern PICOFS_FD_T custom_fds[FS_MAX_FILE_DESCRIPTORS];
#if FS_FAKE_FLASH == 1
extern FILE_TEST_T test_filesystem[FS_TEST_ROWS];
#endif
extern FILE_STATUS_T picofs_files[FS_NUM_FID]; 

// global variable


//static variables


// /*!
//  * \brief allocate RAM cache for file writes
//  *
//  * \param fd     file descriptor
//  * \return nothing
//  */
// int picofs_cache_allocate(int fd, int flags, size_t known_size)
// {
//     int err = -1;

//     if (!known_size && !(flags & O_TRUNC))
//     {
//         // use existing file size
//         //known_size = ((custom_fds[fd].file_len + (4*1024))/(4*1024))*(4*1024);
//         known_size = custom_fds[fd].flash_file_len;
//     }
    
//     // initialize flash reservation
//     custom_fds[fd].flash_reserved_start = NULL;
//     custom_fds[fd].flash_reserved_end = NULL;

//     // allocate cache
//     err =  picofs_cache_realloc(fd, known_size, FS_ERASED_CELL_VALUE);

//     return(err);
// }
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
        // Use existing file size (already includes 32-byte trailer + any tail padding)
        known_size = custom_fds[fd].flash_file_len;
    }

    // Allocate RAM cache (and pre-allocate flash if known_size exceeds cache threshold)
    return picofs_cache_realloc(fd, known_size, FS_ERASED_CELL_VALUE);
}


// /*!
//  * \brief expand cache by one sector
//  *
//  * \param fd     file descriptor
//  * \return nothing
//  */
// int picofs_cache_expand(int fd)
// {
//     int err = -1;
//     size_t cache_size = 0;
//     char *expanded_cache = NULL;

//     if ((fd >=0) && (fd < FS_MAX_FILE_DESCRIPTORS) )
//     {
//         // allocate one 4k sector greater than currently used
//         cache_size = ((custom_fds[fd].cache_len + (4*1024))/(4*1024))*(4*1024); 
//         //cache_size = custom_fds[fd].cache_len;                
                
//         err = picofs_cache_realloc(fd, cache_size, FS_ERASED_CELL_VALUE);        
//     }

//     return(err);
// }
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


// /*!
//  * \brief expand cache by one sector
//  *
//  * \param fd     file descriptor
//  * \return nothing
//  */
// int picofs_cache_realloc(int fd, size_t requested_size, uint8_t fill)
// {
//     int err = -1;
//     size_t new_cache_size = 0;
//     char *new_cache = NULL;
//     size_t flash_reservation_size = 0;
//     size_t actual_reservation_size = 0;   // the contiguous erased area may be larger than requested
//     int bytes_of_cache_to_flash = 0;
       
//     // check file descriptor is valid
//     if ((fd <0) && (fd >= FS_MAX_FILE_DESCRIPTORS) )
//     {
//         return(-1);
//     }

//     // check for attempt to resize a large file 
//     if (!picofs_cache_contains_entire_file(fd))
//     {
//         // reject the resize
//         picofs_printf("picofs: ERROR attempted to expand the size of a large file. You must must truncate and overwrite the entire file.\n");
//         return(-3);
//     }

//     // check for attempt to create file larger than max file size
//     if (requested_size > FS_MAX_FILE_SIZE)
//     {
//         // reject the resize
//         picofs_printf("picofs: ERROR attempted to create a file larger than %d bytes.\n", FS_MAX_FILE_SIZE);
//         return(-6);
//     }  
    
//     // round up requested size to the nearest sector (4k)
//     new_cache_size = ((requested_size + (4*1024))/(4*1024))*(4*1024); 

//     if (new_cache_size > FS_FILE_CACHE_MAX)
//     {
//         if (custom_fds[fd].cache && picofs_cache_contains_entire_file(fd))
//         {
//             picofs_printf("picofs: WARNING attempted to expand normal file cache beyond %d byte.\n", FS_FILE_CACHE_MAX);
//             return(-2);
//         }
        
//         // attemot to make large file flash reservation
//         flash_reservation_size = (((new_cache_size  + sizeof(FILE_TRAILER_T) + FS_PAGE_SIZE)/FS_PAGE_SIZE))*FS_PAGE_SIZE; 

//         // set minimal cache size
//         new_cache_size = FS_FILE_CACHE_MIN;

//         // reserve flash and make 64K aligned [for now we assume all large files are executable but this should be a passed parameter in future]
//         if (!picofs_find_contiguous_free_area(flash_reservation_size, &(custom_fds[fd].flash_reserved_start), &actual_reservation_size, PFS_ALIGN_BLOCK))
//         {
//             // sanity check
//             if ((actual_reservation_size >= flash_reservation_size) && ((char *)custom_fds[fd].flash_reserved_start >= FS_START) && ((char *)custom_fds[fd].flash_reserved_start < FS_END))
//             {
//                 custom_fds[fd].flash_reserved_end = custom_fds[fd].flash_reserved_start + flash_reservation_size;
//                 custom_fds[fd].cache_offset = 0;

//                 //picofs_printf("picofs_cache_realloc:RESERVED FLASH: size = %d start = %08x end = %08x filename = %s\n", flash_reservation_size, custom_fds[fd].flash_reserved_start, custom_fds[fd].flash_reserved_end, custom_fds[fd].cache_trailer.name);            

//                 // TODO: pass explicit parameter or set this bit externally for EXE files -- at present we presume large files (>16KB) are EXE
//                 custom_fds[fd].file_status |= STS_EXECUTABLE;
//             }
//             else
//             {
//                 picofs_printf("picofs_cache_realloc: Internal error.  picofs_find_contiguous_free_area returned invald data\n"); 
//                 new_cache_size = 0;
//                 err = -4;               
//             }
//         }
//         else
//         {
//             picofs_printf("picofs_cache_realloc: failed to find a contiguous area of flash with size %0x\n", flash_reservation_size);
//             new_cache_size = 0;
//             err = -4;
//         }
//     }      

//     // adjust cache size if necessary
//     if (new_cache_size && (new_cache_size != custom_fds[fd].cache_len))
//     {            
//         // allocate cache
//         new_cache = pvPortMalloc(new_cache_size);  

//         if (new_cache && custom_fds[fd].cache)
//         {
//             if (new_cache_size > custom_fds[fd].data_len)
//             {
//                 // copy all data 
//                 memcpy(new_cache, custom_fds[fd].cache, custom_fds[fd].data_len);

//                 // fill remainder of cache
//                 memset(new_cache + custom_fds[fd].data_len, fill, new_cache_size - custom_fds[fd].data_len);
//             }
//             else
//             {
//                 // copy truncated data
//                 memcpy(new_cache, custom_fds[fd].cache, new_cache_size);
//             }

//             // delete original cache
//             vPortFree(custom_fds[fd].cache);
//             custom_fds[fd].cache = NULL;
//         }
//         else if (new_cache)
//         {
//             // no previous cache to copy from so fill the newly created cache
//             memset(new_cache, fill, new_cache_size);
//         }
//         else
//         {
//             picofs_printf("picofs_cache_realloc: failed to allocate new memory while adjusting cache size\n");
//             err = -5;
//         }  
        
//         if (new_cache)
//         {
//             // point file descriptor to the new new cache
//             custom_fds[fd].cache = new_cache;
//             custom_fds[fd].cache_len = new_cache_size;
//             custom_fds[fd].data = new_cache;

//             if (picofs_cache_contains_entire_file(fd))
//             {
//                 CLIP(custom_fds[fd].data_len, 0, custom_fds[fd].cache_len);
//             }

//             //picofs_printf("picofs_cache_realloc: fd = %d new cache = %p [cache size %0x]\n", fd, custom_fds[fd].cache, custom_fds[fd].cache_len);
//             err = 0;
//         }            
//     }
//     else if (new_cache_size && (new_cache_size == custom_fds[fd].cache_len))
//     {
//         // no change as existing cache is appropriate
//         err = 0;
//     }     
    

//     return(err);
// }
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

    // 1. Validate file descriptor bounds (must use ||, not &&)
    if ((fd < 0) || (fd >= FS_MAX_FILE_DESCRIPTORS) || !custom_fds[fd].in_use)
    {
        return -1;
    }

    // 2. Reject resizing an active large-file stream or actively mmap'd cache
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

    // 3. Enforce max file size (leaving room for trailer + max 3B tail pad)
    if (requested_size > (FS_MAX_FILE_SIZE - sizeof(FILE_TRAILER_T) - 3u))
    {
        picofs_printf("picofs: ERROR attempted to create a file larger than %d bytes.\n", (int)FS_MAX_FILE_SIZE);
        return -6;
    }

    // Include trailer + max tail-padding overhead so regular files always fit their trailer in cache
    size_t required_total = requested_size + sizeof(FILE_TRAILER_T) + 3u;
    new_cache_size = ((required_total + FS_SECTOR_SIZE - 1u) / FS_SECTOR_SIZE) * FS_SECTOR_SIZE;

    if (new_cache_size > FS_FILE_CACHE_MAX)
    {
        if (custom_fds[fd].cache)
        {
            picofs_printf("picofs: WARNING attempted to expand normal file cache beyond %d bytes.\n", (int)FS_FILE_CACHE_MAX);
            return -2;
        }

        // Round flash reservation up to a full erase sector boundary so no partial sectors are shared
        flash_reservation_size = ((required_total + FS_SECTOR_SIZE - 1u) / FS_SECTOR_SIZE) * FS_SECTOR_SIZE;

        // Use minimal streaming cache window for large files
        new_cache_size = FS_FILE_CACHE_MIN;

        // Reserve 64KB-aligned flash for large files (e.g. XIP executables)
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

    // 4. Allocate or resize RAM cache if necessary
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

            // Roll back any large-file flash reservation made in step 3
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


// /*!
//  * \brief check if cache holds entire file
//  *
//  * \param fd     file descriptor
//  * \return true if entire file fits inside the RAM cache
//  */
// inline bool picofs_cache_contains_entire_file(int fd)
// {
//     bool entire_file_cached = true;

//     if (custom_fds[fd].flash_reserved_start && custom_fds[fd].flash_reserved_end)
//     {
//         entire_file_cached = false;
//     }

//     return(entire_file_cached);
// }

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


// /*!
//  * \brief convert open file from fully cached to partially cached large file
//  *
//  * \param fd     file descriptor
//  * \return true if entire file fits inside the RAM cache
//  */
// int picofs_cache_convert_to_large_file(int fd, size_t offset, size_t flash_reservation_size, PFS_ALIGNMENT_TYPE_T flash_alignment)
// {
//     char *new_cache = NULL;    
//     size_t actual_reservation_size = 0;

//     // transition from fully cached file to parially cached (one time transition)  TODO: limit this to append mode
//     picofs_printf("picofs: transitioning file %s from fully cached to partially cached\n", custom_fds[fd].cache_trailer.name);

//     if (offset%FS_PAGE_SIZE)
//     {
//         picofs_printf("picofs: error: conversion to large file at non-page boundary. aborted.\n");
//         return(-1);
//     }

//     if (offset%FS_SECTOR_SIZE)
//     {
//         picofs_printf("picofs: error: conversion to large file at non-sector boundary. aborted.\n");  // this presumes that cache is allocated in sectors
//         return(-2);
//     }    

//     if (offset != custom_fds[fd].cache_len)
//     {
//         picofs_printf("picofs: error: conversion to large file when cache is neither full nor empty. aborted.\n");  
//         return(-3);        
//     }

//     // reserve flash
//     if (!picofs_find_contiguous_free_area(flash_reservation_size, &(custom_fds[fd].flash_reserved_start), &actual_reservation_size, flash_alignment))
//     {
//         custom_fds[fd].flash_reserved_end = custom_fds[fd].flash_reserved_start + flash_reservation_size;
//         custom_fds[fd].cache_offset = 0;

//         //picofs_printf("picofs_cache_convert_to_large_file:RESERVED FLASH: size = %d start = %08x end = %08x filename = %s\n", flash_reservation_size, custom_fds[fd].flash_reserved_start, custom_fds[fd].flash_reserved_end, custom_fds[fd].cache_trailer.name);
//         if (flash_alignment == PFS_ALIGN_BLOCK)
//         {
//             custom_fds[fd].file_status |= STS_EXECUTABLE;
//         }
//     }
//     else
//     {
//         picofs_printf("picofs_cache_convert_to_large_file: failed to find a contiguous area of flash with size = %0x\n", flash_reservation_size);
//         return(-4);
//     }

//     if (offset)
//     {
//         // write the entire cache out to flash
//         picofs_flash_program(custom_fds[fd].flash_reserved_start + custom_fds[fd].cache_offset, custom_fds[fd].cache, offset);
//     }
    
//     // shift the cache window 
//     custom_fds[fd].cache_offset = offset;
     
//     // allocate new minimal cache
//     new_cache = pvPortMalloc(FS_FILE_CACHE_MIN);    

//     if (new_cache && custom_fds[fd].cache)
//     {
//         // delete old cache
//         vPortFree(custom_fds[fd].cache);
//         custom_fds[fd].cache = NULL;          
//     }

//     if (new_cache)
//     {
//         // set file descriptor to use the new cache
//         custom_fds[fd].cache = new_cache;
//         custom_fds[fd].cache_len = FS_FILE_CACHE_MIN; 
//         custom_fds[fd].data = new_cache;

//         // clear the new cache
//         memset(custom_fds[fd].cache, FS_ERASED_CELL_VALUE, custom_fds[fd].cache_len);       
//     }

//     return(0);
// }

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

    // Round reservation up to a full sector boundary and ensure room for existing offset + new data + trailer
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

    // Allocate minimal streaming cache BEFORE modifying flash so OOM fails cleanly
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
        // Flush existing RAM cache contents to the start of the flash reservation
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

    // Shift cache window to `offset` and swap in the minimal streaming buffer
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
