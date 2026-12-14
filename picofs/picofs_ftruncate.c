/**
 * Copyright (c) 2025 NewmanIsTheStar
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <errno.h>
#include <stdbool.h>
#include <fcntl.h>
#include "picofs.h"
#include <string.h>


//prototypes


// external variables
extern PICOFS_FD_T custom_fds[FS_MAX_FILE_DESCRIPTORS];

//static variables



// /*!
//  * \brief resize file that is open for write
//  *
//  * \param fd     file descriptor
//  * \return nothing
//  */
// int picofs_ftruncate(int fd, off_t length)
// {
//     int err = -1;
//     size_t cache_size = 0;
//     char *new_cache = NULL;

//     if ((fd >=0) && (fd < FS_MAX_FILE_DESCRIPTORS) && (custom_fds[fd].flags & (O_WRONLY | O_RDWR)))
//     {
//         // abort if no change requested
//         if (length == custom_fds[fd].data_len)
//         {
//             return(0);
//         }

//          err = picofs_cache_realloc(fd, length, 0x00);   // 0x00 is technically correct, OxFF avoids unnecessary erase cycles when resizing a file

//         if (!err)
//         {        
//             // ensure length remains within the allocated cache 
//             CLIP(length, 0, custom_fds[fd].cache_len);

//             // finalize the data length
//             custom_fds[fd].data_len = length;        
//         }
//     }

//     return(err);
// }
/*!
 * \brief Resize a file that is open for write
 *
 * \param fd      file descriptor index
 * \param length  new logical file size in bytes
 * \return 0 on success, -1 on failure (with errno set)
 */
int picofs_ftruncate(int fd, off_t length)
{
    if ((fd < 0) || (fd >= FS_MAX_FILE_DESCRIPTORS) || !custom_fds[fd].in_use || !(custom_fds[fd].flags & FWRITE))
    {
        errno = EBADF;
        return -1;
    }

    if (length < 0)
    {
        errno = EINVAL;
        return -1;
    }

    size_t new_len = (size_t)length;
    size_t old_len = custom_fds[fd].data_len;

    // No-op if size is unchanged
    if (new_len == old_len)
    {
        return 0;
    }

    // Reject ftruncate on active large streaming files
    if (!picofs_cache_contains_entire_file(fd))
    {
        errno = EINVAL;
        return -1;
    }

    int err = picofs_cache_realloc(fd, new_len, 0x00);
    if (err != 0)
    {
        errno = (err == -6 || err == -2) ? EFBIG : ENOMEM;
        return -1;
    }

    // Ensure new_len fits alongside tail-padding (up to 3B) + 32-byte trailer
    size_t max_payload = (custom_fds[fd].cache_len > (sizeof(FILE_TRAILER_T) + 3u))
                         ? ((custom_fds[fd].cache_len - sizeof(FILE_TRAILER_T)) & ~3u)
                         : 0u;
    if (new_len > max_payload)
    {
        errno = EFBIG;
        return -1;
    }

    if (custom_fds[fd].cache)
    {
        if (new_len > old_len)
        {
            // Zero-fill newly extended region (handles case where cache_len didn't change)
            memset(custom_fds[fd].cache + old_len, 0x00, new_len - old_len);
        }
        else if (new_len < old_len)
        {
            // Zero-fill truncated tail so stale bytes never reappear on subsequent seek/extend
            memset(custom_fds[fd].cache + new_len, 0x00, old_len - new_len);
        }
    }

    custom_fds[fd].data_len = new_len;
    return 0;
}


