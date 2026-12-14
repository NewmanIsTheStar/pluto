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
// extern uint32_t unix_time;
// extern APP_CONFIG_T config;
// extern SYS_WEB_VARIABLES_T sys_web;
extern PICOFS_FD_T custom_fds[FS_MAX_FILE_DESCRIPTORS];
#if FS_FAKE_FLASH == 1
extern FILE_TEST_T test_filesystem[FS_TEST_ROWS];
#endif
extern FILE_STATUS_T picofs_files[FS_NUM_FID]; 

// global variable
int tab_completion_sequence = 1;  // used to track changes to filesystem for shell tab-completion
SemaphoreHandle_t picofs_mutex = NULL;
SemaphoreHandle_t crc_mutex = NULL;

//static variables


// /*!
//  * \brief open a file
//  * 
//  * The access mode must include exactly one of the following core options:
//  * O_RDONLY: Open for reading only.
//  * O_WRONLY: Open for writing only.
//  * O_RDWR: Open for both reading and writing.
//  * 
//  * You can bitwise OR (|) these with additional file creation or status flags:
//  * O_CREAT: Create the file if it does not exist.
//  * O_TRUNC: Truncate the file length to 0 if it already exists and is opened for writing.
//  * O_APPEND: Move the file offset pointer to the end of the file before every write.
//  * O_EXCL: Ensure that this call creates the file; if the file already exists, the call fails (used alongside O_CREAT).
//  * 
//  * IMPORTANT: Direct callers must #include <fcntl.h> before any lwip headers! lwip has conflicting bit defintions
//  * 
//  * \param fd                    file descriptor
//  * \param name                  A pointer to a null-terminated string specifying the path to the file you want to open.
//  * \param flags                 bitwise flags O_RDONLY, O_WRONLY, O_RDWR, O_CREAT, O_TRUNC, O_APPEND, O_EXCL 
//  * \param fid                   file identifier to use instead of text name 
//  * \param disable_fid_rollover  allow file with maximum sequence number to be opened (this is only used for deletion of the file) 
//  * \param known_size            pre-allocate flash for large files that cannot be fully cached in RAM (e.g. executables)
//  * \return 0 on success
//  */
// int picofs_open_file(int fd, const char *name, int flags, uint8_t fid, bool disable_fid_rollover, size_t known_size)
// {
//     int err = -1;
//     FILE_TRAILER_T *file_trailer = NULL;
//     char *file_data = NULL;
//     int open_mode = 0;
//     uint8_t rollover_fid = FS_INVALID_FID;

//     // hex_dump((char *)test_filesystem, 512);

//     // Transform standard POSIX access modes (0=O_RDONLY, 1=O_WRONLY, 2=O_RDWR)
//     // into bitmasks (1=FREAD, 2=FWRITE, 3=FREAD|FWRITE) once at entry to picofs_open()
//     open_mode = (flags + 1) & (O_ACCMODE);
//     MASKED_WRITE(flags, open_mode, O_ACCMODE);

//     // check if file exists
//     if (!picofs_find_file(name, fid, &file_trailer))
//     {
//         //picofs_printf("After find: %s FID = %d SEQ = %d\n", file_trailer->name,  file_trailer->file_id,  file_trailer->file_sequence);      
//         // for historical reasons the values 0, 1 and 2 are used for read, write and read/wwrite modes
//         // we transform them into more sensible bit flags in the two least significant bits for easier processing
//         // open_mode = (flags + 1) & (O_ACCMODE);
//         // MASKED_WRITE(flags, open_mode, O_ACCMODE);        
        
//         if ((flags & FWRITE) && !picofs_file_in_use(file_trailer, fd))
//         {
//             // open for write access
//             picofs_fd_initialize(fd, flags, (FILE_TRAILER_T *)file_trailer);
//             //picofs_printf("After init1: %s FID = %d SEQ = %d\n", file_trailer->name,  file_trailer->file_id,  file_trailer->file_sequence);
//             //picofs_printf("After init2: %s FID = %d SEQ = %d\n", custom_fds[fd].cache_trailer.name,  custom_fds[fd].cache_trailer.file_id,  custom_fds[fd].cache_trailer.file_sequence);
//             err = picofs_cache_allocate(fd, flags, known_size);
            
//             if (!err)
//             {
//                 if (flags & O_TRUNC)
//                 {
//                     // truncate file
//                     custom_fds[fd].data_offset = 0;
//                     //custom_fds[fd].file_len = sizeof(FILE_TRAILER_T);
//                     custom_fds[fd].data_len = 0;                    
                
//                     // truncate the cache trailer as it will be used to reinitialize the file descriptor
//                     custom_fds[fd].cache_trailer.file_size = sizeof(FILE_TRAILER_T); 
//                 }
//                 else if (custom_fds[fd].cache_len >= custom_fds[fd].flash_file_len)
//                 {
//                     // populate cache with entire file
//                     //memcpy(custom_fds[fd].cache, custom_fds[fd].flash_file, custom_fds[fd].flash_file_len);

//                     // populate cache with entire logical file payload
//                     size_t copy_len = (custom_fds[fd].data_len <= custom_fds[fd].cache_len)
//                                     ? custom_fds[fd].data_len
//                                     : custom_fds[fd].cache_len;
//                     if (copy_len > 0)
//                     {
//                         memcpy(custom_fds[fd].cache, custom_fds[fd].flash_file, copy_len);
//                     }
//                 }

//                 //if (custom_fds[fd].cache_len >= custom_fds[fd].file_len)
//                 if (custom_fds[fd].cache_len >= custom_fds[fd].data_len)                
//                 {
//                     // increment sequence
//                     //((FILE_TRAILER_T *)(custom_fds[fd].cache + custom_fds[fd].file_len - sizeof(FILE_TRAILER_T)))->file_sequence++;
//                     if (custom_fds[fd].cache_trailer.file_sequence < FS_MAX_SEQ)
//                     {
//                         custom_fds[fd].cache_trailer.file_sequence++;
//                     }

//                    //picofs_printf("After increment: %s FID = %d SEQ = %d\n", custom_fds[fd].cache_trailer.name,  custom_fds[fd].cache_trailer.file_id,  custom_fds[fd].cache_trailer.file_sequence);

//                     // reinitialize the file descriptor using the cache
//                     //picofs_fd_initialize(fd, flags, (FILE_TRAILER_T *)(custom_fds[fd].cache + custom_fds[fd].file_len - sizeof(FILE_TRAILER_T)));
//                     // picofs_fd_initialize(fd, flags, &(custom_fds[fd].cache_trailer));
                    
//                     // set the data pointer
//                     if (custom_fds[fd].cache)
//                     {
//                         custom_fds[fd].data = custom_fds[fd].cache;
//                     }
//                     else
//                     {
//                         picofs_printf("picofs: internal error during open for write: no cache!\n");
//                         custom_fds[fd].data = custom_fds[fd].flash_file;
//                         err = -11;
//                     }

//                     //picofs_printf("After reinit: %s FID = %d SEQ = %d\n", custom_fds[fd].cache_trailer.name,  custom_fds[fd].cache_trailer.file_id,  custom_fds[fd].cache_trailer.file_sequence);
//                     // since we are writing to the file set the file descriptor to use the cached trailer
//                     // custom_fds[fd].flash_file_trailer = &(custom_fds[fd].cache_trailer);

//                     if (!disable_fid_rollover && (custom_fds[fd].cache_trailer.file_sequence == FS_MAX_SEQ))
//                     {
//                         // out of sequence numbers so change to new FID and schedule deletion of the old file
//                         custom_fds[fd].rollover_fid = custom_fds[fd].cache_trailer.file_id;
//                         custom_fds[fd].cache_trailer.file_id = picofs_get_new_file_id();
//                         custom_fds[fd].cache_trailer.file_sequence = 0;

//                         if (custom_fds[fd].cache_trailer.file_id == FS_INVALID_FID)
//                         {
//                             // rollover to new fid failed
//                             picofs_printf("picoFS: out of file identifiers during rollover\n");
//                             picofs_deallocate_cache(fd);
//                             custom_fds[fd].rollover_fid = FS_INVALID_FID;  // cancel pending deletion
//                             err = -6;
//                         }
//                     }
//                 }
//                 else
//                 {
//                     picofs_deallocate_cache(fd);
//                     err = -3;
//                 }
//             }
        
//             if (!err && (flags & O_APPEND))
//             {
//                 picofs_printf("APPEND flag\n");
//                 custom_fds[fd].data_offset = custom_fds[fd].data_len;  
//             }                           
//         }  
//         else if ((flags & FREAD) && !(flags & FWRITE))
//         {
//             // open for read access
//             err = 0;

//             picofs_fd_initialize(fd, flags, (FILE_TRAILER_T *)file_trailer);
//         } 
//     }                  
//     else
//     {
//         // file does not exist
//         if (((flags & O_WRONLY) || (flags & O_RDWR)) && (flags & O_CREAT))
//         {
//             // create new file and do not allocate cache -- cache will be allocated on write
//             err = picofs_fd_new(fd, flags, (char *)name);

//             if (!err)
//             {
//                 if (known_size >= 16*1024)   // TODO probably don't need this condition, it allows normal size files to delay allocating cache until a write is done, thus ftruncate() can specifiy size prior to write()
//                 {
//                     err = picofs_cache_allocate(fd, flags, known_size);
//                 }
//             }
//         }
//     }

//     return(err);
// }
int picofs_open_file(int fd, const char *name, int flags, uint8_t fid, bool disable_fid_rollover, size_t known_size)
{
    int err = -1;
    FILE_TRAILER_T *file_trailer = NULL;

    if (!((fd >= 0) && (fd < FS_MAX_FILE_DESCRIPTORS)))
    {
        return -1;
    }

    // Transform standard POSIX access modes (0=O_RDONLY, 1=O_WRONLY, 2=O_RDWR)
    // into bitmasks (1=FREAD, 2=FWRITE, 3=FREAD|FWRITE) once at entry
    int raw_acc = flags & O_ACCMODE;
    if (raw_acc > O_RDWR)
    {
        errno = EINVAL;
        return -1;
    }
    int open_mode = (raw_acc + 1) & O_ACCMODE;
    MASKED_WRITE(flags, open_mode, O_ACCMODE);

    // Check if file exists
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

            // Initialize descriptor from existing trailer BEFORE allocating cache
            picofs_fd_initialize(fd, flags, file_trailer);
            err = picofs_cache_allocate(fd, flags, known_size);

            if (!err)
            {
                if (flags & O_TRUNC)
                {
                    // Truncate file (allows overwriting large files in-place via streaming)
                    custom_fds[fd].data_offset = 0;
                    custom_fds[fd].data_len = 0;
                    custom_fds[fd].cache_trailer.file_size = sizeof(FILE_TRAILER_T);
                }
                else if (custom_fds[fd].cache_len >= custom_fds[fd].flash_file_len)
                {
                    // Populate cache with entire logical file payload
                    if (custom_fds[fd].data_len > 0)
                    {
                        memcpy(custom_fds[fd].cache, custom_fds[fd].flash_file, custom_fds[fd].data_len);
                    }
                }
                else
                {
                    // Large files cannot be opened for write without O_TRUNC due to RAM constraints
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

                // Increment sequence number for the upcoming flash write
                if (custom_fds[fd].cache_trailer.file_sequence < FS_MAX_SEQ)
                {
                    custom_fds[fd].cache_trailer.file_sequence++;
                }

                if (!disable_fid_rollover && (custom_fds[fd].cache_trailer.file_sequence == FS_MAX_SEQ))
                {
                    // Out of sequence numbers: assign new FID and schedule deletion of old FID on sync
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
            // Open for read-only access
            picofs_fd_initialize(fd, flags, file_trailer);
            err = 0;
        }
    }
    else
    {
        // File does not exist: note flags now uses FWRITE (not O_WRONLY/O_RDWR)
        if ((flags & FWRITE) && (flags & O_CREAT))
        {
            // Create new file; delay cache allocation for small files until write/ftruncate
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


// /*!
//  * \brief initialize file descriptor for access to a ***new file about to be created***
//  *
//  * \param fd     file descriptor
//  * \param header file header
//  * \return nothing
//  */
// int picofs_fd_new(int fd, int flags, char *name)
// {
//     int err = -1;

//     if ((fd >=0) && (fd < FS_MAX_FILE_DESCRIPTORS))
//     {
//         // set defaults 
//         custom_fds[fd].flags = flags;
//         custom_fds[fd].flash_file = NULL;
//         custom_fds[fd].flash_file_len = 0;
//         custom_fds[fd].file_status = 0;
//         custom_fds[fd].cache = NULL;                 
//         custom_fds[fd].cache_len = 0;   
//         custom_fds[fd].cache_offset = 0;                        
//         custom_fds[fd].flash_file_trailer = NULL;
//         custom_fds[fd].data = NULL;
//         custom_fds[fd].data_len = 0;
//         custom_fds[fd].data_offset = 0;
//         custom_fds[fd].mmap_ref_count = 0;
//         custom_fds[fd].mmap_delayed_close = false;
//         custom_fds[fd].flash_reserved_start = NULL;
//         custom_fds[fd].flash_reserved_end = NULL;        
        
//         err = picofs_create_file_trailer(fd, name);
//     }

//     return(err);
// }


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


// /*!
//  * \brief initialize file descriptor for access to an ***existing file***
//  *
//  * \param fd     file descriptor
//  * \param header file header
//  * \return nothing
//  */
// int picofs_fd_initialize(int fd, int flags, FILE_TRAILER_T *trailer)
// {
//     if ((fd >=0) && (fd < FS_MAX_FILE_DESCRIPTORS))
//     {
//         // retain flags passed to open
//         custom_fds[fd].flags = flags;

//         if (trailer)
//         {
//             // copy the trailer from flash into dedicated cache
//             memcpy(&(custom_fds[fd].cache_trailer), (char *)trailer, sizeof(FILE_TRAILER_T));

//             // set the file pointer to the original file in flash
//             custom_fds[fd].flash_file = (char *)trailer + sizeof(FILE_TRAILER_T) - trailer->file_size;
            

//             // initialize the file descriptor from the trailer
//             custom_fds[fd].flash_file_len = trailer->file_size;            // no reinit
//             custom_fds[fd].file_status = trailer->file_status;             // no reinit
//             custom_fds[fd].flash_file_trailer = trailer;                   // no reinit

//             // set the data pointer
//             if (custom_fds[fd].cache)
//             {
//                 custom_fds[fd].data = custom_fds[fd].cache;                // yes reinit
//             }
//             else
//             {
//                 custom_fds[fd].data = custom_fds[fd].flash_file;
//             }

//             // set the logical data length (excluding 32-byte trailer and 0..3 tail padding bytes)
//             size_t overhead = sizeof(FILE_TRAILER_T) + PICOFS_GET_TAIL_PAD(trailer->file_status);
//             if (custom_fds[fd].flash_file_len >= overhead)
//             {
//                 custom_fds[fd].data_len = PICOFS_LOGICAL_DATA_LEN(trailer); // yes reinit
//             }
//             else
//             {
//                 picofs_printf("picoFS: file data length less than zero -- data loss may have occurred len = %d vs expected = %d\n",
//                             (int)custom_fds[fd].flash_file_len, (int)overhead);
//                 custom_fds[fd].data_len = 0;
//             }

//             custom_fds[fd].data_offset = 0;              // no reinit
//             custom_fds[fd].mmap_ref_count = 0;           // no reinit
//             custom_fds[fd].mmap_delayed_close = false;   // no reinit
//             // custom_fds[fd].reserved_flash_start = NULL;
//             // custom_fds[fd].reserved_flash_end = NULL;
//         }
//         else
//         {
//             custom_fds[fd].flash_file = NULL;
//             custom_fds[fd].flash_file_len = 0;
//             custom_fds[fd].file_status = 0;
//             custom_fds[fd].flash_file_trailer = NULL;
//             custom_fds[fd].data = NULL;
//             custom_fds[fd].data_len = 0;
//             custom_fds[fd].data_offset = 0;
//             custom_fds[fd].mmap_ref_count = 0;
//             custom_fds[fd].mmap_delayed_close = false;
//             // custom_fds[fd].reserved_flash_start = NULL;
//             // custom_fds[fd].reserved_flash_end = NULL;

//             // NB we rely on the cache not being touched here during double initialization sequences
//         }
//     }

//     return(0);
// }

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

    // Retain flags passed to open
    custom_fds[fd].flags = flags;

    if (trailer)
    {
        // Copy the trailer from flash into dedicated cache
        memcpy(&(custom_fds[fd].cache_trailer), trailer, sizeof(FILE_TRAILER_T));

        // Set the file pointer to the original file in flash
        custom_fds[fd].flash_file = (uint8_t *)trailer + sizeof(FILE_TRAILER_T) - trailer->file_size;

        // Initialize the file descriptor from the trailer
        custom_fds[fd].flash_file_len = trailer->file_size;
        custom_fds[fd].file_status = trailer->file_status & ~STS_TAIL_PAD_MASK;
        custom_fds[fd].flash_file_trailer = trailer;

        // Set the data pointer
        if (custom_fds[fd].cache)
        {
            custom_fds[fd].data = custom_fds[fd].cache;
        }
        else
        {
            custom_fds[fd].data = custom_fds[fd].flash_file;
        }

        // Set the logical data length (excluding 32-byte trailer and 0..3 tail padding bytes)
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

    // picofs_printf("IN USE = %d\n", in_use);
    return(in_use);
}

// /*!
//  * \brief Get pointer to file header matching either the passed filename or fid.  As fid is unique it preempts name if given.
//  * 
//  * \param[in]   filename     name to find
//  * \param[in]   fid          fid to find or FS_INVALID_FID, if valid the fid is used instead of the name
//  * \param[out]  trailer      pointer to file trailer
//  * \return 0 on success
//  */
// int picofs_find_file(const char *filename, uint8_t fid, FILE_TRAILER_T **trailer)
// {
//     int err = -1;
//     int i = -1;
//     int j = -1;
//     bool search_flash = false;

//     // special case -- fid given as filename (example FID:49)
//     if ((fid == FS_INVALID_FID) && (strncasecmp(filename, "FID:", 4) == 0))
//     {
//         sscanf(filename+4, "%d:%d", &i, &j);

//         if ((i>=0) && (i<FS_NUM_FID))
//         {
//             fid = i;
//         }

//         if ((j>=0) && (j<=FS_MAX_SEQ))
//         {
//             search_flash = true;
//         }
//     }

//     if (!search_flash)
//     {
//         // if fid is known then index it directly, otherwise search for file name
//         if ((fid != FS_INVALID_FID) &&
//             picofs_files[fid].valid &&
//             (fid == picofs_files[fid].trailer->file_id) &&
//             !(picofs_files[fid].trailer->file_status & STS_DELETED))
//         {
//             *trailer = picofs_files[fid].trailer;
//             err = 0;
//         }
//         else if ((fid == FS_INVALID_FID) && filename)
//         {
//             // search ram list of latest files
//             for(i=0; i < FS_NUM_FID; i++)
//             {
//                 if ((strcmp(filename, picofs_files[i].trailer->name) == 0) && !(picofs_files[i].trailer->file_status & STS_DELETED))
//                 {
//                     *trailer = picofs_files[i].trailer;
//                     err = 0;
//                     break;
//                 }
//             }
//         }
//     }
//     else
//     {
//         // special case: user specified sequence number (used to access old versions of file that remain in flash)
//         err = picofs_find_old_file_in_flash(filename, fid, (uint8_t)j, trailer); 
//     }
//     return(err);
// }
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

    // Special case: FID given as filename (e.g., "FID:49" or "FID:49:12")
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
        // If fid is known, index picofs_files directly; otherwise search by filename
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
        // Special case: user specified sequence number to access an older version remaining in flash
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
//     int i;
//     static bool init_fds = true;

//     // track file system changes for shell tab-completion of file names
//     tab_completion_sequence = 1;

//     // zero out all file descriptiors before using file system 
//     if (init_fds)
//     {
//         memset((char *)custom_fds, 0, sizeof(custom_fds));

//         for(i=0; i < FS_MAX_FILE_DESCRIPTORS; i++)
//         {
//             custom_fds[i].rollover_fid = FS_INVALID_FID;   // TODO: add any other fields that require non-zero default values
//         }

//         init_fds = false;        
//     }

//     if (!err)
//     {
//         //picofs_printf("picofs_initialize creating file system semaphone...\n");
//         picofs_mutex = xSemaphoreCreateMutex();

//         if (picofs_mutex)
//         {
//             //picofs_printf("picofs: init: success creating file system mutex\n");
//             err = 0;
//         }
//         else
//         {
//             picofs_printf("picofs: init: failed to create file system mutext **FUBAR**\n");
//             err = -99;
//         }
//     }

//     if (!err)
//     {    
//         //picofs_printf("picofs_initialize creating crc dma semaphone...\n");
//         crc_mutex = xSemaphoreCreateMutex();

//         if (crc_mutex)
//         {
//             //picofs_printf("picofs: init: success creating crc mutex\n");
//             err = 0;
//         }
//         else
//         {
//             picofs_printf("picofs: init: failed to create crc mutext **FUBAR**\n");
//             err = -101;
//         }
//     }

//     // scan flash and cache pointers to all files
//     //picofs_printf("picofs_initialize refreshing file cache...\n");
//     picofs_refresh_files();

//     return(err);
// }
int picofs_initialize(void)
{
    int err = 0;
    static bool init_fds = true;

    // Track file system changes for shell tab-completion of file names
    tab_completion_sequence = 1;

    // Zero out all file descriptors once before using file system
    if (init_fds)
    {
        memset((void *)custom_fds, 0, sizeof(custom_fds));

        for (int i = 0; i < FS_MAX_FILE_DESCRIPTORS; i++)
        {
            custom_fds[i].rollover_fid = FS_INVALID_FID;
        }

        init_fds = false;
    }

    if (!picofs_mutex)
    {
        picofs_mutex = xSemaphoreCreateMutex();
        if (!picofs_mutex)
        {
            picofs_printf("picofs: init: failed to create file system mutex **FUBAR**\n");
            err = -99;
        }
    }

    if (!err && !crc_mutex)
    {
        crc_mutex = xSemaphoreCreateMutex();
        if (!crc_mutex)
        {
            picofs_printf("picofs: init: failed to create crc mutex **FUBAR**\n");
            err = -101;
        }
    }

    if (!err)
    {
        if (xSemaphoreTake(picofs_mutex, PICOFS_MUTEX_TIMEOUT) == pdTRUE)
        {
            // Scan flash and cache pointers to all valid latest files
            picofs_refresh_files();
            xSemaphoreGive(picofs_mutex);
        }
        else
        {
            err = -102;
        }
    }

    return err;
}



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

// int picofs_open_download_file(const char *name, size_t known_size) 
// {
//     int err = -1;
//     int fd = -1;

//     fd = picofs_find_available_fd();   // NB we are bypassing the wrappers so have to manage file descriptors directly in this function
    
//     if (fd == -1) 
//     {
//         errno = ENFILE; // Too many open files
//         return -1;
//     }

//     // add an extra page so that we always have space for the trailer
//     known_size += FS_PAGE_SIZE;

//     // open file
//     if (err = picofs_open_file(fd, name, O_WRONLY | O_CREAT | O_TRUNC /*| O_APPEND*/, FS_INVALID_FID, true, known_size))  // TODO: why disable rollover?
//     {
//         // attempt to free flash memory
//         picofs_purge_file_system(true);

//         // retry opening file
//         err = picofs_open_file(fd, name, O_WRONLY | O_CREAT | O_TRUNC /*| O_APPEND*/, FS_INVALID_FID, true, known_size);
//     }

//     if (!err)
//     {
//         //picofs_printf("picofs_open_download_file: set fd = %d to IN_USE = TRUE\n", fd);
//         custom_fds[fd].in_use = true;
//     }
//     else
//     {
//         picofs_release_fd(fd);
//         fd = -1;
//     }

//     return(fd);
// }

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

    fd = picofs_find_available_fd(); // Bypassing wrappers: manage fd lifecycle directly
    if (fd == -1)
    {
        xSemaphoreGive(picofs_mutex);
        errno = ENFILE;
        return -1;
    }

    // Mark descriptor in-use BEFORE picofs_open_file() so cache/realloc guards see an active fd
    custom_fds[fd].in_use = true;

    // Add an extra page so there is always space for the 32-byte trailer
    known_size += FS_PAGE_SIZE;

    // Note: disable_fid_rollover = false allows normal FID rollover if overwriting an existing file at MAX_SEQ
    err = picofs_open_file(fd, name, O_WRONLY | O_CREAT | O_TRUNC, FS_INVALID_FID, false, known_size);
    if (err != 0)
    {
        // Attempt to reclaim obsolete sectors and retry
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
