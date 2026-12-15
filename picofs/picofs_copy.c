/**
 * Copyright (c) 2025 NewmanIsTheStar
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include <stdlib.h>
#include <errno.h>
#include <string.h>
#include <fcntl.h>
#include "FreeRTOS.h"
#include "semphr.h"
#include "picofs.h"


//prototypes


// external variables
extern PICOFS_FD_T custom_fds[FS_MAX_FILE_DESCRIPTORS];
extern SemaphoreHandle_t picofs_mutex;

//static variables

 
/*!
 * \brief copy file 
 *
 * \param fd     file descriptor 
 * \return 0 on success
 */
int picofs_copy(const char *dst, const char *src)
{
    int err = -1;
    int fd;
    uint8_t file_id = FS_INVALID_FID;
    uint8_t file_sequence = 0;
    FILE_TRAILER_T *existing_dst = NULL;

    if (!picofs_is_filename_valid(dst) || !picofs_is_filename_valid(src))
    {
        errno = EINVAL;
        return -1;
    }

    if (xSemaphoreTake(picofs_mutex, pdMS_TO_TICKS(1000)) == pdTRUE)
    {
        fd = picofs_find_available_fd(); // note: we are bypassing the wrappers so have to manage file descriptors directly in this function

        if ((fd < 0) || (fd >= FS_MAX_FILE_DESCRIPTORS))
        {
            errno = EMFILE;
            xSemaphoreGive(picofs_mutex);
            return -1;
        }

        custom_fds[fd].in_use = true;

        // ppen source read-only so we don't increment its sequence, trigger rollover deletion, or block on open readers
        if (picofs_open_by_name(fd, src, O_RDONLY))
        {
            picofs_release_fd(fd);
            errno = ENOENT;
            xSemaphoreGive(picofs_mutex);
            return -1;
        }

        // switch descriptor to write mode and allocate cache for the destination copy
        custom_fds[fd].flags = (custom_fds[fd].flags & ~O_ACCMODE) | FWRITE;
        if (picofs_cache_allocate(fd, custom_fds[fd].flags, 0) != 0)
        {
            picofs_deallocate_cache(fd);
            picofs_release_fd(fd);
            errno = ENOMEM;
            xSemaphoreGive(picofs_mutex);
            return -1;
        }

        if (custom_fds[fd].cache_len < custom_fds[fd].flash_file_len)
        {
            // large files cannot be copied via single-buffer cache
            picofs_deallocate_cache(fd);
            picofs_release_fd(fd);
            errno = EFBIG;
            xSemaphoreGive(picofs_mutex);
            return -1;
        }

        if (custom_fds[fd].data_len > 0)
        {
            memcpy(custom_fds[fd].cache, custom_fds[fd].flash_file, custom_fds[fd].data_len);
        }
        custom_fds[fd].data = custom_fds[fd].cache;

        // detach source flash pointers so picofs_sync_file_regular treats this as a fresh write for dst
        custom_fds[fd].flash_file = NULL;
        custom_fds[fd].flash_file_trailer = NULL;
        custom_fds[fd].flash_file_len = 0;

        // check if destination filename already exists
        if (!picofs_find_by_name(dst, &existing_dst) && existing_dst && (existing_dst->file_sequence < (FS_MAX_SEQ - 1)))
        {
            if (picofs_file_in_use(existing_dst, fd))
            {
                picofs_deallocate_cache(fd);
                picofs_release_fd(fd);
                errno = EBUSY;
                xSemaphoreGive(picofs_mutex);
                return -1;
            }

            file_id = existing_dst->file_id;
            file_sequence = existing_dst->file_sequence + 1;
        }
        else
        {
            // create new file
            file_id = picofs_get_new_file_id();
            file_sequence = 0;

            if (file_id == FS_INVALID_FID)
            {
                picofs_deallocate_cache(fd);
                picofs_release_fd(fd);
                errno = ENOSPC;
                xSemaphoreGive(picofs_mutex);
                return -2;
            }
        }

        // assign new file id and name (rollover_fid remains FS_INVALID_FID so src is untouched)
        custom_fds[fd].cache_trailer.file_id = file_id;
        custom_fds[fd].cache_trailer.file_sequence = file_sequence;
        custom_fds[fd].cache_trailer.file_status |= STS_DUPLICATE;
        STRNCPY(custom_fds[fd].cache_trailer.name, dst, sizeof(custom_fds[fd].cache_trailer.name));

        err = picofs_close(fd);
        picofs_release_fd(fd);

        xSemaphoreGive(picofs_mutex);
    }

    return err;
}



int picofs_find_available_fd(void) 
{
    // find a free slot in custom_fds
    int fd = -1;
    for (int i = 0; i < FS_MAX_FILE_DESCRIPTORS; i++) 
    {
        if (!custom_fds[i].in_use) 
        {
            fd = i;
            break;
        }
    }
    
    if (fd == -1) 
    {
        errno = ENFILE; // Too many open files
        return -1;
    }

    return(fd);
}

int picofs_release_fd(int fd) 
{
    if (fd >= FS_MAX_FILE_DESCRIPTORS || !custom_fds[fd].in_use)
    {
        return -1;
    }

    custom_fds[fd].in_use = false;

    return(0);
}