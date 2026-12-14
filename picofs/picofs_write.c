/**
 * Copyright (c) 2025 NewmanIsTheStar
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>
#include <fcntl.h>
#include <hardware/flash.h>
#include "picofs.h"

//prototypes

// external variables
extern PICOFS_FD_T custom_fds[FS_MAX_FILE_DESCRIPTORS];

//static variables


// int picofs_write(int fd, char *ptr, int len)
// {
//     int err = 0;
//     int i;
//     int cache_index = 0;
//     bool fully_cached = false;

//     if ((fd < 0) || (fd >= FS_MAX_FILE_DESCRIPTORS) || !custom_fds[fd].in_use || !(custom_fds[fd].flags & FWRITE))
//     {
//         errno = EBADF;
//         return(-1);
//     }

//     if (!ptr || (len < 0))
//     {
//         errno = EINVAL;
//         return(-1);
//     }

//     if (len == 0)
//     {
//         return(0);
//     }

//     if ((custom_fds[fd].data >= FLASH_SCAN_START) && (custom_fds[fd].data < FLASH_SCAN_END))
//     {
//         picofs_printf("picoFS: ABORT!!!  data pointer is pointing to flash %p\n", custom_fds[fd].data);
//         return(-88);
//     }

//     if (custom_fds[fd].flags & O_APPEND)
//     {
//         // move data_offset to end of file before each write
//         custom_fds[fd].data_offset = custom_fds[fd].data_len;
//     }

//     fully_cached = picofs_cache_contains_entire_file(fd);

//     for(i=0; i<len; i++)
//     { 
//         // get index within the cache window (cache_offset is the start of the cache window within the file) 
//         cache_index = custom_fds[fd].data_offset + i - custom_fds[fd].cache_offset;

//         if (fully_cached)
//         {
//             // cache holds entire file
//             if (custom_fds[fd].cache_len && (cache_index < (custom_fds[fd].cache_len /*- sizeof(FILE_TRAILER_T)  TODO: handle pathelogical cache expansion during close*/)))
//             {
//                 // data fits within the current cache
//                 custom_fds[fd].data[cache_index] = ptr[i];            
//             }
//             else if (!picofs_cache_expand(fd))
//             {
//                 custom_fds[fd].data[cache_index] = ptr[i];
//             }
//             else if (!picofs_cache_convert_to_large_file(fd, custom_fds[fd].data_offset+i, 4*FS_FILE_CACHE_MAX, PFS_ALIGN_SECTOR))
//             {
//                 picofs_printf("picoFS: converted to large file :: previous cache written to flash\n");
//                 fully_cached = picofs_cache_contains_entire_file(fd);
                
//                 // store data in the first byte of the new cache allocated for the large file
//                 custom_fds[fd].data[0] = ptr[i]; 
//             }
//             else
//             {
//                 picofs_printf("picoFS: write truncated, out of cache\n");
//                 err = -1;
//                 break;
//             }
//         }
//         else
//         {
//              // cache only holds a portion of the file, we move the cache window forward as the file grows
//             if (custom_fds[fd].cache_len && (cache_index >= 0) && (cache_index < (custom_fds[fd].cache_len)))
//             {
//                 // data fits within the cache window
//                 custom_fds[fd].data[cache_index] = ptr[i];            
//             }
//             //else if ((custom_fds[fd].reserved_flash_start + custom_fds[fd].cache_offset + cache_index + FS_PAGE_SIZE) <= custom_fds[fd].reserved_flash_end)  // concern about negative cache_index
//             else if ((custom_fds[fd].flash_reserved_start + custom_fds[fd].cache_offset + custom_fds[fd].cache_len) <= custom_fds[fd].flash_reserved_end)            
//             {
//                 // picofs_printf("writing to flash @ %0x do+i = %0x len = %0x\n", custom_fds[fd].flash_reserved_start + custom_fds[fd].cache_offset, custom_fds[fd].data_offset+i, custom_fds[fd].cache_len);
//                 // write the cache to flash
//                 picofs_flash_program(custom_fds[fd].flash_reserved_start + custom_fds[fd].cache_offset, custom_fds[fd].cache, custom_fds[fd].cache_len);

//                 // clear the cache 
//                 // NB we only support append mode for large files, so no need to populate cache with data pulled from flash
//                 memset(custom_fds[fd].cache, FS_ERASED_CELL_VALUE, custom_fds[fd].cache_len);

//                 // shift the cache window 
//                 custom_fds[fd].cache_offset = custom_fds[fd].data_offset + i;

//                 // sanity check
//                 if(custom_fds[fd].cache_offset % FS_PAGE_SIZE)
//                 {
//                     picofs_printf("picoFS: write error shifting cache window -- not on a page boundary %d\n", custom_fds[fd].cache_offset);
//                     err = -2;
//                     break;                    
//                 }

//                 // store the data in the first byte of the new cache window
//                 custom_fds[fd].data[0] = ptr[i];
//             }
//             else
//             {
//                 picofs_printf("picoFS: write truncated, out of pre-allocated flash s = %0x do+i = %0x ci =%0x e = %0x\n", custom_fds[fd].flash_reserved_start, custom_fds[fd].data_offset+i, cache_index, custom_fds[fd].flash_reserved_end);
//                 //hex_dump(custom_fds[fd].cache, custom_fds[fd].cache_len);
//                 err = -3;
//                 break;
//             }            
//         }
//     }

//     // if (!err)
//     // {
//     //     custom_fds[fd].data_offset += i; 
//     //     //picofs_printf("do = %d dl = %d cl = %d\n", custom_fds[fd].data_offset, custom_fds[fd].data_len, custom_fds[fd].cache_len);
        

//     //     // check if write increased data length
//     //     if (custom_fds[fd].data_offset > custom_fds[fd].data_len)
//     //     {
//     //         // increase data length to match offset 
//     //         custom_fds[fd].data_len = custom_fds[fd].data_offset;

//     //         // sanity check
//     //         if (picofs_cache_contains_entire_file(fd) && (custom_fds[fd].data_offset > custom_fds[fd].cache_len))
//     //         {
//     //             picofs_printf("picofs_write: Internal error. Data offset > Cache length of fully cached file\n");
//     //             custom_fds[fd].data_offset = custom_fds[fd].cache_len;
//     //             err = -12;
//     //         }
//     //     }
//     // }
//     // else
//     // {
//     //     // return the error code rather than bytes written
//     //     i = err;
//     // }

//     if (i > 0)
//     {
//         custom_fds[fd].data_offset += i;
//         if (custom_fds[fd].data_offset > custom_fds[fd].data_len)
//         {
//             custom_fds[fd].data_len = custom_fds[fd].data_offset;
//         }
//         return(i);
//     }

//     return(err ? err : 0);
// }

int picofs_write(int fd, const char *ptr, int len)
{
    int err = 0;
    int i = 0;

    if ((fd < 0) || (fd >= FS_MAX_FILE_DESCRIPTORS) || !custom_fds[fd].in_use || !(custom_fds[fd].flags & FWRITE))
    {
        errno = EBADF;
        return -1;
    }

    if (!ptr || (len < 0))
    {
        errno = EINVAL;
        return -1;
    }

    if (len == 0)
    {
        return 0;
    }

    if (((const char *)custom_fds[fd].data >= FLASH_SCAN_START) && ((const char *)custom_fds[fd].data < FLASH_SCAN_END))
    {
        picofs_printf("picoFS: ABORT!!! data pointer is pointing to flash %p\n", custom_fds[fd].data);
        errno = EFAULT;
        return -1;
    }

    if (custom_fds[fd].flags & O_APPEND)
    {
        custom_fds[fd].data_offset = custom_fds[fd].data_len;
    }

    bool fully_cached = picofs_cache_contains_entire_file(fd);

    for (i = 0; i < len; i++)
    {
        size_t file_pos = custom_fds[fd].data_offset + (size_t)i;

        // Guard against backward seeks before current streaming window
        if (file_pos < custom_fds[fd].cache_offset)
        {
            picofs_printf("picoFS: random backward write not supported on large file\n");
            errno = ESPIPE;
            err = -1;
            break;
        }

        size_t cache_index = file_pos - custom_fds[fd].cache_offset;

        if (fully_cached)
        {
            // Below FS_FILE_CACHE_MAX, trigger expansion early to reserve room for 32B trailer + 3B tail pad.
            // At FS_FILE_CACHE_MAX, allow filling all the way to cache_len so conversion to large file hits an exact sector boundary.
            size_t write_limit = (custom_fds[fd].cache_len < FS_FILE_CACHE_MAX)
                                 ? ((custom_fds[fd].cache_len > (sizeof(FILE_TRAILER_T) + 3u))
                                    ? ((custom_fds[fd].cache_len - sizeof(FILE_TRAILER_T)) & ~3u)
                                    : 0u)
                                 : custom_fds[fd].cache_len;

            if (cache_index < write_limit)
            {
                custom_fds[fd].data[cache_index] = ptr[i];
            }
            else if (!picofs_cache_expand(fd))
            {
                // Re-check write_limit after expansion (in case cache_len just reached FS_FILE_CACHE_MAX)
                custom_fds[fd].data[cache_index] = ptr[i];
            }
            else if (!picofs_cache_convert_to_large_file(fd, file_pos, 4u * FS_FILE_CACHE_MAX, PFS_ALIGN_SECTOR))
            {
                picofs_printf("picoFS: converted to large file :: previous cache written to flash\n");
                fully_cached = picofs_cache_contains_entire_file(fd);
                custom_fds[fd].data[0] = ptr[i];
            }
            else
            {
                picofs_printf("picoFS: write truncated, out of cache\n");
                errno = ENOSPC;
                err = -1;
                break;
            }
        }
        else
        {
            // Ensure this byte + final trailer + max 3B tail-pad still fits inside flash_reserved_end
            size_t required_end_offset = file_pos + 1u + sizeof(FILE_TRAILER_T) + 3u;
            if ((custom_fds[fd].flash_reserved_start + required_end_offset) > custom_fds[fd].flash_reserved_end)
            {
                picofs_printf("picoFS: write truncated, out of pre-allocated flash\n");
                errno = ENOSPC;
                err = -1;
                break;
            }

            if (custom_fds[fd].cache_len && (cache_index < custom_fds[fd].cache_len))
            {
                custom_fds[fd].data[cache_index] = ptr[i];
            }
            else if ((custom_fds[fd].flash_reserved_start + custom_fds[fd].cache_offset + custom_fds[fd].cache_len) <= custom_fds[fd].flash_reserved_end)
            {
                if (picofs_flash_program((char *)(custom_fds[fd].flash_reserved_start + custom_fds[fd].cache_offset),
                                         (char *)custom_fds[fd].cache,
                                         custom_fds[fd].cache_len) != 0)
                {
                    errno = EIO;
                    err = -1;
                    break;
                }

                memset(custom_fds[fd].cache, FS_ERASED_CELL_VALUE, custom_fds[fd].cache_len);
                custom_fds[fd].cache_offset = file_pos;

                if (custom_fds[fd].cache_offset % FS_PAGE_SIZE)
                {
                    picofs_printf("picoFS: write error shifting cache window -- not on a page boundary %zu\n", custom_fds[fd].cache_offset);
                    errno = EIO;
                    err = -1;
                    break;
                }

                custom_fds[fd].data[0] = ptr[i];
            }
            else
            {
                errno = ENOSPC;
                err = -1;
                break;
            }
        }
    }

    if (i > 0)
    {
        custom_fds[fd].data_offset += (size_t)i;
        if (custom_fds[fd].data_offset > custom_fds[fd].data_len)
        {
            custom_fds[fd].data_len = custom_fds[fd].data_offset;
        }
        return i;
    }

    return err ? -1 : 0;
}


// TODO: zero-copy write buffer to file in one shot
int write_buffer_direct(const char* filename, size_t total_bytes) 
{
    // 1. Allocate memory aligned to 4KB page boundaries
    void* buffer = NULL;
    if (posix_memalign(&buffer, 4096, total_bytes) != 0) {
        perror("Failed to allocate aligned memory");
        return -1;
    }

    // Fill your buffer with data here...

    // 2. Open file with O_DIRECT to bypass OS page cache duplication
    int fd = open(filename, O_WRONLY | O_CREAT | O_TRUNC /*| O_DIRECT*/, 0644);
    if (fd < 0) {
        perror("Failed to open file with O_DIRECT");
        free(buffer);
        return -1;
    }

    // 3. Write directly to disk (Zero-copy to page cache)
    ssize_t bytes_written = write(fd, buffer, total_bytes);
    if (bytes_written < 0) {
        perror("Direct write failed");
    }

    close(fd);
    free(buffer);
    return (bytes_written == (ssize_t)total_bytes) ? 0 : -1;
}