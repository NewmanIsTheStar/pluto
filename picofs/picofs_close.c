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
#include "utility.h"

//prototypes
int picofs_increment_sequence_schedule_rollover(int fd);

// external variables
extern PICOFS_FD_T custom_fds[FS_MAX_FILE_DESCRIPTORS];
extern int tab_completion_sequence;
#if FAKE_FLASH == 1
    extern FILE_TEST_T test_filesystem[FS_TEST_ROWS];
#endif

// static variables
static FILE_STATUS_T purge_list[FS_NUM_FID]; 
 
/*!
 * \brief close file 
 *
 * \param fd              file descriptor
 * \param disable_purge   do not purge duplicate filenames (only used when already executing a purge)
 * \return 0 on success
 */
int picofs_close_file(int fd, bool disable_purge)
{
    int err = -1;

    // if mmap is active postpone the close
    if (custom_fds[fd].mmap_ref_count > 0)
    {
        // close will be called by munmap() when the last mapping is released
        custom_fds[fd].mmap_delayed_close = true;

        err = 0;
        return(err);
    }

    // flush cached file data to flash
    err = picofs_sync_file(fd, disable_purge);

    // clear the cache
    picofs_deallocate_cache(fd);

    // clear out the file descriptor
    custom_fds[fd].flash_file = NULL;
    custom_fds[fd].flash_file_len = 0;
    custom_fds[fd].flash_file_trailer = NULL;
    custom_fds[fd].data = NULL;
    custom_fds[fd].data_len = 0;
    custom_fds[fd].data_offset = 0;
    custom_fds[fd].rollover_fid = FS_INVALID_FID;
    custom_fds[fd].mmap_ref_count = 0;
    custom_fds[fd].mmap_delayed_close = false;
    custom_fds[fd].flash_reserved_start = NULL;
    custom_fds[fd].flash_reserved_end = NULL;     

    return(err);
}

/*!
 * \brief sync file to flash
 *
 * \param fd              file descriptor
 * \param disable_purge   do not purge duplicate filenames (only used when already executing a purge)
 * \return 0 on success
 */
int picofs_sync_file(int fd, bool disable_purge)
{
   int err;

    // check if cache contains partial file or the entire file
    if (picofs_cache_contains_entire_file(fd))
    {
        // flush entire file to flash from cache
        err = picofs_sync_file_regular(fd, disable_purge);
    }
    else
    {
        // flash remainder of file from cache
        err = picofs_sync_file_large(fd, disable_purge);  
    }

    return(err);
}

// /*!
//  * \brief flush file cache to flash --THIS IS USED FOR REGULAR FILES THAT FULLY FIT WITHIN RAM CACHE--
//  *
//  * \param fd              file descriptor
//  * \param disable_purge   do not purge duplicate filenames (only used when already executing a purge)
//  * \return 0 on success
//  */
// int picofs_sync_file_regular(int fd, bool disable_purge)
// {
//     int err = -1;
//     // int i;
//     uint8_t *erased_area;
//     size_t erased_area_size;
//     int padding_len = 0;


//     if (!((fd >=0) && (fd < FS_MAX_FILE_DESCRIPTORS)))
//     {
//         return(err);
//     }

//     if (!custom_fds[fd].in_use)
//     {
//         return(err);
//     }

//     // check if file has changed
//     if (custom_fds[fd].cache && 
//         !(custom_fds[fd].cache_trailer.file_status & STS_DUPLICATE) &&
//         (custom_fds[fd].file_status == custom_fds[fd].flash_file_trailer->file_status) &&
//         picofs_cache_contains_entire_file(fd) &&
//         (custom_fds[fd].flash_file_len == (custom_fds[fd].data_len + sizeof(FILE_TRAILER_T))) &&
//         (memcmp(custom_fds[fd].flash_file, custom_fds[fd].cache, custom_fds[fd].data_len) == 0))
//     {
//         picofs_printf("Aborting sync as file has not changed!\n");

//         printf("SYNC ABORT\n");
//         printf("custom_fds[fd].cache  = %p\n", custom_fds[fd].cache);
//         printf("custom_fds[fd].file_status = %0x\n", custom_fds[fd].file_status);
//         printf("custom_fds[fd].flash_file_trailer->file_status = %0x\n", custom_fds[fd].flash_file_trailer->file_status);
//         printf("picofs_cache_contains_entire_file(fd) = %0x\n", picofs_cache_contains_entire_file(fd));
//         printf("custom_fds[fd].file_len = %d\n", custom_fds[fd].flash_file_len);
//         printf("(custom_fds[fd].data_len + sizeof(FILE_TRAILER_T)) = %d\n", (custom_fds[fd].data_len + sizeof(FILE_TRAILER_T)));
//         printf("memcmp(custom_fds[fd].file, custom_fds[fd].cache, custom_fds[fd].data_len) = %d\n", memcmp(custom_fds[fd].flash_file, custom_fds[fd].cache, custom_fds[fd].data_len));
//         printf("custom_fds[fd].file = %p\n", custom_fds[fd].flash_file);
//         printf("custom_fds[fd].data_len = %d\n", custom_fds[fd].data_len);

//         // no changes to write to flash
//         return(0);
//     }

//     if (custom_fds[fd].cache)
//     {
//         // update trailer

//         // set size and status
//         custom_fds[fd].cache_trailer.file_size = custom_fds[fd].data_len + sizeof(FILE_TRAILER_T);
//         custom_fds[fd].cache_trailer.file_status = (custom_fds[fd].file_status & (~STS_DUPLICATE));
//         custom_fds[fd].cache_trailer.crc = picofs_calculate_crc32(custom_fds[fd].cache, custom_fds[fd].data_len);

//         // append trailer to end of cached file 
//         if ((custom_fds[fd].data_len + sizeof(FILE_TRAILER_T)) < custom_fds[fd].cache_len)
//         {
//             memcpy(custom_fds[fd].cache + custom_fds[fd].data_len, &(custom_fds[fd].cache_trailer), sizeof(FILE_TRAILER_T));
//             err = 0;

//             // // TEST TEST TEST  catch file close with accidental 0xFF padding 
//             // if (custom_fds[fd].data_len > 0)
//             // {
//             //     if (custom_fds[fd].cache[custom_fds[fd].data_len - 1] == 0xFF)
//             //     {
//             //         // Hardcoded breakpoint instruction tells the SWD debugger to freeze right here
//             //         __asm volatile("bkpt #0");             
//             //     }
//             // }            
//         }
//         else if (custom_fds[fd].cache_len > sizeof(FILE_TRAILER_T))
//         {
//             picofs_printf("picoFS: discarded last %d bytes written to file %s due to lack of cache on close\n", sizeof(FILE_TRAILER_T) - (custom_fds[fd].cache_len - custom_fds[fd].data_len), custom_fds[fd].cache_trailer.name);
//             custom_fds[fd].data_len = custom_fds[fd].cache_len - sizeof(FILE_TRAILER_T);
//             memcpy(custom_fds[fd].cache + custom_fds[fd].data_len, &(custom_fds[fd].cache_trailer), sizeof(FILE_TRAILER_T));
//             err = 0;            
//         }
//         else
//         {
//             //TODO: expand cache as needed
//             picofs_printf("picoFS: out of cache appending trailer to %s for write to flash\n",custom_fds[fd].cache_trailer.name);
//             err = -2;            
//         }

//         // pad cache with consolidated files
//         if (!err)
//         {
//             padding_len = custom_fds[fd].cache_trailer.file_size%256?(256 - custom_fds[fd].cache_trailer.file_size%256):0;

//             if (padding_len)
//             {
//                 picofs_consolidate_files_to_buffer(custom_fds[fd].cache + custom_fds[fd].cache_trailer.file_size, padding_len, custom_fds[fd].cache_trailer.file_id);
//             }
//         }

//         if (!picofs_find_contiguous_free_area(custom_fds[fd].cache_trailer.file_size, &erased_area, &erased_area_size, PFS_ALIGN_PAGE) && (err == 0))
//         {
//             picofs_flash_program(erased_area, custom_fds[fd].cache, custom_fds[fd].cache_trailer.file_size + padding_len);
//             err = 0;

//             // update file descriptor flash info
//             custom_fds[fd].flash_file = erased_area;
//             custom_fds[fd].flash_file_len = custom_fds[fd].cache_trailer.file_size;
//             custom_fds[fd].flash_file_trailer = (FILE_TRAILER_T *)(custom_fds[fd].flash_file + custom_fds[fd].flash_file_len - sizeof(FILE_TRAILER_T));
//         }
//         else
//         {
//             picofs_printf("picoFS: out of space writing %s to flash [%d bytes]\n",custom_fds[fd].cache_trailer.name, custom_fds[fd].cache_trailer.file_size);
//             err = -2;
//         }

//         if (!err && !disable_purge)
//         {
//             picofs_purge_duplicates(custom_fds[fd].cache_trailer.name, custom_fds[fd].cache_trailer.file_id);
//         }
//     }
    
//     // handle pending deletion of the fid used prior to rollover
//     if (custom_fds[fd].rollover_fid != FS_INVALID_FID)
//     {
//         picofs_unlink_by_fid(custom_fds[fd].rollover_fid);
//         custom_fds[fd].rollover_fid = FS_INVALID_FID;
//     }
    
//     // increment sequence number   //TODO: this is only needed for msync, if closing the file this is not needed
//     picofs_increment_sequence_schedule_rollover(fd);

//     // update global list of files
//     picofs_refresh_files();

//     tab_completion_sequence++;

//     return(err);
// }

// /*!
//  * \brief flush file cache to flash --THIS IS USED FOR REGULAR FILES THAT FULLY FIT WITHIN RAM CACHE--
//  *
//  * \param fd              file descriptor
//  * \param disable_purge   do not purge duplicate filenames (only used when already executing a purge)
//  * \return 0 on success
//  */
// int picofs_sync_file_regular(int fd, bool disable_purge)
// {
//     int err = -1;
//     uint8_t *erased_area;
//     size_t erased_area_size;
//     size_t padding_len = 0;
//     uint32_t pre_pad = 0;
//     size_t total_record_len = 0;

//     if (!((fd >= 0) && (fd < FS_MAX_FILE_DESCRIPTORS)))
//     {
//         return(err);
//     }

//     if (!custom_fds[fd].in_use)
//     {
//         return(err);
//     }

//     // check if file has changed (guard flash_file_trailer and flash_file against NULL on new files)
//     if (custom_fds[fd].cache && 
//         custom_fds[fd].flash_file &&
//         custom_fds[fd].flash_file_trailer &&
//         !(custom_fds[fd].cache_trailer.file_status & STS_DUPLICATE) &&
//         (custom_fds[fd].file_status == custom_fds[fd].flash_file_trailer->file_status) &&
//         picofs_cache_contains_entire_file(fd) &&
//         (custom_fds[fd].flash_file_len == (custom_fds[fd].data_len + sizeof(FILE_TRAILER_T))) &&
//         (memcmp(custom_fds[fd].flash_file, custom_fds[fd].cache, custom_fds[fd].data_len) == 0))
//     {
//         picofs_printf("Aborting sync as file has not changed!\n");
//         return(0);
//     }

//     if (custom_fds[fd].cache)
//     {
//         // Compute 0..3 bytes of 0xFF padding needed BEFORE file data so
//         // (pre_pad + data_len) is divisible by 4, guaranteeing FILE_TRAILER_T is 4-byte aligned.
//         uint32_t data_misalign = custom_fds[fd].data_len & 3u;
//         pre_pad = data_misalign ? (4u - data_misalign) : 0u;

//         // Clamp data_len if pre_pad + data_len + sizeof(FILE_TRAILER_T) exceeds cache_len
//         if ((pre_pad + custom_fds[fd].data_len + sizeof(FILE_TRAILER_T)) > custom_fds[fd].cache_len)
//         {
//             if (custom_fds[fd].cache_len > (pre_pad + sizeof(FILE_TRAILER_T)))
//             {
//                 size_t new_data_len = custom_fds[fd].cache_len - pre_pad - sizeof(FILE_TRAILER_T);
//                 // Re-evaluate pre_pad for the truncated length so alignment stays exact
//                 data_misalign = new_data_len & 3u;
//                 pre_pad = data_misalign ? (4u - data_misalign) : 0u;
//                 new_data_len = custom_fds[fd].cache_len - pre_pad - sizeof(FILE_TRAILER_T);

//                 picofs_printf("picoFS: discarded last %d bytes written to file %s due to lack of cache on close\n",
//                               (int)(custom_fds[fd].data_len - new_data_len), custom_fds[fd].cache_trailer.name);
//                 custom_fds[fd].data_len = new_data_len;
//             }
//             else
//             {
//                 picofs_printf("picoFS: out of cache appending trailer to %s for write to flash\n", custom_fds[fd].cache_trailer.name);
//                 return(-2);
//             }
//         }

//         // Update trailer fields using the original unshifted cache data
//         custom_fds[fd].cache_trailer.file_size = custom_fds[fd].data_len + sizeof(FILE_TRAILER_T);
//         custom_fds[fd].cache_trailer.file_status = (custom_fds[fd].file_status & (~STS_DUPLICATE));
//         custom_fds[fd].cache_trailer.crc = picofs_calculate_crc32(custom_fds[fd].cache, custom_fds[fd].data_len);

//         // Shift payload right by pre_pad bytes and fill leading gap with erased flash value (0xFF)
//         if (pre_pad > 0)
//         {
//             memmove(custom_fds[fd].cache + pre_pad, custom_fds[fd].cache, custom_fds[fd].data_len);
//             memset(custom_fds[fd].cache, FS_ERASED_CELL_VALUE, pre_pad);
//         }

//         // Append trailer to end of shifted data (guaranteed 4-byte aligned in RAM and on flash)
//         memcpy(custom_fds[fd].cache + pre_pad + custom_fds[fd].data_len, &(custom_fds[fd].cache_trailer), sizeof(FILE_TRAILER_T));
//         err = 0;

//         total_record_len = pre_pad + custom_fds[fd].cache_trailer.file_size;

//         // Pad remainder of 256-byte flash page with consolidated files (clamped to cache_len)
//         padding_len = (total_record_len % 256u) ? (256u - (total_record_len % 256u)) : 0u;
//         if ((total_record_len + padding_len) > custom_fds[fd].cache_len)
//         {
//             padding_len = custom_fds[fd].cache_len - total_record_len;
//         }

//         if (padding_len > 0)
//         {
//             picofs_consolidate_files_to_buffer((char *)(custom_fds[fd].cache + total_record_len), (int)padding_len, custom_fds[fd].cache_trailer.file_id);
//         }

//         if (!picofs_find_contiguous_free_area(total_record_len + padding_len, &erased_area, &erased_area_size, PFS_ALIGN_PAGE) && (err == 0))
//         {
//             picofs_flash_program(erased_area, custom_fds[fd].cache, total_record_len + padding_len);
//             err = 0;

//             // Update file descriptor flash info (flash_file points past pre_pad to actual payload)
//             custom_fds[fd].flash_file = erased_area + pre_pad;
//             custom_fds[fd].flash_file_len = custom_fds[fd].cache_trailer.file_size;
//             custom_fds[fd].flash_file_trailer = (FILE_TRAILER_T *)(custom_fds[fd].flash_file + custom_fds[fd].flash_file_len - sizeof(FILE_TRAILER_T));

//             // Restore unshifted payload in RAM cache in case file remains open (e.g. fsync/msync)
//             if (pre_pad > 0)
//             {
//                 memmove(custom_fds[fd].cache, custom_fds[fd].cache + pre_pad, custom_fds[fd].data_len);
//             }
//         }
//         else
//         {
//             picofs_printf("picoFS: out of space writing %s to flash [%d bytes]\n", custom_fds[fd].cache_trailer.name, (int)custom_fds[fd].cache_trailer.file_size);
//             err = -2;
//         }

//         if (!err && !disable_purge)
//         {
//             picofs_purge_duplicates(custom_fds[fd].cache_trailer.name, custom_fds[fd].cache_trailer.file_id);
//         }
//     }
    
//     // handle pending deletion of the fid used prior to rollover
//     if (custom_fds[fd].rollover_fid != FS_INVALID_FID)
//     {
//         picofs_unlink_by_fid(custom_fds[fd].rollover_fid);
//         custom_fds[fd].rollover_fid = FS_INVALID_FID;
//     }
    
//     // increment sequence number
//     picofs_increment_sequence_schedule_rollover(fd);

//     // update global list of files
//     picofs_refresh_files();

//     tab_completion_sequence++;

//     return(err);
// }

// /*!
//  * \brief flush file cache to flash --THIS IS USED FOR REGULAR FILES THAT FULLY FIT WITHIN RAM CACHE--
//  *
//  * \param fd              file descriptor
//  * \param disable_purge   do not purge duplicate filenames (only used when already executing a purge)
//  * \return 0 on success
//  */
// int picofs_sync_file_regular(int fd, bool disable_purge)
// {
//     int err = -1;
//     uint8_t *erased_area;
//     size_t erased_area_size;
//     uint8_t page_buf[256] __attribute__((aligned(4)));

//     if (!((fd >= 0) && (fd < FS_MAX_FILE_DESCRIPTORS)))
//     {
//         return(err);
//     }

//     if (!custom_fds[fd].in_use)
//     {
//         return(err);
//     }

//     // Check if file has changed (guard flash_file and flash_file_trailer against NULL on new files)
//     if (custom_fds[fd].cache && 
//         custom_fds[fd].flash_file &&
//         custom_fds[fd].flash_file_trailer &&
//         !(custom_fds[fd].cache_trailer.file_status & STS_DUPLICATE) &&
//         (custom_fds[fd].file_status == custom_fds[fd].flash_file_trailer->file_status) &&
//         picofs_cache_contains_entire_file(fd) &&
//         (custom_fds[fd].flash_file_len == (custom_fds[fd].data_len + sizeof(FILE_TRAILER_T))) &&
//         (memcmp(custom_fds[fd].flash_file, custom_fds[fd].cache, custom_fds[fd].data_len) == 0))
//     {
//         picofs_printf("Aborting sync as file has not changed!\n");
//         return(0);
//     }

//     if (custom_fds[fd].cache)
//     {
//         // Update trailer fields
//         custom_fds[fd].cache_trailer.file_size = custom_fds[fd].data_len + sizeof(FILE_TRAILER_T);
//         custom_fds[fd].cache_trailer.file_status = (custom_fds[fd].file_status & (~STS_DUPLICATE));
//         custom_fds[fd].cache_trailer.crc = picofs_calculate_crc32(custom_fds[fd].cache, custom_fds[fd].data_len);

//         // Append trailer directly after data_len WITHOUT shifting custom_fds[fd].cache[0 .. data_len - 1]
//         if ((custom_fds[fd].data_len + sizeof(FILE_TRAILER_T)) <= custom_fds[fd].cache_len)
//         {
//             memcpy(custom_fds[fd].cache + custom_fds[fd].data_len, &(custom_fds[fd].cache_trailer), sizeof(FILE_TRAILER_T));
//             err = 0;
//         }
//         else if (custom_fds[fd].cache_len > sizeof(FILE_TRAILER_T))
//         {
//             picofs_printf("picoFS: discarded last %d bytes written to file %s due to lack of cache on close\n",
//                           (int)(sizeof(FILE_TRAILER_T) - (custom_fds[fd].cache_len - custom_fds[fd].data_len)),
//                           custom_fds[fd].cache_trailer.name);
//             custom_fds[fd].data_len = custom_fds[fd].cache_len - sizeof(FILE_TRAILER_T);
//             custom_fds[fd].cache_trailer.file_size = custom_fds[fd].cache_len;
//             custom_fds[fd].cache_trailer.crc = picofs_calculate_crc32(custom_fds[fd].cache, custom_fds[fd].data_len);
//             memcpy(custom_fds[fd].cache + custom_fds[fd].data_len, &(custom_fds[fd].cache_trailer), sizeof(FILE_TRAILER_T));
//             err = 0;            
//         }
//         else
//         {
//             picofs_printf("picoFS: out of cache appending trailer to %s for write to flash\n", custom_fds[fd].cache_trailer.name);
//             err = -2;            
//         }

//         if (err == 0)
//         {
//             size_t raw_len = custom_fds[fd].cache_trailer.file_size; // data_len + sizeof(FILE_TRAILER_T)
//             uint32_t data_misalign = custom_fds[fd].data_len & 3u;
//             uint32_t pre_pad = data_misalign ? (4u - data_misalign) : 0u;
//             size_t total_len = pre_pad + raw_len;
//             size_t padding_len = (total_len % 256u) ? (256u - (total_len % 256u)) : 0u;
//             size_t flash_write_len = total_len + padding_len; // Always a multiple of 256 bytes

//             if (!picofs_find_contiguous_free_area(flash_write_len, &erased_area, &erased_area_size, PFS_ALIGN_PAGE))
//             {
//                 if (pre_pad == 0)
//                 {
//                     // Fast path: already 4-byte aligned, pack trailing space and program directly
//                     if (padding_len > 0)
//                     {
//                         if ((raw_len + padding_len) <= custom_fds[fd].cache_len)
//                         {
//                             picofs_consolidate_files_to_buffer((char *)(custom_fds[fd].cache + raw_len), (int)padding_len, custom_fds[fd].cache_trailer.file_id);
//                             picofs_flash_program(erased_area, custom_fds[fd].cache, flash_write_len);
//                         }
//                         else
//                         {
//                             // If cache_len is not a multiple of 256, stage only the final partial page in page_buf
//                             size_t full_pages_bytes = (raw_len / 256u) * 256u;
//                             size_t rem = raw_len - full_pages_bytes;
//                             if (full_pages_bytes > 0)
//                             {
//                                 picofs_flash_program(erased_area, custom_fds[fd].cache, full_pages_bytes);
//                             }
//                             memset(page_buf, FS_ERASED_CELL_VALUE, sizeof(page_buf));
//                             memcpy(page_buf, custom_fds[fd].cache + full_pages_bytes, rem);
//                             picofs_consolidate_files_to_buffer((char *)(page_buf + rem), (int)(256u - rem), custom_fds[fd].cache_trailer.file_id);
//                             picofs_flash_program(erased_area + full_pages_bytes, page_buf, 256u);
//                         }
//                     }
//                     else
//                     {
//                         picofs_flash_program(erased_area, custom_fds[fd].cache, flash_write_len);
//                     }
//                 }
//                 else
//                 {
//                     // Unaligned path: keep custom_fds[fd].cache untouched and stream 256-byte pages via page_buf
//                     size_t src_offset = 0;
//                     size_t dst_offset = 0;

//                     // Page 0: prepend `pre_pad` bytes of 0xFF before the start of cache data
//                     memset(page_buf, FS_ERASED_CELL_VALUE, sizeof(page_buf));
//                     size_t first_chunk = (raw_len < (256u - pre_pad)) ? raw_len : (256u - pre_pad);
//                     memcpy(page_buf + pre_pad, custom_fds[fd].cache, first_chunk);
//                     src_offset += first_chunk;

//                     if (src_offset == raw_len)
//                     {
//                         // Entire file + trailer fit inside Page 0; pack any remaining bytes in Page 0
//                         size_t used_in_page = pre_pad + first_chunk;
//                         if (used_in_page < 256u)
//                         {
//                             picofs_consolidate_files_to_buffer((char *)(page_buf + used_in_page), (int)(256u - used_in_page), custom_fds[fd].cache_trailer.file_id);
//                         }
//                     }

//                     picofs_flash_program(erased_area + dst_offset, page_buf, 256u);
//                     dst_offset += 256u;

//                     // Subsequent pages (if raw_len spilled past Page 0)
//                     while (src_offset < raw_len)
//                     {
//                         size_t chunk = ((raw_len - src_offset) < 256u) ? (raw_len - src_offset) : 256u;
//                         memset(page_buf, FS_ERASED_CELL_VALUE, sizeof(page_buf));
//                         memcpy(page_buf, custom_fds[fd].cache + src_offset, chunk);
//                         src_offset += chunk;

//                         if (chunk < 256u)
//                         {
//                             // Final partial page: pack consolidated files into the remaining space
//                             picofs_consolidate_files_to_buffer((char *)(page_buf + chunk), (int)(256u - chunk), custom_fds[fd].cache_trailer.file_id);
//                         }

//                         picofs_flash_program(erased_area + dst_offset, page_buf, 256u);
//                         dst_offset += 256u;
//                     }
//                 }

//                 // Update file descriptor flash info (flash_file points past pre_pad to actual payload)
//                 custom_fds[fd].flash_file = erased_area + pre_pad;
//                 custom_fds[fd].flash_file_len = custom_fds[fd].cache_trailer.file_size;
//                 custom_fds[fd].flash_file_trailer = (FILE_TRAILER_T *)(custom_fds[fd].flash_file + custom_fds[fd].flash_file_len - sizeof(FILE_TRAILER_T));
//             }
//             else
//             {
//                 picofs_printf("picoFS: out of space writing %s to flash [%d bytes]\n", custom_fds[fd].cache_trailer.name, (int)custom_fds[fd].cache_trailer.file_size);
//                 err = -2;
//             }
//         }

//         if (!err && !disable_purge)
//         {
//             picofs_purge_duplicates(custom_fds[fd].cache_trailer.name, custom_fds[fd].cache_trailer.file_id);
//         }
//     }
    
//     // Handle pending deletion of the fid used prior to rollover
//     if (custom_fds[fd].rollover_fid != FS_INVALID_FID)
//     {
//         picofs_unlink_by_fid(custom_fds[fd].rollover_fid);
//         custom_fds[fd].rollover_fid = FS_INVALID_FID;
//     }
    
//     // Increment sequence number
//     picofs_increment_sequence_schedule_rollover(fd);

//     // Update global list of files
//     picofs_refresh_files();

//     tab_completion_sequence++;

//     return(err);
// }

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

    // Check if file has changed (ignore STS_TAIL_PAD_MASK bits in status comparison)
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

    if (custom_fds[fd].cache)
    {
        uint32_t tail_pad = (4u - (custom_fds[fd].data_len & 3u)) & 3u;

        // Ensure data_len + tail_pad + trailer fits in cache_len
        if ((custom_fds[fd].data_len + tail_pad + sizeof(FILE_TRAILER_T)) > custom_fds[fd].cache_len)
        {
            if (custom_fds[fd].cache_len > sizeof(FILE_TRAILER_T))
            {
                // Round available payload space down to a 4-byte boundary (tail_pad = 0)
                size_t new_data_len = (custom_fds[fd].cache_len - sizeof(FILE_TRAILER_T)) & ~3u;
                picofs_printf("picoFS: discarded last %d bytes written to file %s due to lack of cache on close\n",
                              (int)(custom_fds[fd].data_len - new_data_len), custom_fds[fd].cache_trailer.name);
                custom_fds[fd].data_len = new_data_len;
                tail_pad = 0;
            }
            else
            {
                picofs_printf("picoFS: out of cache appending trailer to %s for write to flash\n", custom_fds[fd].cache_trailer.name);
                return(-2);
            }
        }

        // Write 0..3 bytes of 0xFF tail padding right after data_len
        if (tail_pad > 0)
        {
            memset(custom_fds[fd].cache + custom_fds[fd].data_len, FS_ERASED_CELL_VALUE, tail_pad);
        }

        size_t padded_data_len = custom_fds[fd].data_len + tail_pad;

        // Update trailer: file_size and CRC cover (data_len + tail_pad) so flash verification matches directly
        custom_fds[fd].cache_trailer.file_size = padded_data_len + sizeof(FILE_TRAILER_T);
        custom_fds[fd].cache_trailer.file_status = PICOFS_SET_TAIL_PAD(custom_fds[fd].file_status & (~STS_DUPLICATE), tail_pad);
        custom_fds[fd].cache_trailer.crc = picofs_calculate_crc32(custom_fds[fd].cache, padded_data_len);

        // Append trailer at 4-byte-aligned offset (padded_data_len)
        memcpy(custom_fds[fd].cache + padded_data_len, &(custom_fds[fd].cache_trailer), sizeof(FILE_TRAILER_T));
        err = 0;

        size_t record_len = custom_fds[fd].cache_trailer.file_size; // Always a multiple of 4
        size_t padding_len = (record_len % 256u) ? (256u - (record_len % 256u)) : 0u;
        size_t flash_write_len = record_len + padding_len;

        if (!picofs_find_contiguous_free_area(flash_write_len, &erased_area, &erased_area_size, PFS_ALIGN_PAGE))
        {
            if (padding_len > 0)
            {
                if (flash_write_len <= custom_fds[fd].cache_len)
                {
                    picofs_consolidate_files_to_buffer((char *)(custom_fds[fd].cache + record_len), (int)padding_len, custom_fds[fd].cache_trailer.file_id);
                    picofs_flash_program(erased_area, custom_fds[fd].cache, flash_write_len);
                }
                else
                {
                    // Stage only the final partial page in page_buf if cache_len isn't page-aligned
                    size_t full_pages_bytes = (record_len / 256u) * 256u;
                    size_t rem = record_len - full_pages_bytes;
                    if (full_pages_bytes > 0)
                    {
                        picofs_flash_program(erased_area, custom_fds[fd].cache, full_pages_bytes);
                    }
                    memset(page_buf, FS_ERASED_CELL_VALUE, sizeof(page_buf));
                    memcpy(page_buf, custom_fds[fd].cache + full_pages_bytes, rem);
                    picofs_consolidate_files_to_buffer((char *)(page_buf + rem), (int)(256u - rem), custom_fds[fd].cache_trailer.file_id);
                    picofs_flash_program(erased_area + full_pages_bytes, page_buf, 256u);
                }
            }
            else
            {
                picofs_flash_program(erased_area, custom_fds[fd].cache, flash_write_len);
            }

            // Update file descriptor flash info (both flash_file and flash_file_trailer are 4-byte aligned!)
            custom_fds[fd].flash_file = erased_area;
            custom_fds[fd].flash_file_len = custom_fds[fd].cache_trailer.file_size;
            custom_fds[fd].flash_file_trailer = (FILE_TRAILER_T *)(custom_fds[fd].flash_file + custom_fds[fd].flash_file_len - sizeof(FILE_TRAILER_T));
        }
        else
        {
            picofs_printf("picoFS: out of space writing %s to flash [%d bytes]\n", custom_fds[fd].cache_trailer.name, (int)custom_fds[fd].cache_trailer.file_size);
            err = -2;
        }

        if (!err && !disable_purge)
        {
            picofs_purge_duplicates(custom_fds[fd].cache_trailer.name, custom_fds[fd].cache_trailer.file_id);
        }
    }
    
    // Handle pending deletion of the fid used prior to rollover
    if (custom_fds[fd].rollover_fid != FS_INVALID_FID)
    {
        picofs_unlink_by_fid(custom_fds[fd].rollover_fid);
        custom_fds[fd].rollover_fid = FS_INVALID_FID;
    }
    
    // Increment sequence number
    picofs_increment_sequence_schedule_rollover(fd);

    // Update global list of files
    picofs_refresh_files();

    tab_completion_sequence++;

    return(err);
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

// /*!
//  * \brief flush LARGE file cache to flash --THIS IS USED FOR FILES THAT DON'T FIT IN THE RAM CACHE-- 
//  *
//  * \param fd              file descriptor
//  * \param disable_purge   do not purge duplicate filenames (only used when already executing a purge)
//  * \return 0 on success
//  */
// int picofs_sync_file_large(int fd, bool disable_purge)
// {
//     int err = -1;
//     int i;
//     uint8_t *erased_area;
//     size_t erased_area_size;
//     int padding_len = 0;
//     int cache_index = 0;
//     int saved_cache_index = 0;
//     uint32_t ram_crc = 0;
//     uint32_t flash_crc = 0;
//     uint32_t combined_crc = 0;
//     uint32_t final_crc = 0;  
//     size_t left_over_trailer = 0;  

//     if (!((fd >=0) && (fd < FS_MAX_FILE_DESCRIPTORS)))
//     {
//         return(-1);
//     }

//     if (!custom_fds[fd].in_use)
//     {
//         return(-2);
//     }

//     if (custom_fds[fd].data_offset <= custom_fds[fd].cache_offset)
//     {
//         return(-3);
//     }

//     cache_index = custom_fds[fd].data_offset - custom_fds[fd].cache_offset;
//     //picofs_printf("ci = %0x do = %0x co = %0x\n", cache_index, custom_fds[fd].data_offset, custom_fds[fd].cache_offset);

//     if (custom_fds[fd].cache)
//     {
//         // update trailer

//         // set size and status
//         custom_fds[fd].cache_trailer.file_size = custom_fds[fd].data_len + sizeof(FILE_TRAILER_T);
//         custom_fds[fd].cache_trailer.file_status = custom_fds[fd].file_status;

//         // calculate the file CRC in two parts 1) portion of file already in flash 2) remainder of file still in the RAM cache
//         flash_crc = picofs_calculate_crc32(custom_fds[fd].flash_reserved_start, custom_fds[fd].cache_offset);
//         ram_crc =   picofs_calculate_crc32(custom_fds[fd].cache, cache_index);      

//         // calculate the crc of the two blocks concatenated
//         combined_crc = picofs_combine_crc32(flash_crc, ram_crc, cache_index);
//         custom_fds[fd].cache_trailer.crc = combined_crc; /* ^ 0xFFFFFFFF;*/

//         // check if trailer fits entirely in buffer for final data write to flash
//         if ((cache_index + sizeof(FILE_TRAILER_T)) < custom_fds[fd].cache_len)
//         {
//             left_over_trailer = 0;
//         }
//         else
//         {
//             left_over_trailer = cache_index + sizeof(FILE_TRAILER_T) - custom_fds[fd].cache_len;
//         }

//         if (left_over_trailer > sizeof(FILE_TRAILER_T))
//         {
//             picofs_printf("picofs: Internal error : left_over_trailer is too big!!!!! %0x\n", left_over_trailer);
//             return(-4);
//         }
        
//         // copy as much of trailer into cache as will fit
//         memcpy(custom_fds[fd].cache + cache_index, &(custom_fds[fd].cache_trailer), (sizeof(FILE_TRAILER_T) - left_over_trailer));

//         // compute padding for final data write
//         padding_len = left_over_trailer?0:(cache_index + sizeof(FILE_TRAILER_T))%256?(256 - (cache_index + sizeof(FILE_TRAILER_T))%256):0;
//         //picofs_printf("padding length = %0x left_over_trailer = %0x\n", padding_len, left_over_trailer);
//         //picofs_printf("writing FINAL pages to flash @ %0x with size = %0x [datalen = %0x]\n", custom_fds[fd].reserved_flash_start + custom_fds[fd].cache_offset, cache_index + sizeof(FILE_TRAILER_T) - left_over_trailer + padding_len, cache_index);
//         picofs_flash_program(custom_fds[fd].flash_reserved_start + custom_fds[fd].cache_offset, custom_fds[fd].cache, cache_index + sizeof(FILE_TRAILER_T) - left_over_trailer + padding_len);

//         if (!left_over_trailer)
//         {
//             // final page writen
//             err = 0;
//         }
//         else
//         {
//             // additional page required to write remainder of the trailer
            
//             // clear the cache 
//             memset(custom_fds[fd].cache, FS_ERASED_CELL_VALUE, custom_fds[fd].cache_len);

//             // shift the cache window 
//             custom_fds[fd].cache_offset += custom_fds[fd].cache_len;

//             // copy remainder of trailer into cache
//             memcpy(custom_fds[fd].cache, ((char *)&(custom_fds[fd].cache_trailer))+(sizeof(FILE_TRAILER_T) - left_over_trailer), left_over_trailer);
//             //printf("last page containing trailer\n");
//             hex_dump(custom_fds[fd].cache, FS_PAGE_SIZE);
//             //picofs_printf("writing LEFT OVER trailer single page to flash @ %0x with size = %d\n", custom_fds[fd].reserved_flash_start + custom_fds[fd].cache_offset, FS_PAGE_SIZE);
//             picofs_flash_program(custom_fds[fd].flash_reserved_start + custom_fds[fd].cache_offset, custom_fds[fd].cache, FS_PAGE_SIZE); 
            
//             // final page written
//             err = 0;
//         }

//         if (!err && !disable_purge)
//         {
//             picofs_purge_duplicates(custom_fds[fd].cache_trailer.name, custom_fds[fd].cache_trailer.file_id);
//         }  
//     }
    
//     // handle pending deletion of the fid used prior to rollover
//     if (custom_fds[fd].rollover_fid != FS_INVALID_FID)
//     {
//         picofs_unlink_by_fid(custom_fds[fd].rollover_fid);
//         custom_fds[fd].rollover_fid = FS_INVALID_FID;
//     }

//     // update global list of files
//     picofs_refresh_files();

//     tab_completion_sequence++;


//     final_crc = picofs_calculate_crc32(custom_fds[fd].flash_reserved_start, custom_fds[fd].data_len);

//     //picofs_printf("FINAL_DATA_LEN = %d\n\nFILE CRC SUMMARY\nflash=%0x\nram=%0x\ncombined=%0x\nfinal=%0x\n", custom_fds[fd].data_len, flash_crc, ram_crc, combined_crc, final_crc);

//     return(err);
// }

int picofs_sync_file_large(int fd, bool disable_purge)
{
    int err = -1;
    int padding_len = 0;
    int cache_index = 0;
    uint32_t ram_crc = 0;
    uint32_t flash_crc = 0;
    uint32_t combined_crc = 0;
    uint32_t final_crc = 0;  
    size_t left_over_trailer = 0;  

    if (!((fd >= 0) && (fd < FS_MAX_FILE_DESCRIPTORS)))
    {
        return(-1);
    }

    if (!custom_fds[fd].in_use)
    {
        return(-2);
    }

    if (custom_fds[fd].data_offset <= custom_fds[fd].cache_offset)
    {
        return(-3);
    }

    cache_index = custom_fds[fd].data_offset - custom_fds[fd].cache_offset;

    if (custom_fds[fd].cache)
    {
        // Pad payload tail to a 4-byte boundary so FILE_TRAILER_T is always 4-byte aligned
        // while preserving 64KB alignment at flash_reserved_start.
        uint32_t tail_misalign = custom_fds[fd].data_len & 3u;
        uint32_t tail_pad = tail_misalign ? (4u - tail_misalign) : 0u;
        if (tail_pad != 0)
        {
            memset(custom_fds[fd].cache + cache_index, FS_ERASED_CELL_VALUE, tail_pad);
            cache_index += tail_pad;
            custom_fds[fd].data_offset += tail_pad;
            custom_fds[fd].data_len += tail_pad;
        }

        custom_fds[fd].cache_trailer.file_size = custom_fds[fd].data_len + sizeof(FILE_TRAILER_T);
        custom_fds[fd].cache_trailer.file_status = PICOFS_SET_TAIL_PAD(custom_fds[fd].file_status, tail_pad);


        // set size and status
        custom_fds[fd].cache_trailer.file_size = custom_fds[fd].data_len + sizeof(FILE_TRAILER_T);
        custom_fds[fd].cache_trailer.file_status = custom_fds[fd].file_status;

        // calculate the file CRC in two parts: 1) already in flash, 2) remainder in RAM cache
        flash_crc = picofs_calculate_crc32(custom_fds[fd].flash_reserved_start, custom_fds[fd].cache_offset);
        ram_crc = picofs_calculate_crc32(custom_fds[fd].cache, cache_index);      

        // calculate the crc of the two blocks concatenated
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
            picofs_printf("picofs: Internal error : left_over_trailer is too big!!!!! %0x\n", left_over_trailer);
            return(-4);
        }
        
        // copy as much of trailer into cache as will fit
        size_t trailer_in_cache = sizeof(FILE_TRAILER_T) - left_over_trailer;
        memcpy(custom_fds[fd].cache + cache_index, &(custom_fds[fd].cache_trailer), trailer_in_cache);

        // compute padding for final 256-byte page write and fill unused page bytes with 0xFF
        size_t write_len = cache_index + trailer_in_cache;
        padding_len = left_over_trailer ? 0 : ((write_len % 256u) ? (256u - (write_len % 256u)) : 0);
        if (padding_len > 0)
        {
            memset(custom_fds[fd].cache + write_len, FS_ERASED_CELL_VALUE, padding_len);
        }

        picofs_flash_program(custom_fds[fd].flash_reserved_start + custom_fds[fd].cache_offset, custom_fds[fd].cache, write_len + padding_len);

        if (!left_over_trailer)
        {
            err = 0;
        }
        else
        {
            // clear the cache with erased flash value before writing remainder of trailer
            memset(custom_fds[fd].cache, FS_ERASED_CELL_VALUE, custom_fds[fd].cache_len);

            // shift the cache window 
            custom_fds[fd].cache_offset += custom_fds[fd].cache_len;

            // copy remainder of trailer into cache
            memcpy(custom_fds[fd].cache, ((char *)&(custom_fds[fd].cache_trailer)) + trailer_in_cache, left_over_trailer);
            hex_dump(custom_fds[fd].cache, FS_PAGE_SIZE);
            picofs_flash_program(custom_fds[fd].flash_reserved_start + custom_fds[fd].cache_offset, custom_fds[fd].cache, FS_PAGE_SIZE); 
            
            err = 0;
        }

        if (!err && !disable_purge)
        {
            picofs_purge_duplicates(custom_fds[fd].cache_trailer.name, custom_fds[fd].cache_trailer.file_id);
        }  
    }
    
    // handle pending deletion of the fid used prior to rollover
    if (custom_fds[fd].rollover_fid != FS_INVALID_FID)
    {
        picofs_unlink_by_fid(custom_fds[fd].rollover_fid);
        custom_fds[fd].rollover_fid = FS_INVALID_FID;
    }

    // update global list of files
    picofs_refresh_files();

    tab_completion_sequence++;

    final_crc = picofs_calculate_crc32(custom_fds[fd].flash_reserved_start, custom_fds[fd].data_len);

    return(err);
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
            vPortFree(custom_fds[fd].cache);   // <== DIRTY GREAT BUG!  free of NULL pointer, someone changes it after the previous line runs to check for NULL 
            custom_fds[fd].cache = NULL;
        }

        // clear the cache        
        custom_fds[fd].cache_len = 0;
        custom_fds[fd].cache_offset = 0;
        memset(&custom_fds[fd].cache_trailer, 0, sizeof(FILE_TRAILER_T));
    }

    return(err);
}

/*BUG!!!
cache deallocate crash with attempt to free a NULL pointer -- even though the preceding line checks if pointer is NULL

picoFS: write error shifting cache window -- not on a page boundary 12257
ci = fffffcf1 do = 2cd2 co = 2fe1
picofs: Internal error : left_over_trailer is too big!!!!! ffffed11
padding length = 0 left_over_trailer = ffffed11
writing FINAL pages to flash @ 1c362fe1 with size = 1000 [datalen = fffffcf1]
picofs: error: picofs_flash_program(): invalid page offset (3551201)
writing LEFT OVER trailer single page to flash @ 473317345 with size = 256
picofs: error: picofs_flash_program(): invalid page offset (3555297)

Occured while shelly disvoery was running.  It is possible the file grew too large to fit into cache as it was being written in append mode.
*/


/*!
 * \brief purge files with duplicate names keeping only one file with the given FID
 * \details Duplicate file names may temporarily occur at an intermediate step of certain operations such as copying over
 *          the top of an existing file.  The original file is not deleted until after the copy is completed.  This function
 *          is used to find and eliminate all duplicates at the completeion of the operation.
 * \param[in]   filename     delete all duplicate files with this name
 * 
 * \param[out]  keep_fid     FID of file to keep
 *  *     
 * \return 0 on success
 */
int picofs_purge_duplicates(char *filename, uint8_t keep_fid)
{
    int err = 0;
    int i;
    FILE_TRAILER_T *current = NULL;
    int size_files = 0;

    memset(purge_list, 0, sizeof(purge_list));

    while(!picofs_iter_next_file(&current, false))
    {
        if (current)
        {
            purge_list[current->file_id].valid = true;

            if (!purge_list[current->file_id].trailer || (current->file_sequence >= purge_list[current->file_id].trailer->file_sequence)) 
            {
                purge_list[current->file_id].trailer = current;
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
        for (i=0; i<FS_NUM_FID; i++)
        {
            if ((i != keep_fid) && purge_list[i].valid && !(purge_list[i].trailer->file_status & STS_DELETED) && (strcmp(purge_list[i].trailer->name, filename) == 0))
            {
                picofs_printf("%08d\t%d\t%d\t%s ***PURGED***\n", purge_list[i].trailer->file_size, purge_list[i].trailer->file_id, purge_list[i].trailer->file_sequence, purge_list[i].trailer->name);
                picofs_unlink_by_fid(i); 
                size_files += purge_list[i].trailer->file_size;
            }
        }

        if (size_files)
        {
            picofs_printf("Total size of files purged is %d bytes\n", size_files);
        }
    }        

    return(err);
}


