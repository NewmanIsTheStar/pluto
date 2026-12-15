/**
 * Copyright (c) 2025 NewmanIsTheStar
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include "FreeRTOS.h"
#include "picofs.h"
// #include "utility.h"

//prototypes
int picofs_increment_sequence_schedule_rollover(int fd);

// external variables
extern PICOFS_FD_T custom_fds[FS_MAX_FILE_DESCRIPTORS];
extern int tab_completion_sequence;


// static variables
static FILE_STATUS_T purge_list[FS_NUM_FID]; 
 
/*!
 * \brief Close file (caller manages custom_fds[fd].in_use)
 *
 * \param fd              file descriptor
 * \param disable_purge   do not purge duplicate filenames (only used when already executing a purge)
 * \return 0 on success
 */
int picofs_close_file(int fd, bool disable_purge)
{
    if (!((fd >= 0) && (fd < FS_MAX_FILE_DESCRIPTORS)) || !custom_fds[fd].in_use)
    {
        return -1;
    }

    // if mmap is active, postpone the close until munmap() releases the last mapping
    if (custom_fds[fd].mmap_ref_count > 0)
    {
        custom_fds[fd].mmap_delayed_close = true;
        return 0;
    }

    // flush cached file data to flash
    int err = picofs_sync_file(fd, disable_purge);

    // clear the cache
    picofs_deallocate_cache(fd);

    // clear out the file descriptor fields (in_use is cleared externally by caller)
    custom_fds[fd].flash_file = NULL;
    custom_fds[fd].flash_file_len = 0;
    custom_fds[fd].flash_file_trailer = NULL;
    custom_fds[fd].data = NULL;
    custom_fds[fd].data_len = 0;
    custom_fds[fd].data_offset = 0;
    custom_fds[fd].cache_offset = 0;
    custom_fds[fd].flags = 0;
    custom_fds[fd].rollover_fid = FS_INVALID_FID;
    custom_fds[fd].mmap_ref_count = 0;
    custom_fds[fd].mmap_delayed_close = false;
    custom_fds[fd].flash_reserved_start = NULL;
    custom_fds[fd].flash_reserved_end = NULL;

    return err;
}

/*!
 * \brief Sync file to flash
 *
 * \param fd              file descriptor
 * \param disable_purge   do not purge duplicate filenames (only used when already executing a purge)
 * \return 0 on success
 */
int picofs_sync_file(int fd, bool disable_purge)
{
    if (!((fd >= 0) && (fd < FS_MAX_FILE_DESCRIPTORS)) || !custom_fds[fd].in_use)
    {
        return -1;
    }

    // read-only descriptors are never written to flash
    if (!(custom_fds[fd].flags & FWRITE))
    {
        return 0;
    }

    bool is_large_file = !picofs_cache_contains_entire_file(fd) ||
                         (custom_fds[fd].cache_offset > 0) ||
                         (custom_fds[fd].data_len > custom_fds[fd].cache_len);

    if (!is_large_file)
    {
        return picofs_sync_file_regular(fd, disable_purge);
    }
    else
    {
        if ((custom_fds[fd].data_offset == custom_fds[fd].cache_offset) &&
            (custom_fds[fd].flash_file != NULL) &&
            (custom_fds[fd].flash_reserved_start == NULL))
        {
            return 0;
        }

        return picofs_sync_file_large(fd, disable_purge);
    }

}


int picofs_sync_file_regular(int fd, bool disable_purge)
{
    int err = -1;
    uint8_t *erased_area;
    size_t erased_area_size;
    uint8_t page_buf[256] __attribute__((aligned(4)));

    if (!((fd >= 0) && (fd < FS_MAX_FILE_DESCRIPTORS)))
    {
        return(err);
    }

    if (!custom_fds[fd].in_use)
    {
        return(err);
    }

    // check if file has changed (ignore STS_TAIL_PAD_MASK bits in status comparison)
    if (custom_fds[fd].cache && 
        custom_fds[fd].flash_file &&
        custom_fds[fd].flash_file_trailer &&
        !(custom_fds[fd].cache_trailer.file_status & STS_DUPLICATE) &&
        ((custom_fds[fd].file_status & ~STS_TAIL_PAD_MASK) == (custom_fds[fd].flash_file_trailer->file_status & ~STS_TAIL_PAD_MASK)) &&
        picofs_cache_contains_entire_file(fd) &&
        (PICOFS_LOGICAL_DATA_LEN(custom_fds[fd].flash_file_trailer) == custom_fds[fd].data_len) &&
        (memcmp(custom_fds[fd].flash_file, custom_fds[fd].cache, custom_fds[fd].data_len) == 0))
    {
        picofs_printf("Aborting sync as file has not changed!\n");
        return(0);
    }

    // turn off duplicate flag as it only exists to prevent the preceeding check for a file change from aborting the sync when copying a file
    // note: the STS_DUPLICATE flag is never written to flash
    custom_fds[fd].cache_trailer.file_status &= ~STS_DUPLICATE;

    if (custom_fds[fd].cache)
    {
        uint32_t tail_pad = (4u - (custom_fds[fd].data_len & 3u)) & 3u;
        size_t padded_data_len = custom_fds[fd].data_len + tail_pad;
        size_t record_len = padded_data_len + sizeof(FILE_TRAILER_T); // always a multiple of 4
        size_t padding_len = (record_len % 256u) ? (256u - (record_len % 256u)) : 0u;
        size_t flash_write_len = record_len + padding_len;

        // update trailer metadata (CRC covers logical data + 0..3 tail-pad bytes)
        custom_fds[fd].cache_trailer.file_size = record_len;
        custom_fds[fd].cache_trailer.file_status = PICOFS_SET_TAIL_PAD(custom_fds[fd].file_status & ~STS_DUPLICATE, tail_pad);
        custom_fds[fd].cache_trailer.crc = picofs_calculate_crc32(custom_fds[fd].cache, custom_fds[fd].data_len);
        if (tail_pad > 0)
        {
            const uint8_t pad_bytes[4] = {FS_ERASED_CELL_VALUE, FS_ERASED_CELL_VALUE, FS_ERASED_CELL_VALUE, FS_ERASED_CELL_VALUE};
            uint32_t pad_crc = picofs_calculate_crc32(pad_bytes, tail_pad);
            custom_fds[fd].cache_trailer.crc = picofs_combine_crc32(custom_fds[fd].cache_trailer.crc, pad_crc, tail_pad);
        }

        if (!picofs_find_contiguous_free_area(flash_write_len, &erased_area, &erased_area_size, PFS_ALIGN_PAGE))
        {
            int prog_err = 0;

            if (flash_write_len <= custom_fds[fd].cache_len)
            {
                // fast path: tail_pad + trailer + page_padding all fit inside cache
                if (tail_pad > 0)
                {
                    memset(custom_fds[fd].cache + custom_fds[fd].data_len, FS_ERASED_CELL_VALUE, tail_pad);
                }
                memcpy(custom_fds[fd].cache + padded_data_len, &(custom_fds[fd].cache_trailer), sizeof(FILE_TRAILER_T));
                if (padding_len > 0)
                {
                    picofs_consolidate_files_to_buffer((char *)(custom_fds[fd].cache + record_len), (int)padding_len, custom_fds[fd].cache_trailer.file_id);
                }
                prog_err = picofs_flash_program((char *)erased_area, (char *)custom_fds[fd].cache, flash_write_len);
            }
            else
            {
                // overflow path (e.g. 16,353..16,384B file in 16KB cache):
                // Write full 256B pages directly from cache, then assemble the final 1-2 pages in page_buf
                size_t full_pages_bytes = (custom_fds[fd].data_len / 256u) * 256u;
                if (full_pages_bytes > 0)
                {
                    prog_err = picofs_flash_program((char *)erased_area, (char *)custom_fds[fd].cache, full_pages_bytes);
                }

                // assemble remaining payload + tail_pad + trailer (+ speculative consolidation) in 256B chunks
                size_t rem_data = custom_fds[fd].data_len - full_pages_bytes;
                size_t tail_total = record_len - full_pages_bytes; // <= 255 + 3 + 32 = 290 bytes (at most 2 pages)
                size_t written_tail = 0;

                while ((prog_err == 0) && (written_tail < tail_total))
                {
                    size_t chunk = ((tail_total - written_tail) >= 256u) ? 256u : (tail_total - written_tail);
                    memset(page_buf, FS_ERASED_CELL_VALUE, sizeof(page_buf));

                    for (size_t k = 0; k < chunk; k++)
                    {
                        size_t pos = written_tail + k;
                        if (pos < rem_data)
                        {
                            page_buf[k] = custom_fds[fd].cache[full_pages_bytes + pos];
                        }
                        else if (pos < (rem_data + tail_pad))
                        {
                            page_buf[k] = FS_ERASED_CELL_VALUE;
                        }
                        else
                        {
                            page_buf[k] = ((const uint8_t *)&(custom_fds[fd].cache_trailer))[pos - rem_data - tail_pad];
                        }
                    }

                    if (chunk < 256u)
                    {
                        picofs_consolidate_files_to_buffer((char *)(page_buf + chunk), (int)(256u - chunk), custom_fds[fd].cache_trailer.file_id);
                    }

                    prog_err = picofs_flash_program((char *)(erased_area + full_pages_bytes + written_tail), (char *)page_buf, 256u);
                    written_tail += chunk;
                }
            }

            if (prog_err == 0)
            {
                custom_fds[fd].flash_file = erased_area;
                custom_fds[fd].flash_file_len = custom_fds[fd].cache_trailer.file_size;
                custom_fds[fd].flash_file_trailer = (FILE_TRAILER_T *)(custom_fds[fd].flash_file + custom_fds[fd].flash_file_len - sizeof(FILE_TRAILER_T));
                err = 0;
            }
            else
            {
                err = -1;
            }
        }
        else
        {
            picofs_printf("picoFS: out of space writing %s to flash [%d bytes]\n", custom_fds[fd].cache_trailer.name, (int)custom_fds[fd].cache_trailer.file_size);
            err = -2;
        }


        if (err == 0)
        {
            if (!disable_purge)
            {
                picofs_purge_duplicates(custom_fds[fd].cache_trailer.name, custom_fds[fd].cache_trailer.file_id);
            }

            // handle pending deletion of the fid used prior to rollover
            if (custom_fds[fd].rollover_fid != FS_INVALID_FID)
            {
                picofs_unlink_by_fid(custom_fds[fd].rollover_fid);
                custom_fds[fd].rollover_fid = FS_INVALID_FID;
            }

            // increment sequence number for future writes on this open descriptor
            picofs_increment_sequence_schedule_rollover(fd);
        }
    }

    // Update global list of files
    picofs_refresh_files();

    tab_completion_sequence++;

    return err;    
}



/*!
 * \brief increment cache trailer sequence number and schedule rollover if required 
 *
 * \param fd              file descriptor
 * \return 0 on success
 */
int picofs_increment_sequence_schedule_rollover(int fd)
{
    int current_fid;

    current_fid = custom_fds[fd].cache_trailer.file_id;

    // increment sequence number 
    picofs_increment_sequence(&(custom_fds[fd].cache_trailer));

    if (custom_fds[fd].cache_trailer.file_id != current_fid)
    {
        // rollover occured to a new fid so schedule the deletion of the file with old fid
        // the deletion occurs during the next msync or close of the file 
        custom_fds[fd].rollover_fid = current_fid;  
    }

    return(0);
}


int picofs_sync_file_large(int fd, bool disable_purge)
{
    int err = -1;
    uint32_t ram_crc = 0;
    uint32_t flash_crc = 0;
    uint32_t combined_crc = 0;
    size_t left_over_trailer = 0;

    if (!((fd >= 0) && (fd < FS_MAX_FILE_DESCRIPTORS)))
    {
        return -1;
    }

    if (!custom_fds[fd].in_use)
    {
        return -2;
    }

    if (!custom_fds[fd].cache || !custom_fds[fd].flash_reserved_start || !custom_fds[fd].flash_reserved_end)
    {
        return -3;
    }

    if (custom_fds[fd].data_offset < custom_fds[fd].cache_offset)
    {
        return -3;
    }

    size_t cache_index = custom_fds[fd].data_offset - custom_fds[fd].cache_offset;
    if (cache_index > custom_fds[fd].cache_len)
    {
        return -3;
    }

    // pad payload tail to a 4-byte boundary so FILE_TRAILER_T is always 4-byte aligned
    // while preserving 64KB alignment at flash_reserved_start.
    uint32_t tail_misalign = custom_fds[fd].data_len & 3u;
    uint32_t tail_pad = tail_misalign ? (4u - tail_misalign) : 0u;

    if (tail_pad != 0)
    {
        // if tail_pad would exceed cache_len, flush the full cache window first
        if ((cache_index + tail_pad) > custom_fds[fd].cache_len)
        {
            if ((custom_fds[fd].flash_reserved_start + custom_fds[fd].cache_offset + custom_fds[fd].cache_len) > custom_fds[fd].flash_reserved_end)
            {
                return -4;
            }
            if (picofs_flash_program((char *)(custom_fds[fd].flash_reserved_start + custom_fds[fd].cache_offset),
                                     (char *)custom_fds[fd].cache,
                                     custom_fds[fd].cache_len) != 0)
            {
                return -5;
            }
            custom_fds[fd].cache_offset += custom_fds[fd].cache_len;
            cache_index = 0;
        }

        memset(custom_fds[fd].cache + cache_index, FS_ERASED_CELL_VALUE, tail_pad);
        cache_index += tail_pad;
        custom_fds[fd].data_offset += tail_pad;
        custom_fds[fd].data_len += tail_pad;
    }

    // set size and status ONCE (preserving PICOFS_SET_TAIL_PAD and clearing STS_DUPLICATE)
    custom_fds[fd].cache_trailer.file_size = custom_fds[fd].data_len + sizeof(FILE_TRAILER_T);
    custom_fds[fd].cache_trailer.file_status = PICOFS_SET_TAIL_PAD(custom_fds[fd].file_status & ~STS_DUPLICATE, tail_pad);

    // calculate the file CRC in two parts: 1) already in flash, 2) remainder in RAM cache
    flash_crc = picofs_calculate_crc32(custom_fds[fd].flash_reserved_start, custom_fds[fd].cache_offset);
    ram_crc = picofs_calculate_crc32(custom_fds[fd].cache, cache_index);

    // calculate the CRC of the two blocks concatenated (covers data + tail_pad)
    combined_crc = picofs_combine_crc32(flash_crc, ram_crc, cache_index);
    custom_fds[fd].cache_trailer.crc = combined_crc;

    // check if trailer fits entirely in buffer for final data write to flash
    if ((cache_index + sizeof(FILE_TRAILER_T)) <= custom_fds[fd].cache_len)
    {
        left_over_trailer = 0;
    }
    else
    {
        left_over_trailer = cache_index + sizeof(FILE_TRAILER_T) - custom_fds[fd].cache_len;
    }

    if (left_over_trailer > sizeof(FILE_TRAILER_T))
    {
        picofs_printf("picofs: Internal error: left_over_trailer is too big (%zu)\n", left_over_trailer);
        return -4;
    }

    // copy as much of trailer into cache as will fit
    size_t trailer_in_cache = sizeof(FILE_TRAILER_T) - left_over_trailer;
    memcpy(custom_fds[fd].cache + cache_index, &(custom_fds[fd].cache_trailer), trailer_in_cache);

    // compute padding for final 256-byte page write and fill unused page bytes with 0xFF
    size_t write_len = cache_index + trailer_in_cache;
    size_t padding_len = left_over_trailer ? 0u : ((write_len % 256u) ? (256u - (write_len % 256u)) : 0u);
    size_t total_program_len = write_len + padding_len + (left_over_trailer ? FS_PAGE_SIZE : 0u);

    // verify the entire write (including trailer and page padding) fits inside the reserved flash area
    if ((custom_fds[fd].flash_reserved_start + custom_fds[fd].cache_offset + total_program_len) > custom_fds[fd].flash_reserved_end)
    {
        picofs_printf("picofs: error: large file %s exceeds reserved flash area\n", custom_fds[fd].cache_trailer.name);
        return -4;
    }

    if (padding_len > 0)
    {
        memset(custom_fds[fd].cache + write_len, FS_ERASED_CELL_VALUE, padding_len);
    }

    int prog_err = picofs_flash_program((char *)(custom_fds[fd].flash_reserved_start + custom_fds[fd].cache_offset),
                                        (char *)custom_fds[fd].cache,
                                        write_len + padding_len);

    if ((prog_err == 0) && (left_over_trailer > 0))
    {
        // clear the cache with erased flash value before writing remainder of trailer
        memset(custom_fds[fd].cache, FS_ERASED_CELL_VALUE, custom_fds[fd].cache_len);

        // shift the cache window
        custom_fds[fd].cache_offset += custom_fds[fd].cache_len;

        // copy remainder of trailer into cache
        memcpy(custom_fds[fd].cache, ((const char *)&(custom_fds[fd].cache_trailer)) + trailer_in_cache, left_over_trailer);
        prog_err = picofs_flash_program((char *)(custom_fds[fd].flash_reserved_start + custom_fds[fd].cache_offset),
                                        (char *)custom_fds[fd].cache,
                                        FS_PAGE_SIZE);
    }

    if (prog_err == 0)
    {
        err = 0;

        // update file descriptor flash pointers and release excess pre-allocated reservation
        uint8_t *committed_start = custom_fds[fd].flash_reserved_start;
        size_t committed_len = custom_fds[fd].cache_trailer.file_size;

        custom_fds[fd].flash_file = committed_start;
        custom_fds[fd].flash_file_len = committed_len;
        custom_fds[fd].flash_file_trailer = (FILE_TRAILER_T *)(committed_start + committed_len - sizeof(FILE_TRAILER_T));
        custom_fds[fd].flash_reserved_start = NULL;
        custom_fds[fd].flash_reserved_end = NULL;

        if (!disable_purge)
        {
            picofs_purge_duplicates(custom_fds[fd].cache_trailer.name, custom_fds[fd].cache_trailer.file_id);
        }

        // handle pending deletion of the fid used prior to rollover
        if (custom_fds[fd].rollover_fid != FS_INVALID_FID)
        {
            picofs_unlink_by_fid(custom_fds[fd].rollover_fid);
            custom_fds[fd].rollover_fid = FS_INVALID_FID;
        }
    }
    else
    {
        picofs_printf("picofs: flash program failed for large file %s\n", custom_fds[fd].cache_trailer.name);
        err = -5;
    }

    // update global list of files
    picofs_refresh_files();

    tab_completion_sequence++;

    return err;
}


/*!
 * \brief deallocate write cache 
 *
 * \param fd     file descriptor
 * \return nothing
 */
int picofs_deallocate_cache(int fd)
{
    int err = 0;

    if ((fd >=0) && (fd < FS_MAX_FILE_DESCRIPTORS))
    {
        // free cache memory
        if (custom_fds[fd].cache)
        {
            vPortFree(custom_fds[fd].cache);
            custom_fds[fd].cache = NULL;
        }

        // clear the cache        
        custom_fds[fd].cache_len = 0;
        custom_fds[fd].cache_offset = 0;
        memset(&custom_fds[fd].cache_trailer, 0, sizeof(FILE_TRAILER_T));
    }

    return(err);
}


/*!
 * \brief Purge files with duplicate names, keeping only the one with the given FID
 * \param[in]   filename  Null-terminated filename to deduplicate
 * \param[in]   keep_fid  FID of the file version to keep
 * \return 0 on success, negative error code on failure
 */
int picofs_purge_duplicates(const char *filename, uint8_t keep_fid)
{
    int err = 0;
    FILE_TRAILER_T *current = NULL;
    size_t size_files = 0;

    if (!filename)
    {
        return -1;
    }

    memset(purge_list, 0, sizeof(purge_list));

    while (!picofs_iter_next_file(&current, false))
    {
        if (current)
        {
            if (current->file_id < FS_NUM_FID)
            {
                purge_list[current->file_id].valid = true;

                if (!purge_list[current->file_id].trailer ||
                    (current->file_sequence >= purge_list[current->file_id].trailer->file_sequence))
                {
                    purge_list[current->file_id].trailer = current;
                }
            }
        }
        else
        {
            picofs_printf("picofs: error: next iter unexpectedly returned a NULL pointer without an error return value\n");
            err = -1;
            break;
        }
    }

    if (!err)
    {
        size_t max_name_len = sizeof(purge_list[0].trailer->name);

        for (int i = 0; i < FS_NUM_FID; i++)
        {
            if ((i != (int)keep_fid) &&
                purge_list[i].valid &&
                purge_list[i].trailer &&
                !(purge_list[i].trailer->file_status & STS_DELETED) &&
                (strncmp(purge_list[i].trailer->name, filename, max_name_len) == 0))
            {
                picofs_printf("%08lu\t%d\t%d\t%s ***PURGED***\n",
                              (unsigned long)purge_list[i].trailer->file_size,
                              purge_list[i].trailer->file_id,
                              purge_list[i].trailer->file_sequence,
                              purge_list[i].trailer->name);

                if (picofs_unlink_by_fid((uint8_t)i) != 0)
                {
                    err = -2;
                }
                else
                {
                    size_files += purge_list[i].trailer->file_size;
                }
            }
        }

        if (size_files > 0)
        {
            picofs_printf("Total size of files purged is %zu bytes\n", size_files);
        }
    }

    return err;
}

