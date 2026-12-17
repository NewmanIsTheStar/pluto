/**
 * Copyright (c) 2025 NewmanIsTheStar
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <errno.h>
#include "FreeRTOS.h"
#include "semphr.h"
#include "picofs.h"


//prototypes
int picofs_fd_new(int fd, int flags, const char *name);
int picofs_find_file_in_flash(const char *filename, uint8_t fid, FILE_TRAILER_T **trailer);

// external variables
extern PICOFS_FD_T custom_fds[FS_MAX_FILE_DESCRIPTORS];
extern FILE_STATUS_T picofs_files[FS_NUM_FID]; 
extern SemaphoreHandle_t picofs_mutex;

// global variable


//static variables



int picofs_open_file(int fd, const char *name, int flags, uint8_t fid, bool disable_fid_rollover, size_t known_size)
{
    int err = -1;
    FILE_TRAILER_T *file_trailer = NULL;

    if (!((fd >= 0) && (fd < FS_MAX_FILE_DESCRIPTORS)))
    {
        return -1;
    }

    // transform standard POSIX access modes (0=O_RDONLY, 1=O_WRONLY, 2=O_RDWR)
    // into bitmasks (1=FREAD, 2=FWRITE, 3=FREAD|FWRITE) once at entry
    int raw_acc = flags & O_ACCMODE;
    if (raw_acc > O_RDWR)
    {
        errno = EINVAL;
        return -1;
    }
    int open_mode = (raw_acc + 1) & O_ACCMODE;
    MASKED_WRITE(flags, open_mode, O_ACCMODE);

    // check if file exists
    if (!picofs_find_file(name, fid, &file_trailer))
    {
        // O_CREAT | O_EXCL must fail if the file already exists
        if ((flags & (O_CREAT | O_EXCL)) == (O_CREAT | O_EXCL))
        {
            errno = EEXIST;
            return -1;
        }

        if (flags & FWRITE)
        {
            if (picofs_file_in_use(file_trailer, fd))
            {
                errno = EBUSY;
                return -1;
            }

            // initialize descriptor from existing trailer BEFORE allocating cache
            picofs_fd_initialize(fd, flags, file_trailer);
            err = picofs_cache_allocate(fd, flags, known_size);

            if (!err)
            {
                if (flags & O_TRUNC)
                {
                    // truncate file (allows overwriting large files in-place via streaming)
                    custom_fds[fd].data_offset = 0;
                    custom_fds[fd].data_len = 0;
                    custom_fds[fd].cache_trailer.file_size = sizeof(FILE_TRAILER_T);
                }
                else if (custom_fds[fd].cache_len >= custom_fds[fd].flash_file_len)
                {
                    // populate cache with entire logical file payload
                    if (custom_fds[fd].data_len > 0)
                    {
                        memcpy(custom_fds[fd].cache, custom_fds[fd].flash_file, custom_fds[fd].data_len);
                    }
                }
                else
                {
                    // large files cannot be opened for write without O_TRUNC due to RAM constraints
                    picofs_deallocate_cache(fd);
                    custom_fds[fd].flash_reserved_start = NULL;
                    custom_fds[fd].flash_reserved_end = NULL;
                    errno = EFBIG;
                    return -3;
                }

                if (!custom_fds[fd].cache)
                {
                    picofs_printf("picofs: internal error during open for write: no cache!\n");
                    custom_fds[fd].data = custom_fds[fd].flash_file;
                    custom_fds[fd].flash_reserved_start = NULL;
                    custom_fds[fd].flash_reserved_end = NULL;
                    return -11;
                }

                custom_fds[fd].data = custom_fds[fd].cache;

                // increment sequence number for the upcoming flash write
                if (custom_fds[fd].cache_trailer.file_sequence < FS_MAX_SEQ)
                {
                    custom_fds[fd].cache_trailer.file_sequence++;
                }

                if (!disable_fid_rollover && (custom_fds[fd].cache_trailer.file_sequence == FS_MAX_SEQ))
                {
                    // out of sequence numbers: assign new FID and schedule deletion of old FID on sync
                    custom_fds[fd].rollover_fid = custom_fds[fd].cache_trailer.file_id;
                    custom_fds[fd].cache_trailer.file_id = picofs_get_new_file_id();
                    custom_fds[fd].cache_trailer.file_sequence = 0;

                    if (custom_fds[fd].cache_trailer.file_id == FS_INVALID_FID)
                    {
                        picofs_printf("picoFS: out of file identifiers during rollover\n");
                        picofs_deallocate_cache(fd);
                        custom_fds[fd].flash_reserved_start = NULL;
                        custom_fds[fd].flash_reserved_end = NULL;
                        custom_fds[fd].rollover_fid = FS_INVALID_FID;
                        return -6;
                    }
                }

                if (flags & O_APPEND)
                {
                    custom_fds[fd].data_offset = custom_fds[fd].data_len;
                }
            }
        }
        else if (flags & FREAD)
        {
            // open for read-only access
            picofs_fd_initialize(fd, flags, file_trailer);
            err = 0;
        }
    }
    else
    {
        // file does not exist: note flags now uses FWRITE (not O_WRONLY/O_RDWR)
        if ((flags & FWRITE) && (flags & O_CREAT))
        {
            // create new file; delay cache allocation for small files until write/ftruncate
            err = picofs_fd_new(fd, flags, (char *)name);

            if (!err && (known_size >= (16u * 1024u)))
            {
                err = picofs_cache_allocate(fd, flags, known_size);
                if (err)
                {
                    picofs_deallocate_cache(fd);
                    custom_fds[fd].flash_reserved_start = NULL;
                    custom_fds[fd].flash_reserved_end = NULL;
                }
            }
        }
        else
        {
            errno = ENOENT;
        }
    }

    return err;
}

/*!
 * \brief Initialize file descriptor for access to a new file about to be created
 *
 * \param fd     file descriptor index
 * \param flags  open flags
 * \param name   null-terminated file path/name
 * \return 0 on success, negative error code on failure
 */
int picofs_fd_new(int fd, int flags, const char *name)
{
    int err = -1;

    if ((fd >= 0) && (fd < FS_MAX_FILE_DESCRIPTORS) && name)
    {
        // Set defaults
        custom_fds[fd].flags = flags;
        custom_fds[fd].flash_file = NULL;
        custom_fds[fd].flash_file_len = 0;
        custom_fds[fd].file_status = 0;
        custom_fds[fd].cache = NULL;
        custom_fds[fd].cache_len = 0;
        custom_fds[fd].cache_offset = 0;
        custom_fds[fd].flash_file_trailer = NULL;
        custom_fds[fd].data = NULL;
        custom_fds[fd].data_len = 0;
        custom_fds[fd].data_offset = 0;
        custom_fds[fd].rollover_fid = FS_INVALID_FID;
        custom_fds[fd].mmap_ref_count = 0;
        custom_fds[fd].mmap_delayed_close = false;
        custom_fds[fd].flash_reserved_start = NULL;
        custom_fds[fd].flash_reserved_end = NULL;

        err = picofs_create_file_trailer(fd, (char *)name);
    }

    return err;
}


/*!
 * \brief Initialize file descriptor for access to an existing or newly created file
 *
 * \param fd      file descriptor index
 * \param flags   open flags
 * \param trailer pointer to existing file trailer in flash, or NULL for a new file
 * \return 0 on success, -1 if fd is out of range
 */
int picofs_fd_initialize(int fd, int flags, FILE_TRAILER_T *trailer)
{
    if (!((fd >= 0) && (fd < FS_MAX_FILE_DESCRIPTORS)))
    {
        return -1;
    }

    // retain flags passed to open
    custom_fds[fd].flags = flags;

    if (trailer)
    {
        // copy the trailer from flash into dedicated cache
        memcpy(&(custom_fds[fd].cache_trailer), trailer, sizeof(FILE_TRAILER_T));

        // set the file pointer to the original file in flash
        custom_fds[fd].flash_file = (uint8_t *)trailer + sizeof(FILE_TRAILER_T) - trailer->file_size;

        // Initialize the file descriptor from the trailer
        custom_fds[fd].flash_file_len = trailer->file_size;
        custom_fds[fd].file_status = trailer->file_status & ~STS_TAIL_PAD_MASK;
        custom_fds[fd].flash_file_trailer = trailer;

        // set the data pointer
        if (custom_fds[fd].cache)
        {
            custom_fds[fd].data = custom_fds[fd].cache;
        }
        else
        {
            custom_fds[fd].data = custom_fds[fd].flash_file;
        }

        // set the logical data length (excluding 32-byte trailer and 0..3 tail padding bytes)
        size_t overhead = sizeof(FILE_TRAILER_T) + PICOFS_GET_TAIL_PAD(trailer->file_status);
        if (custom_fds[fd].flash_file_len >= overhead)
        {
            custom_fds[fd].data_len = PICOFS_LOGICAL_DATA_LEN(trailer);
        }
        else
        {
            picofs_printf("picoFS: file data length less than zero -- data loss may have occurred len = %d vs expected = %d\n",
                          (int)custom_fds[fd].flash_file_len, (int)overhead);
            custom_fds[fd].data_len = 0;
        }
    }
    else
    {
        custom_fds[fd].flash_file = NULL;
        custom_fds[fd].flash_file_len = 0;
        custom_fds[fd].file_status = 0;
        custom_fds[fd].flash_file_trailer = NULL;
        custom_fds[fd].data = custom_fds[fd].cache;
        custom_fds[fd].data_len = 0;
    }

    custom_fds[fd].data_offset = 0;
    custom_fds[fd].cache_offset = 0;
    custom_fds[fd].rollover_fid = FS_INVALID_FID;
    custom_fds[fd].mmap_ref_count = 0;
    custom_fds[fd].mmap_delayed_close = false;

    return 0;
}


/*!
 * \brief check if a file is already open  
 *
 * \param file_trailer pointer to file trailer
 * \param held_fd  fd that caller is trying to use to open the file exclusively 
 * \return nothing
 */
bool picofs_file_in_use(FILE_TRAILER_T *file_trailer, int held_fd)
{
    int fd;
    bool in_use = false;

    for(fd=0; fd < FS_MAX_FILE_DESCRIPTORS; fd++)
    {
        if (fd != held_fd)  // don't contend with ourself!
        {
            if (file_trailer && (((FILE_TRAILER_T *)file_trailer)->file_id == custom_fds[fd].flash_file_trailer->file_id) && custom_fds[fd].in_use)        
            {
                in_use= true;
                break;
            }
        }
    }

    return(in_use);
}


/*!
 * \brief Get pointer to file trailer matching either the passed filename or fid.
 *        As fid is unique, it preempts name if given.
 * 
 * \param[in]   filename     Name to find (or "FID:<id>" / "FID:<id>:<seq>"), may be NULL if fid is valid
 * \param[in]   fid          FID to find or FS_INVALID_FID; if valid, fid is used instead of name
 * \param[out]  trailer      Pointer to matching file trailer in flash
 * \return 0 on success, -1 if not found or invalid arguments
 */
int picofs_find_file(const char *filename, uint8_t fid, FILE_TRAILER_T **trailer)
{
    int err = -1;
    int i = -1;
    int j = -1;
    bool search_flash = false;

    if (!trailer)
    {
        return -1;
    }

    *trailer = NULL;

    // special case: FID given as filename (e.g., "FID:49" or "FID:49:12")
    if ((fid == FS_INVALID_FID) && filename && (strncasecmp(filename, "FID:", 4) == 0))
    {
        int parsed = sscanf(filename + 4, "%d:%d", &i, &j);

        if ((parsed >= 1) && (i >= 0) && (i < FS_NUM_FID) && ((uint8_t)i != FS_INVALID_FID))
        {
            fid = (uint8_t)i;
        }
        else
        {
            return -1;
        }

        if ((parsed == 2) && (j >= 0) && (j <= FS_MAX_SEQ))
        {
            search_flash = true;
        }
    }

    if (!search_flash)
    {
        // if fid is known, index picofs_files directly; otherwise search by filename
        if ((fid != FS_INVALID_FID) && (fid < FS_NUM_FID))
        {
            if (picofs_files[fid].valid &&
                picofs_files[fid].trailer &&
                (fid == picofs_files[fid].trailer->file_id) &&
                !(picofs_files[fid].trailer->file_status & STS_DELETED))
            {
                *trailer = picofs_files[fid].trailer;
                err = 0;
            }
        }
        else if ((fid == FS_INVALID_FID) && filename)
        {
            size_t max_name_len = sizeof(picofs_files[0].trailer->name);

            for (i = 0; i < FS_NUM_FID; i++)
            {
                if (picofs_files[i].valid &&
                    picofs_files[i].trailer &&
                    !(picofs_files[i].trailer->file_status & STS_DELETED) &&
                    (strncmp(filename, picofs_files[i].trailer->name, max_name_len) == 0))
                {
                    *trailer = picofs_files[i].trailer;
                    err = 0;
                    break;
                }
            }
        }
    }
    else
    {
        // special case: user specified sequence number to access an older version remaining in flash
        err = picofs_find_old_file_in_flash(filename, fid, (uint8_t)j, trailer);
    }

    return err;
}


/*!
 * \brief Get pointer to file header matching either the passed filename or fid.  As fid is unique it preempts name if given.  NB This function may be very slow!
 * 
 * \param[in]   filename     name to find
 * \param[in]   fid          fid to find or FS_INVALID_FID, if valid the fid is used instead of the name
 * \param[out]  trailer      pointer to file trailer
 * \return 0 on success
 */
int picofs_find_file_in_flash(const char *filename, uint8_t fid, FILE_TRAILER_T **trailer)
{
    int err = -1;
    int i;
    FILE_TRAILER_T *t = NULL;
    uint8_t best_sequence = 0;
    uint8_t best_status = 0;

    // search flash
    while(!picofs_iter_next_file(&t, false))
    {
        if (t)
        {
            if ((strncmp(t->magic_number, "pfs", 4) == 0) &&
                (t->picofs_version == FS_VERION) &&
                (((fid == FS_INVALID_FID) && (strcmp(t->name, filename) == 0)) || ((fid != FS_INVALID_FID) && (t->file_id == fid))) &&
                !picofs_is_file_deleted_from_flash(t->file_id))
            {
                // match
                if (t->file_sequence >= best_sequence) 
                {
                    best_sequence = t->file_sequence;
                    best_status = t->file_status;
                    *trailer = t;
                    err = 0;               
                }
            }
        }
        else
        {
            picofs_printf("picofs: error: next iter unexpectedly returned a NULL pointer without an error return value\n");
            break;
        }
    }

    if (best_status & STS_DELETED) // file was deleted
    {
        err = -1;
    }    
    

    return(err);
}    

/*!
 * \brief check if file has been deleted
 * 
 * \param[in]   file_id      file to check
 * \return true if deleted
 */
bool picofs_is_file_deleted_from_flash(uint8_t file_id)
{
    int err = -1;
    FILE_TRAILER_T *t = NULL;
    bool deleted = false;

    while(!picofs_iter_next_file(&t, false))
    {
        if (t)
        {
            if ((t->file_id == file_id) && (t->file_status & STS_DELETED))
            {
                deleted = true;
                break;
            }
        }
        else
        {
            picofs_printf("picofs: error: next iter unexpectedly returned a NULL pointer without an error return value\n");
            break;
        }
    }

    return(deleted);
}

/*!
 * \brief check if file has been deleted
 * 
 * \param[in]   file_id      file to check
 * \return true if deleted
 */
bool picofs_is_file_deleted_from_cache(uint8_t file_id)
{
    bool deleted = false;

    if (picofs_files[file_id].trailer->file_status & STS_DELETED)
    {
        deleted = true;
    }

    return(deleted);
}



// int picofs_initialize(void)
// {
//     int err = 0;
//     static bool init_fds = true;

//     // check file system location is sane
//     assert(FS_START%FS_EXE_BLOCK_SIZE == 0);
//     assert(FS_SIZE%FS_SECTOR_SIZE == 0);

//     // track file system changes for shell tab-completion of file names
//     tab_completion_sequence = 1;

//     // zero out all file descriptors once before using file system
//     if (init_fds)
//     {
//         memset((void *)custom_fds, 0, sizeof(custom_fds));

//         for (int i = 0; i < FS_MAX_FILE_DESCRIPTORS; i++)
//         {
//             custom_fds[i].rollover_fid = FS_INVALID_FID;
//         }

//         init_fds = false;
//     }

//     if (!picofs_mutex)
//     {
//         picofs_mutex = xSemaphoreCreateMutex();
//         if (!picofs_mutex)
//         {
//             picofs_printf("picofs: init: failed to create file system mutex **FUBAR**\n");
//             err = -99;
//         }
//     }

//     if (!err && !crc_mutex)
//     {
//         crc_mutex = xSemaphoreCreateMutex();
//         if (!crc_mutex)
//         {
//             picofs_printf("picofs: init: failed to create crc mutex **FUBAR**\n");
//             err = -101;
//         }
//     }

//     if (!err)
//     {
//         if (xSemaphoreTake(picofs_mutex, PICOFS_MUTEX_TIMEOUT) == pdTRUE)
//         {
//             // Scan flash and cache pointers to all valid latest files
//             picofs_refresh_files();
//             xSemaphoreGive(picofs_mutex);
//         }
//         else
//         {
//             err = -102;
//         }
//     }

//     return err;
// }



/*!
 * \brief Returns true if file exists
 * 
 * \param[in]   filename     name to find
 * \return 0 on success
 */
int picofs_access(const char *filename)
{
    int exists = 0;
    int i;

    for(i=0; i < FS_NUM_FID; i++)
    {
        if ((strcmp(filename, picofs_files[i].trailer->name) == 0) && !(picofs_files[i].trailer->file_status & STS_DELETED))
        {
            exists = 1;
            break;
        }
    }
    

    return(exists);
}


int picofs_open_download_file(const char *name, size_t known_size)
{
    int err = -1;
    int fd = -1;

    if (!name || (name[0] == '\0'))
    {
        errno = EINVAL;
        return -1;
    }

    if (!picofs_mutex || (xSemaphoreTake(picofs_mutex, PICOFS_MUTEX_TIMEOUT) != pdTRUE))
    {
        errno = EAGAIN;
        return -1;
    }

    fd = picofs_find_available_fd(); // bypassing wrappers: manage fd lifecycle directly
    if (fd == -1)
    {
        xSemaphoreGive(picofs_mutex);
        errno = ENFILE;
        return -1;
    }

    // mark descriptor in-use BEFORE picofs_open_file() so cache/realloc guards see an active fd
    custom_fds[fd].in_use = true;

    // add an extra page so there is always space for the 32-byte trailer
    known_size += FS_PAGE_SIZE;

    // note: disable_fid_rollover = false allows normal FID rollover if overwriting an existing file at MAX_SEQ
    err = picofs_open_file(fd, name, O_WRONLY | O_CREAT | O_TRUNC, FS_INVALID_FID, false, known_size);
    if (err != 0)
    {
        // attempt to reclaim obsolete sectors and retry
        picofs_purge_file_system(true);
        err = picofs_open_file(fd, name, O_WRONLY | O_CREAT | O_TRUNC, FS_INVALID_FID, false, known_size);
    }

    if (err != 0)
    {
        picofs_release_fd(fd);
        fd = -1;
    }

    xSemaphoreGive(picofs_mutex);

    return fd;
}
