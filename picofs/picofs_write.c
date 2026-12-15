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

        // guard against backward seeks before current streaming window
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
            // below FS_FILE_CACHE_MAX, trigger expansion early to reserve room for 32B trailer + 3B tail pad.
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
                // re-check write_limit after expansion (in case cache_len just reached FS_FILE_CACHE_MAX)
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
            // ensure this byte + final trailer + max 3B tail-pad still fits inside flash_reserved_end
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
    // allocate memory aligned to 4KB page boundaries
    void* buffer = NULL;
    if (posix_memalign(&buffer, 4096, total_bytes) != 0) {
        perror("Failed to allocate aligned memory");
        return -1;
    }

    // Fill your buffer with data here...

    // open file with O_DIRECT to bypass OS page cache duplication
    int fd = open(filename, O_WRONLY | O_CREAT | O_TRUNC /*| O_DIRECT*/, 0644);
    if (fd < 0) {
        perror("Failed to open file with O_DIRECT");
        free(buffer);
        return -1;
    }

    // write directly to disk (Zero-copy to page cache)
    ssize_t bytes_written = write(fd, buffer, total_bytes);
    if (bytes_written < 0) {
        perror("Direct write failed");
    }

    close(fd);
    free(buffer);
    return (bytes_written == (ssize_t)total_bytes) ? 0 : -1;
}