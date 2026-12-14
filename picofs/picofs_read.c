/**
 * Copyright (c) 2025 NewmanIsTheStar
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <errno.h>
#include <string.h>
#include <stdbool.h>
#include <fcntl.h>
#include "picofs.h"


//prototypes



// external variables
extern PICOFS_FD_T custom_fds[FS_MAX_FILE_DESCRIPTORS];
#if FAKE_FLASH == 1
extern FILE_TEST_T test_filesystem[FS_TEST_ROWS];
#endif

//static variables



// int picofs_read(int fd, char *ptr, int len)
// {
//     if ((fd < 0) || (fd >= FS_MAX_FILE_DESCRIPTORS) || !custom_fds[fd].in_use)
//     {
//         errno = EBADF;
//         return(-1);
//     }

//     if (!ptr || (len < 0))
//     {
//         errno = EINVAL;
//         return(-1);
//     }

//     if ((len == 0) || (custom_fds[fd].data_offset >= custom_fds[fd].data_len))
//     {
//         return(0);
//     }

//     if (!custom_fds[fd].data)
//     {
//         errno = EIO;
//         return(-1);
//     }

//     size_t remaining = custom_fds[fd].data_len - custom_fds[fd].data_offset;
//     size_t to_read = ((size_t)len < remaining) ? (size_t)len : remaining;

//     memcpy(ptr, custom_fds[fd].data + custom_fds[fd].data_offset, to_read);
//     custom_fds[fd].data_offset += to_read;

//     return((int)to_read);
// }

int picofs_read(int fd, char *ptr, int len)
{
    if ((fd < 0) || (fd >= FS_MAX_FILE_DESCRIPTORS) || !custom_fds[fd].in_use || !(custom_fds[fd].flags & FREAD))
    {
        errno = EBADF;
        return -1;
    }

    if (!ptr || (len < 0))
    {
        errno = EINVAL;
        return -1;
    }

    if ((len == 0) || (custom_fds[fd].data_offset >= custom_fds[fd].data_len))
    {
        return 0;
    }

    if (!custom_fds[fd].data || !picofs_cache_contains_entire_file(fd))
    {
        errno = EIO;
        return -1;
    }

    size_t remaining = custom_fds[fd].data_len - custom_fds[fd].data_offset;
    size_t to_read = ((size_t)len < remaining) ? (size_t)len : remaining;

    memcpy(ptr, custom_fds[fd].data + custom_fds[fd].data_offset, to_read);
    custom_fds[fd].data_offset += to_read;

    return (int)to_read;
}

