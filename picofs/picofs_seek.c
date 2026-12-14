/**
 * Copyright (c) 2025 NewmanIsTheStar
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <stdlib.h>
#include <stdio.h>
#include <errno.h>
#include <string.h>
#include <fcntl.h>
#include "FreeRTOS.h"
#include "picofs.h"



//prototypes

// external variables
extern PICOFS_FD_T custom_fds[FS_MAX_FILE_DESCRIPTORS];

//static variables


/*
• EBADF: The file descriptor (fd) is invalid or not open.
• EINVAL: The whence (or dir) argument is invalid, or the resulting file offset would be negative (e.g., trying to seek backward past the start of the file).
• ESPIPE: The file descriptor is associated with a pipe, socket, or FIFO, which do not support seeking.
*/


// int picofs_lseek(int fd, int ptr, int dir)
// {
//     int err = 0;
//     int i;
//     int cache_index = 0;
//     size_t requested_offset = 0;

//     // TODO: a *lot* of bounds checking and memory allocation! (i.e. seeking outside range of existing file)
//     // ALSO seek should move freely if open read-only
//     switch(dir)
//     {
//     default:
//     case SEEK_SET:
//         requested_offset = ptr;
//         break;
//     case SEEK_CUR:
//         if (ptr >= 0)
//         {
//             requested_offset = custom_fds[fd].data_offset + ptr;
//         }
//         else
//         {
//             if (abs(ptr) <= custom_fds[fd].data_offset)
//             {
//                 requested_offset = custom_fds[fd].data_offset + ptr;
//             }
//             else
//             {
//                 // clip at zero -- expanding backwards beyond start of file is not supported
//                 requested_offset = 0;
//                 err = -1; 
//                 errno = EINVAL;
//             }
//         }
//         break;
//     case SEEK_END: 
//         if (ptr >= 0)
//         {
//             requested_offset = custom_fds[fd].data_len + ptr;
//         }
//         else
//         {
//             if (abs(ptr) <= custom_fds[fd].data_len)
//             {
//                 requested_offset = custom_fds[fd].data_len + ptr;
//             }
//             else
//             {
//                 // clip at zero -- expanding backwards beyond start of file is not supported
//                 requested_offset = 0;
//                 err = -2;
//                 errno = EINVAL; 
//             }
//         }
//         break;
//     }

//     if (!err && !(custom_fds[fd].flags & FWRITE))
//     {
//         //TODO: apparently seek() should allow the pointer (data_offset) to move beyond EOF and subsequent reads should return an empty response or EOF

//         // read only so seek may move freely within the file
//         CLIP(requested_offset, 0, custom_fds[fd].flash_file_len);  
//         custom_fds[fd].data_offset = requested_offset;

//         return custom_fds[fd].data_offset;
//     }

//     if (!err && !picofs_cache_contains_entire_file(fd))
//     {
//         // check if new position is within the existing cache and sequential (i.e. where the data_offset is already) 
//         if ((requested_offset >= custom_fds[fd].cache_offset) && (requested_offset < custom_fds[fd].cache_offset + custom_fds[fd].cache_len) &&
//             (requested_offset == custom_fds[fd].data_offset))
//         {
//             // printf("picofs: seek() cache hit. Writing sequential data.***********************************************************\n");
//         }
//         else // need to move cache window
//         {
//             // printf("picofs: seek() cache miss.  requested_offset = %d data_offset = %d cache range [%p, %p]\n", requested_offset, custom_fds[fd].data_offset, custom_fds[fd].cache_offset, custom_fds[fd].cache_offset+custom_fds[fd].cache_len);
//             cache_index = custom_fds[fd].data_offset - custom_fds[fd].cache_offset;

//             if (cache_index%FS_PAGE_SIZE)
//             {
//                 picofs_printf("picofs: seek error : attempt to move data offset while cache contains an incomplete flash page\n");
//                 err = -3;
//                 errno = EINVAL;
//             }
//             else
//             {
//                 if ((custom_fds[fd].flash_reserved_start + custom_fds[fd].cache_offset + cache_index) <= custom_fds[fd].flash_reserved_end)
//                 {
//                     // picofs_printf("writing to flash @ %0x do+i = %0x len = %0x\n", custom_fds[fd].reserved_flash_start + custom_fds[fd].cache_offset, custom_fds[fd].data_offset+i, custom_fds[fd].cache_len);
//                     // write the cache to flash
//                     picofs_flash_program(custom_fds[fd].flash_reserved_start + custom_fds[fd].cache_offset, custom_fds[fd].cache, cache_index);

//                     // clear the cache 
//                     memset(custom_fds[fd].cache, FS_ERASED_CELL_VALUE, custom_fds[fd].cache_len);

//                     // shift the cache window 
//                     custom_fds[fd].cache_offset = requested_offset;  
//                     custom_fds[fd].data_offset = requested_offset;            
//                 }
//             }
//         }

//         // check if seek exceeded flash reservation
//         if (requested_offset >= (size_t)(custom_fds[fd].flash_reserved_end - custom_fds[fd].flash_reserved_start))
//         {
//             // we do not allow the size of large files to be altered via seek
//             // large files must be truncated and overwritten entirely            
//             picofs_printf("picofs: seek error : attempt to use seek to expand the size of a large file (not supported)\n");
//             custom_fds[fd].data_offset = (size_t)(custom_fds[fd].flash_reserved_end - custom_fds[fd].flash_reserved_start);

//             err = -4;
//             errno = EINVAL;
//         }
//     }

//     if (!err)
//     {
//         custom_fds[fd].data_offset = requested_offset;
//         return custom_fds[fd].data_offset;
//     }
//     else
//     {
//         return(-1);
//     }
// }


// int picofs_lseek(int fd, int ptr, int dir)
// {
//     int err = 0;
//     int cache_index = 0;
//     int64_t target_offset = 0;
//     size_t requested_offset = 0;

//     if ((fd < 0) || (fd >= FS_MAX_FILE_DESCRIPTORS) || !custom_fds[fd].in_use)
//     {
//         errno = EBADF;
//         return(-1);
//     }

//     switch (dir)
//     {
//         case SEEK_SET:
//             target_offset = (int64_t)ptr;
//             break;

//         case SEEK_CUR:
//             target_offset = (int64_t)custom_fds[fd].data_offset + (int64_t)ptr;
//             break;

//         case SEEK_END:
//             // Use logical data_len (never flash_file_len, which includes tail padding + 32-byte trailer)
//             target_offset = (int64_t)custom_fds[fd].data_len + (int64_t)ptr;
//             break;

//         default:
//             errno = EINVAL;
//             return(-1);
//     }

//     // Seeking before byte 0 is always invalid in POSIX
//     if (target_offset < 0)
//     {
//         errno = EINVAL;
//         return(-1);
//     }

//     requested_offset = (size_t)target_offset;

//     // Read-only files: allow seeking freely (even past EOF; picofs_read() should return 0 when data_offset >= data_len)
//     if (!(custom_fds[fd].flags & FWRITE))
//     {
//         custom_fds[fd].data_offset = requested_offset;
//         return((int)custom_fds[fd].data_offset);
//     }

//     // Writable regular file (entire file lives in RAM cache)
//     if (picofs_cache_contains_entire_file(fd))
//     {
//         // Ensure offset leaves room for tail padding (up to 3 bytes) + FILE_TRAILER_T in cache_len
//         size_t max_payload = (custom_fds[fd].cache_len > (sizeof(FILE_TRAILER_T) + 3u))
//                              ? ((custom_fds[fd].cache_len - sizeof(FILE_TRAILER_T)) & ~3u)
//                              : 0u;

//         if (requested_offset > max_payload)
//         {
//             picofs_printf("picofs: seek error : offset %u exceeds max cache payload %u\n",
//                           (unsigned)requested_offset, (unsigned)max_payload);
//             errno = EFBIG;
//             return(-1);
//         }

//         // If seeking past current EOF on a writable file, zero-fill the sparse gap so flash never gets heap garbage
//         if (custom_fds[fd].cache && (requested_offset > custom_fds[fd].data_len))
//         {
//             memset(custom_fds[fd].cache + custom_fds[fd].data_len, 0x00, requested_offset - custom_fds[fd].data_len);
//             custom_fds[fd].data_len = requested_offset;
//         }

//         custom_fds[fd].data_offset = requested_offset;
//         return((int)custom_fds[fd].data_offset);
//     }

//     // Writable large/streaming file (windowed RAM cache -> flash_reserved_start)
//     size_t max_reserved = (size_t)(custom_fds[fd].flash_reserved_end - custom_fds[fd].flash_reserved_start);
//     if (requested_offset > max_reserved)
//     {
//         picofs_printf("picofs: seek error : attempt to expand large file beyond reservation\n");
//         errno = EFBIG;
//         return(-1);
//     }

//     // Check if new position is sequential within current cache window
//     if ((requested_offset >= custom_fds[fd].cache_offset) &&
//         (requested_offset < (custom_fds[fd].cache_offset + custom_fds[fd].cache_len)) &&
//         (requested_offset == custom_fds[fd].data_offset))
//     {
//         custom_fds[fd].data_offset = requested_offset;
//         return((int)custom_fds[fd].data_offset);
//     }

//     // Moving cache window requires current buffered data to be page-aligned (and target offset page-aligned)
//     cache_index = (int)(custom_fds[fd].data_offset - custom_fds[fd].cache_offset);
//     if ((cache_index % FS_PAGE_SIZE) != 0 || (requested_offset % FS_PAGE_SIZE) != 0)
//     {
//         picofs_printf("picofs: seek error : unaligned cache flush or target offset on large file\n");
//         errno = EINVAL;
//         return(-1);
//     }

//     if (cache_index > 0)
//     {
//         picofs_flash_program(custom_fds[fd].flash_reserved_start + custom_fds[fd].cache_offset,
//                              custom_fds[fd].cache, (size_t)cache_index);
//         memset(custom_fds[fd].cache, FS_ERASED_CELL_VALUE, custom_fds[fd].cache_len);
//     }

//     custom_fds[fd].cache_offset = requested_offset;
//     custom_fds[fd].data_offset = requested_offset;

//     return((int)custom_fds[fd].data_offset);
// }

int picofs_lseek(int fd, int ptr, int dir)
{
    int64_t target_offset = 0;

    if ((fd < 0) || (fd >= FS_MAX_FILE_DESCRIPTORS) || !custom_fds[fd].in_use)
    {
        errno = EBADF;
        return -1;
    }

    switch (dir)
    {
        case SEEK_SET:
            target_offset = (int64_t)ptr;
            break;

        case SEEK_CUR:
            target_offset = (int64_t)custom_fds[fd].data_offset + (int64_t)ptr;
            break;

        case SEEK_END:
            // Use logical data_len (never flash_file_len, which includes tail padding + 32-byte trailer)
            target_offset = (int64_t)custom_fds[fd].data_len + (int64_t)ptr;
            break;

        default:
            errno = EINVAL;
            return -1;
    }

    // Seeking before byte 0 is always invalid in POSIX
    if (target_offset < 0)
    {
        errno = EINVAL;
        return -1;
    }

    size_t requested_offset = (size_t)target_offset;

    // Read-only files: allow seeking freely (picofs_read() returns 0 when data_offset >= data_len)
    if (!(custom_fds[fd].flags & FWRITE))
    {
        custom_fds[fd].data_offset = requested_offset;
        return (int)custom_fds[fd].data_offset;
    }

    // Writable regular file (entire file lives in RAM cache)
    if (picofs_cache_contains_entire_file(fd))
    {
        size_t max_payload = (custom_fds[fd].cache_len > (sizeof(FILE_TRAILER_T) + 3u))
                             ? ((custom_fds[fd].cache_len - sizeof(FILE_TRAILER_T)) & ~3u)
                             : 0u;

        // Allocate or expand RAM cache if file has delayed allocation or seek exceeds current cache
        if ((!custom_fds[fd].cache && (requested_offset > 0)) || (requested_offset > max_payload))
        {
            if ((requested_offset + sizeof(FILE_TRAILER_T) + 3u) > FS_FILE_CACHE_MAX)
            {
                picofs_printf("picofs: seek error : offset %u exceeds max regular cache\n", (unsigned)requested_offset);
                errno = EFBIG;
                return -1;
            }

            if (picofs_cache_realloc(fd, requested_offset, 0x00) != 0)
            {
                errno = ENOMEM;
                return -1;
            }

            max_payload = (custom_fds[fd].cache_len > (sizeof(FILE_TRAILER_T) + 3u))
                          ? ((custom_fds[fd].cache_len - sizeof(FILE_TRAILER_T)) & ~3u)
                          : 0u;
            if (requested_offset > max_payload)
            {
                errno = EFBIG;
                return -1;
            }
        }

        // If seeking past current EOF on a writable file, zero-fill the sparse gap so flash never gets heap garbage
        if (custom_fds[fd].cache && (requested_offset > custom_fds[fd].data_len))
        {
            memset(custom_fds[fd].cache + custom_fds[fd].data_len, 0x00, requested_offset - custom_fds[fd].data_len);
            custom_fds[fd].data_len = requested_offset;
        }

        custom_fds[fd].data_offset = requested_offset;
        return (int)custom_fds[fd].data_offset;
    }

    // Writable large/streaming file (forward-only windowed RAM cache -> flash_reserved_start)
    if (requested_offset < custom_fds[fd].data_offset)
    {
        picofs_printf("picofs: seek error : backward seek not supported on large streaming file\n");
        errno = ESPIPE;
        return -1;
    }

    size_t reserved_span = (size_t)(custom_fds[fd].flash_reserved_end - custom_fds[fd].flash_reserved_start);
    size_t max_reserved_payload = (reserved_span > (sizeof(FILE_TRAILER_T) + 3u))
                                  ? (reserved_span - sizeof(FILE_TRAILER_T) - 3u)
                                  : 0u;

    if (requested_offset > max_reserved_payload)
    {
        picofs_printf("picofs: seek error : attempt to expand large file beyond reservation\n");
        errno = EFBIG;
        return -1;
    }

    // No-op if staying at current sequential offset
    if (requested_offset == custom_fds[fd].data_offset)
    {
        return (int)custom_fds[fd].data_offset;
    }

    // Moving cache window forward requires current buffered data and target offset to be page-aligned
    size_t cache_index = custom_fds[fd].data_offset - custom_fds[fd].cache_offset;
    if (((cache_index % FS_PAGE_SIZE) != 0) || ((requested_offset % FS_PAGE_SIZE) != 0))
    {
        picofs_printf("picofs: seek error : unaligned cache flush or target offset on large file\n");
        errno = EINVAL;
        return -1;
    }

    if (cache_index > 0)
    {
        if (picofs_flash_program((char *)(custom_fds[fd].flash_reserved_start + custom_fds[fd].cache_offset),
                                 (char *)custom_fds[fd].cache,
                                 cache_index) != 0)
        {
            errno = EIO;
            return -1;
        }
        memset(custom_fds[fd].cache, FS_ERASED_CELL_VALUE, custom_fds[fd].cache_len);
    }

    custom_fds[fd].cache_offset = requested_offset;
    custom_fds[fd].data_offset = requested_offset;
    if (requested_offset > custom_fds[fd].data_len)
    {
        custom_fds[fd].data_len = requested_offset;
    }

    return (int)custom_fds[fd].data_offset;
}
