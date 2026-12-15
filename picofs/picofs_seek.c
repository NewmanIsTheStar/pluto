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
            // use logical data_len (never flash_file_len, which includes tail padding + 32-byte trailer)
            target_offset = (int64_t)custom_fds[fd].data_len + (int64_t)ptr;
            break;

        default:
            errno = EINVAL;
            return -1;
    }

    // seeking before byte 0 is always invalid in POSIX
    if (target_offset < 0)
    {
        errno = EINVAL;
        return -1;
    }

    size_t requested_offset = (size_t)target_offset;

    // read-only files: allow seeking freely (picofs_read() returns 0 when data_offset >= data_len)
    if (!(custom_fds[fd].flags & FWRITE))
    {
        custom_fds[fd].data_offset = requested_offset;
        return (int)custom_fds[fd].data_offset;
    }

    // writable regular file (entire file lives in RAM cache)
    if (picofs_cache_contains_entire_file(fd))
    {
        size_t max_payload = (custom_fds[fd].cache_len > (sizeof(FILE_TRAILER_T) + 3u))
                             ? ((custom_fds[fd].cache_len - sizeof(FILE_TRAILER_T)) & ~3u)
                             : 0u;

        // allocate or expand RAM cache if file has delayed allocation or seek exceeds current cache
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

        // if seeking past current EOF on a writable file, zero-fill the sparse gap so flash never gets heap garbage
        if (custom_fds[fd].cache && (requested_offset > custom_fds[fd].data_len))
        {
            memset(custom_fds[fd].cache + custom_fds[fd].data_len, 0x00, requested_offset - custom_fds[fd].data_len);
            custom_fds[fd].data_len = requested_offset;
        }

        custom_fds[fd].data_offset = requested_offset;
        return (int)custom_fds[fd].data_offset;
    }

    // writable large/streaming file (forward-only windowed RAM cache -> flash_reserved_start)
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

    // no-op if staying at current sequential offset
    if (requested_offset == custom_fds[fd].data_offset)
    {
        return (int)custom_fds[fd].data_offset;
    }

    // moving cache window forward requires current buffered data and target offset to be page-aligned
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
