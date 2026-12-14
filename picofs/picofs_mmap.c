/**
 * Copyright (c) 2025 NewmanIsTheStar
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <fcntl.h>
#include "lwip/netdb.h"
#include "FreeRTOS.h"
#include "picofs.h"
#include "FreeRTOS.h"
#include "semphr.h"

//prototypes
int picofs_get_fd_from_mmap_address(const void *addr);

// external variables
extern PICOFS_FD_T custom_fds[FS_MAX_FILE_DESCRIPTORS];
#if FAKE_FLASH == 1
extern FILE_TEST_T test_filesystem[FS_TEST_ROWS];
#endif

// extern
extern SemaphoreHandle_t picofs_mutex;

//static variables


// /*!
//  * \brief crude mmap
//  * 
//  * \param addr     ignored -- set to NULL
//  * \param len      number of bytes to map
//  * \param prot     memory protection
//  * \param flags    mapping attributes
//  * \param fd       open file descriptor
//  * \param offset   offset to start of mapping e.g. offset of zero maps from the start of file
//  * \return pointer to mapping on success
//  */
// void *picofs_mmap(void *addr, size_t len, int prot, int flags, int fd, uint32_t offset) 
// {
//     int target_fd = fd - 3;
    
//     // handle RAM-only anonymous mappings
//     if (flags & MAP_ANONYMOUS) 
//     {
//         if (!(prot & (PROT_READ | PROT_WRITE))) 
//         {
//             errno = EINVAL;
//             return(MAP_FAILED);
//         }
        
//         void *ptr = malloc(len);
        
//         if (!ptr) 
//         {
//             errno = ENOMEM;
//             return(MAP_FAILED);
//         }
        
//         return ptr;
//     }

//     // handle file mappings (MAP_SHARED or read-only MAP_PRIVATE with valid fd)
//     if ((flags & (MAP_SHARED | MAP_PRIVATE)) && (fd >= 3))
//     {
//         if ((target_fd >= FS_MAX_FILE_DESCRIPTORS) || !custom_fds[target_fd].in_use)
//         {
//             errno = EBADF;
//             return(MAP_FAILED);
//         }

//         if ((len == 0) || (offset > custom_fds[target_fd].data_len) || (len > (custom_fds[target_fd].data_len - offset)))
//         {
//             errno = EINVAL;
//             return(MAP_FAILED);
//         }

//         if (prot & PROT_WRITE) 
//         {
//             if (!(flags & MAP_SHARED) || !custom_fds[target_fd].cache)
//             {
//                 errno = EACCES;
//                 return(MAP_FAILED);
//             }

//             custom_fds[target_fd].mmap_ref_count++;
//             return((void *)(custom_fds[target_fd].cache + offset));
//         }
//         else if (prot & PROT_READ)
//         {
//             // Prefer flash_file for direct XIP read mapping; fall back to RAM cache if file is new/unflushed
//             uint8_t *base = custom_fds[target_fd].flash_file ? custom_fds[target_fd].flash_file : custom_fds[target_fd].cache;
//             if (!base)
//             {
//                 errno = ENXIO;
//                 return(MAP_FAILED);
//             }

//             custom_fds[target_fd].mmap_ref_count++;
//             return((void *)(base + offset));
//         }        
//     }

//     // handle read-only direct flash mappings
//     if (prot & PROT_WRITE) 
//     {
//         // microcontroller flash cannot be written directly via pointer like RAM
//         errno = EACCES; 
//         return(MAP_FAILED);
//     }

//     // calculate direct pointer in flash file system address space
//     uintptr_t picofs_raw_address = FS_BASE + offset;
    
//     // ensure bounds match standard flash boundaries
//     if (offset + len > PICO_FLASH_SIZE_BYTES) 
//     {
//         errno = ENXIO;
//         return(MAP_FAILED);
//     }

//     return ((void *)picofs_raw_address);
// }

void *picofs_mmap(void *addr, size_t len, int prot, int flags, int fd, uint32_t offset)
{
    (void)addr;

    // 1. Handle RAM-only anonymous mappings
    if (flags & MAP_ANONYMOUS)
    {
        if ((len == 0) || !(prot & (PROT_READ | PROT_WRITE)))
        {
            errno = EINVAL;
            return MAP_FAILED;
        }

        void *ptr = malloc(len);
        if (!ptr)
        {
            errno = ENOMEM;
            return MAP_FAILED;
        }

        return ptr;
    }

    // 2. Handle file mappings (MAP_SHARED or read-only MAP_PRIVATE)
    if (flags & (MAP_SHARED | MAP_PRIVATE))
    {
        int target_fd = fd - 3;
        if ((fd < 3) || (target_fd >= FS_MAX_FILE_DESCRIPTORS))
        {
            errno = EBADF;
            return MAP_FAILED;
        }

        void *mapped_ptr = MAP_FAILED;
        int map_errno = 0;

        if (xSemaphoreTake(picofs_mutex, pdMS_TO_TICKS(1000)) == pdTRUE)
        {
            if (!custom_fds[target_fd].in_use)
            {
                map_errno = EBADF;
            }
            else if ((len == 0) ||
                     (offset > custom_fds[target_fd].data_len) ||
                     (len > (custom_fds[target_fd].data_len - offset)))
            {
                map_errno = EINVAL;
            }
            else if (prot & PROT_WRITE)
            {
                if (!(flags & MAP_SHARED) || !custom_fds[target_fd].cache)
                {
                    map_errno = EACCES;
                }
                else
                {
                    custom_fds[target_fd].mmap_ref_count++;
                    mapped_ptr = (void *)(custom_fds[target_fd].cache + offset);
                }
            }
            else if (prot & PROT_READ)
            {
                // Prefer flash_file for direct XIP read mapping; fall back to RAM cache if unflushed
                uint8_t *base = custom_fds[target_fd].flash_file ? custom_fds[target_fd].flash_file : custom_fds[target_fd].cache;
                if (!base)
                {
                    map_errno = ENXIO;
                }
                else
                {
                    custom_fds[target_fd].mmap_ref_count++;
                    mapped_ptr = (void *)(base + offset);
                }
            }
            else
            {
                map_errno = EINVAL;
            }

            xSemaphoreGive(picofs_mutex);
        }
        else
        {
            map_errno = EBUSY;
        }

        if (mapped_ptr == MAP_FAILED)
        {
            errno = map_errno;
        }
        return mapped_ptr;
    }

    // 3. Handle direct read-only flash mappings (no MAP_SHARED / MAP_PRIVATE / MAP_ANONYMOUS)
    if (prot & PROT_WRITE)
    {
        errno = EACCES;
        return MAP_FAILED;
    }

    if ((len == 0) || (offset > PICO_FLASH_SIZE_BYTES) || (len > (PICO_FLASH_SIZE_BYTES - offset)))
    {
        errno = ENXIO;
        return MAP_FAILED;
    }

    return (void *)(FS_BASE + offset);
}


/**
 * Unmaps the memory allocated or pointed to by picofs_mmap
 */
int picofs_munmap(void *addr, size_t len)
{
    (void)len;

    if ((addr == NULL) || (addr == MAP_FAILED))
    {
        return -1;
    }

    uintptr_t address = (uintptr_t)addr;

    if (xSemaphoreTake(picofs_mutex, pdMS_TO_TICKS(1000)) == pdTRUE)
    {
        int fd = picofs_get_fd_from_mmap_address(addr);

        if ((fd >= 0) && (fd < FS_MAX_FILE_DESCRIPTORS) && custom_fds[fd].in_use)
        {
            if (custom_fds[fd].mmap_ref_count > 0)
            {
                custom_fds[fd].mmap_ref_count--;
            }

            // Release fd if close() was postponed while this mapping was active
            if (custom_fds[fd].mmap_delayed_close && (custom_fds[fd].mmap_ref_count == 0))
            {
                picofs_close(fd);
                picofs_release_fd(fd);
            }

            xSemaphoreGive(picofs_mutex);
            return 0;
        }

        xSemaphoreGive(picofs_mutex);
    }
    else
    {
        return -1;
    }

    // If it points inside the Flash XIP window, nothing to free
    if ((address >= FS_BASE) && (address < (FS_BASE + PICO_FLASH_SIZE_BYTES)))
    {
        return 0;
    }

    // RAM not associated with a file descriptor: assume anonymous mapping and free the malloc'd buffer
    free(addr);
    return 0;
}



// int picofs_get_fd_from_mmap_address(void *addr) 
// {
//     int i;
//     int fd = -1;

//     for(i=0; i < FS_MAX_FILE_DESCRIPTORS; i++)
//     {
//         // check if matches a file cache 
//         if ((addr >= (void *)custom_fds[i].cache) && (addr < (void *)(custom_fds[i].cache + custom_fds[i].cache_len)))
//         {
//             fd = i;
//             break;
//         }

//         // check if matches a file (i.e. mmap readonly which points directly to a file in flash)
//         if ((addr >= (void *)custom_fds[i].data) && (addr < (void *)(custom_fds[i].data + custom_fds[i].data_len)))
//         {
//             fd = i;
//             break;
//         }        
//     }
    
//     return(fd);
// }

int picofs_get_fd_from_mmap_address(const void *addr)
{
    if (!addr)
    {
        return -1;
    }

    uintptr_t target = (uintptr_t)addr;

    for (int i = 0; i < FS_MAX_FILE_DESCRIPTORS; i++)
    {
        if (!custom_fds[i].in_use)
        {
            continue;
        }

        // 1. Check if addr falls within the descriptor's RAM cache
        if (custom_fds[i].cache && (custom_fds[i].cache_len > 0))
        {
            uintptr_t cache_start = (uintptr_t)custom_fds[i].cache;
            uintptr_t cache_end   = cache_start + custom_fds[i].cache_len;

            if ((target >= cache_start) && (target < cache_end))
            {
                return i;
            }
        }

        // 2. Check if addr falls within the descriptor's flash XIP mapping (flash_file)
        if (custom_fds[i].flash_file && (custom_fds[i].data_len > 0))
        {
            uintptr_t flash_start = (uintptr_t)custom_fds[i].flash_file;
            uintptr_t flash_end   = flash_start + custom_fds[i].data_len;

            if ((target >= flash_start) && (target < flash_end))
            {
                return i;
            }
        }
    }

    return -1;
}


int picofs_msync(void *addr, size_t length, int flags)
{
    int err = -1;
    int fd = -1;
    int fid = FS_INVALID_FID;
    
    fd = picofs_get_fd_from_mmap_address(addr);

    if ((fd >= 0) && (fd < FS_MAX_FILE_DESCRIPTORS))
    {
        err = picofs_sync_file_regular(fd, false);

        // if (!picofs_sync_file_regular(fd, false))
        // {
        //     err = 0;

        //     // remember fid in case of rollover
        //     fid = custom_fds[fd].cache_trailer.file_id;

        //     // increment sequence number 
        //     picofs_increment_sequence(&(custom_fds[fd].cache_trailer));

        //     if (custom_fds[fd].cache_trailer.file_id != fid)
        //     {
        //         // rollover occured to a new fid so schedule the deletion of the file with old fid
        //         // the deletion occurs during the next msync or close of the file 
        //         custom_fds[fd].rollover_fid = fid;  
        //     }
        // }
    }

    return(err);
}

// when you are tired of doing the right thing...
char *picofs_get_file_data_ptr(char *filename)
{
    char *address = NULL;
    FILE_TRAILER_T *file_trailer;

    if (!picofs_find_file(filename, FS_INVALID_FID, &file_trailer))
    {
        address = (char *)file_trailer + sizeof(FILE_TRAILER_T) - file_trailer->file_size;
    }
    
    return(address);
}