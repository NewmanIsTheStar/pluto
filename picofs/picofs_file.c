/**
 * Copyright (c) 2025 NewmanIsTheStar
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <fcntl.h>
#include <hardware/flash.h>
#include "picofs.h"


//prototypes



// external variables
extern PICOFS_FD_T custom_fds[FS_MAX_FILE_DESCRIPTORS];
#if FAKE_FLASH == 1
FILE_TEST_T test_filesystem[FS_TEST_ROWS];
#endif


//static variables
FILE_STATUS_T picofs_files[FS_NUM_FID]; 


// /*!
//  * \brief check if sequence number is the latest for given file name by scanning flash
//  * 
//  * \param[in]   filename     name to find
//  * \param[in]   file_id      fid to find
//  * 
//  * \param[out]  sequence       pointer to file header
//  *  *     
//  * \return 0 if latest, 1 if not latest sequence
//  */
// int picofs_is_latest_file_sequence_from_flash(char *filename, uint8_t file_id, uint8_t sequence) 
// {
//     int islatest = 1;
//     FILE_TRAILER_T *t = NULL;

//     while(!picofs_iter_next_file(&t, false))
//     {
//         if (t)
//         {
//             if (((t->file_id == file_id) || (strcmp(t->name, filename) == 0)) && (t->file_sequence > sequence))
//             {
//                islatest = 0;  // we found a later sequence
//                break;
//             }
//         }
//         else
//         {
//             picofs_printf("picofs: error: next iter unexpectedly returned a NULL pointer without an error return value\n");
//             break;
//         }
//     }

//     return(islatest);
// }

/*!
 * \brief Check if sequence number is the latest in flash for a given FID (or filename)
 * 
 * \param[in]   filename   Name to match (used only if file_id == FS_INVALID_FID)
 * \param[in]   file_id    FID to match, or FS_INVALID_FID to match by filename
 * \param[in]   sequence   Sequence number to test
 *     
 * \return 1 if no newer sequence exists in flash (is latest), 0 if superseded by a higher sequence
 */
int picofs_is_latest_file_sequence_from_flash(const char *filename, uint8_t file_id, uint8_t sequence)
{
    int is_latest = 1;
    FILE_TRAILER_T *t = NULL;

    while (!picofs_iter_next_file(&t, false))
    {
        if (t)
        {
            bool id_match = (file_id != FS_INVALID_FID) && (t->file_id == file_id);
            bool name_match = (file_id == FS_INVALID_FID) && filename &&
                              (strncmp(t->name, filename, sizeof(t->name)) == 0);

            if ((id_match || name_match) && (t->file_sequence > sequence))
            {
                is_latest = 0; // Found a newer sequence in flash
                break;
            }
        }
        else
        {
            picofs_printf("picofs: error: next iter unexpectedly returned a NULL pointer without an error return value\n");
            break;
        }
    }

    return is_latest;
}


/*!
 * \brief check if sequence number is the latest for given file name using cache
 * 
 * \param[in]   filename     name to find
 * \param[in]   file_id      fid to find
 * \param[out]  sequence       pointer to file header
 *  *     
 * \return 0 if latest, 1 if not latest sequence
 */
int picofs_is_latest_file_sequence_from_cache(char *filename, uint8_t file_id, uint8_t sequence)
{
    int islatest = 1;
    int i;
    
    // use fid if provided to index directly
    if (file_id != FS_INVALID_FID)
    {
        if (picofs_files[i].trailer->file_sequence > sequence)
        {
            islatest = 0;
        }
    }
    else // search for name
    {
        for(i=0; i< FS_NUM_FID; i++)
        {
            if ((strcmp(picofs_files[i].trailer->name, filename) == 0) && (picofs_files[i].trailer->file_sequence > sequence))
            {
                islatest = 0;
                break;
            }
        }
    }

    return(islatest);
}


/*!
 * \brief Create initial trailer for new empty file
 * 
 * \param[in]   fd     file descriptor
 * 
 * \param[out]  name   file name
 *  
 * \return 0 on success
 */
int picofs_create_file_trailer(int fd, const char *name)
{
    int err = -1;
    uint8_t file_id = FS_INVALID_FID;

    file_id = picofs_get_new_file_id();

    // if file_id is valid
    if ((file_id != FS_INVALID_FID))
    {       
        // create new trailer in the fd cache 
        STRNCPY(custom_fds[fd].cache_trailer.magic_number, "pfs", sizeof(custom_fds[fd].cache_trailer.magic_number));                                                            
        custom_fds[fd].cache_trailer.picofs_version = FS_VERION;
        custom_fds[fd].cache_trailer.file_id = file_id;
        custom_fds[fd].cache_trailer.file_sequence = 0;
        custom_fds[fd].cache_trailer.file_status= 0;
        custom_fds[fd].cache_trailer.file_size = sizeof(FILE_TRAILER_T);
        custom_fds[fd].cache_trailer.crc = 0;
        STRNCPY(custom_fds[fd].cache_trailer.name, name, sizeof(custom_fds[fd].cache_trailer.name));

        err = 0;
    }

    // store trailer in the cached file too (this is used to bootstrap the second initialization of the fd from cache)
    if (!err && custom_fds[fd].cache)
    {        
        memcpy(custom_fds[fd].cache, (char *)&(custom_fds[fd].cache_trailer), sizeof(FILE_TRAILER_T));
    }    

    return(err);
}


// /*!
//  * \brief get a new file id
//  * 
//  * \return file_id or FS_INVALID_FID on failure
//  */
// uint8_t picofs_get_new_file_id(void)
// {
//     int i;
//     int fid = FS_INVALID_FID;

//     for(i=0; i<FS_NUM_FID; i++)
//     {
//         if (!picofs_files[i].valid)
//         {
//             // TODO: locking and claim fid as reserved but not valid yet
//             fid = i;
//             break;
//         }
//     }

//     return(fid);
// }
/*!
 * \brief Allocate an unused file identifier not present in flash or currently open descriptors
 * 
 * \return Available file_id (0 .. FS_NUM_FID - 1), or FS_INVALID_FID if all IDs are in use
 */
uint8_t picofs_get_new_file_id(void)
{
    for (int i = 0; i < FS_NUM_FID; i++)
    {
        if ((uint8_t)i == FS_INVALID_FID)
        {
            continue;
        }

        // 1. Skip if FID has a valid trailer in flash
        if (picofs_files[i].valid)
        {
            continue;
        }

        // 2. Skip if any currently open file descriptor already claimed this FID
        bool claimed_by_open_fd = false;
        for (int fd = 0; fd < FS_MAX_FILE_DESCRIPTORS; fd++)
        {
            if (custom_fds[fd].in_use &&
                ((custom_fds[fd].cache_trailer.file_id == (uint8_t)i) ||
                 (custom_fds[fd].rollover_fid == (uint8_t)i)))
            {
                claimed_by_open_fd = true;
                break;
            }
        }

        if (!claimed_by_open_fd)
        {
            return (uint8_t)i;
        }
    }

    return FS_INVALID_FID;
}



/*!
 * \brief find file id and sequence for file at given address
 * 
 * \return file_id or FS_INVALID_FID on failure
 */
uint8_t picofs_find_file_at_location(char *search, FILE_TRAILER_T **trailer)
{
    int err = -1;
    char *p = NULL;
    FILE_TRAILER_T *t = NULL;
    uint8_t file_id = FS_INVALID_FID;
    uint8_t file_sequence = 0;    
    bool found = false;

    *trailer = NULL;

    if ((search < FS_START) || (search >= FS_END))
    {
        // search location is invalid
        return (FS_INVALID_FID);
    }

    // scan forwards through flash
    p = search;

    // scan flash
    while (p < FS_END)
    {
        t = (FILE_TRAILER_T *)p;

        if ((strncmp(t->magic_number, "pfs", 4) == 0) &&
            (t->picofs_version == FS_VERION))
        {
            // picofs_printf("Search began @ %p  found first file trailer @ %p which is a delta of %p\n", search, p, p-search);
            // check that file trailer is for a file that overlaps our search location 
            if ((char *)(p - t->file_size) <= search)
            {
                file_id = t->file_id;
                file_sequence = t->file_sequence;
                *trailer = t;               
            }
            else
            {
                // picofs_printf("ignoring file %s because its size %0x does not overlap the search start point\n", t->name, t->file_size);
                //hex_dump(search, p-search+sizeof(FILE_TRAILER_T));  // requires #include "utility.h"
            }

            break;
        }
        else
        {
            p++;
        }
    }

    return(file_id);
}

// /*!
//  * \brief iterator function to move to the next file in flash searching backwards
//  * \param[in]   current_file      pointer to current file or NULL to initiate new walk
//  * 
//  * \return 0 on success
//  */
// int picofs_iter_next_file(FILE_TRAILER_T **current_file, bool ignore_crc)
// {
//     int not_found = 1;
//     char *p = NULL;
//     FILE_TRAILER_T *t = NULL;

//     //ignore_crc = true;

//     if (((char *)*current_file < FS_START) || ((char *)*current_file >= FS_END))
//     {
//         p = FS_END - 1 - sizeof(FILE_TRAILER_T);
//     }
//     else
//     {
//         p = (char *)*current_file;
//     }

//     // scan backwards through flash until we find next file
//     do
//     {
//         t = (FILE_TRAILER_T *)p;

//         // move to new location
//         // we cannot ignore the crc when skipping over files as the corrupted file may have been overwritten with a new file
//         if ((strncmp(t->magic_number, "pfs", 4) == 0) &&
//             (t->picofs_version == FS_VERION) &&
//             ((t->file_size >= sizeof(FILE_TRAILER_T)) && (t->file_size < FS_MAX_FILE_SIZE)) &&
//             ((t->crc == picofs_calculate_crc32(((const uint8_t *)(p + sizeof(FILE_TRAILER_T) - t->file_size)), t->file_size - sizeof(FILE_TRAILER_T)))))
//         {
//             p = p - t->file_size; 
//         }        
//         else
//         {
//             p--;
//         }

//         // check if new location contains a file trailer
//         t = (FILE_TRAILER_T *)p;
//         if ((strncmp(t->magic_number, "pfs", 4) == 0) &&
//             (t->picofs_version == FS_VERION) &&
//             ((t->file_size >= sizeof(FILE_TRAILER_T)) && (t->file_size < FS_MAX_FILE_SIZE)) &&
//             (ignore_crc || (t->crc == picofs_calculate_crc32(((const uint8_t *)(p + sizeof(FILE_TRAILER_T) - t->file_size)), t->file_size - sizeof(FILE_TRAILER_T)))))            
//         {
//             not_found = 0;
//             break;
//         }

//     } while ((p >= FS_START) && not_found);
    
//     if (!not_found)
//     {
//         *current_file = (FILE_TRAILER_T *)p;

//         // picofs_printf("picofs_iter_next_file: return: %s %d %p\n", t->name, not_found, *current_file);
//     }
//     else
//     {
//         // picofs_printf("picofs_iter_next_file: returning not found %d\n", not_found);
//     }

//     return(not_found);
// }

// /*!
//  * \brief iterator function to move to the next file in flash searching backwards
//  * \param[in]   current_file      pointer to current file or NULL to initiate new walk
//  * 
//  * \return 0 on success
//  */
// int picofs_iter_next_file(FILE_TRAILER_T **current_file, bool ignore_crc)
// {
//     int not_found = 1;
//     char *p = NULL;
//     FILE_TRAILER_T *t = NULL;
//     bool new_walk = false;

//     if (!current_file)
//     {
//         return(1);
//     }

//     if (((char *)*current_file < FS_START) || ((char *)*current_file >= FS_END))
//     {
//         // Start at the highest 4-byte-aligned trailer slot in flash
//         p = (char *)(((uintptr_t)(FS_END - sizeof(FILE_TRAILER_T))) & ~3u);
//         new_walk = true;
//     }
//     else
//     {
//         // Align current pointer to 4-byte boundary as a defensive guard
//         p = (char *)((uintptr_t)(*current_file) & ~3u);
//     }

//     // Scan backwards through flash until we find next file
//     while (p >= FS_START)
//     {
//         if (!new_walk)
//         {
//             t = (FILE_TRAILER_T *)p;

//             // If p is currently sitting on a valid file trailer, jump past this file first
//             // (Cannot ignore CRC here because a corrupted file may have been overwritten by a valid one)
//             if ((p <= (FS_END - sizeof(FILE_TRAILER_T))) &&
//                 (strncmp(t->magic_number, "pfs", 4) == 0) &&
//                 (t->picofs_version == FS_VERION) &&
//                 ((t->file_size >= sizeof(FILE_TRAILER_T)) && (t->file_size < FS_MAX_FILE_SIZE)) &&
//                 ((p + sizeof(FILE_TRAILER_T) - t->file_size) >= FS_START) &&
//                 (t->crc == picofs_calculate_crc32(((const uint8_t *)(p + sizeof(FILE_TRAILER_T) - t->file_size)), t->file_size - sizeof(FILE_TRAILER_T))))
//             {
//                 // Subtract file_size and round down to 4-byte boundary to land on the
//                 // exact 4-byte-aligned trailer slot immediately preceding this file's pre-padding
//                 p = (char *)(((uintptr_t)(p - t->file_size)) & ~3u);
//             }
//             else
//             {
//                 p -= 4;
//             }
//         }
//         else
//         {
//             // On the very first iteration of a new walk, check the initial slot directly
//             // without skipping past it first
//             new_walk = false;
//         }

//         if (p < FS_START)
//         {
//             break;
//         }

//         // Check if current location contains a valid file trailer
//         t = (FILE_TRAILER_T *)p;
//         if ((p <= (FS_END - sizeof(FILE_TRAILER_T))) &&
//             (strncmp(t->magic_number, "pfs", 4) == 0) &&
//             (t->picofs_version == FS_VERION) &&
//             ((t->file_size >= sizeof(FILE_TRAILER_T)) && (t->file_size < FS_MAX_FILE_SIZE)) &&
//             ((p + sizeof(FILE_TRAILER_T) - t->file_size) >= FS_START) &&
//             (ignore_crc || (t->crc == picofs_calculate_crc32(((const uint8_t *)(p + sizeof(FILE_TRAILER_T) - t->file_size)), t->file_size - sizeof(FILE_TRAILER_T)))))
//         {
//             not_found = 0;
//             break;
//         }
//     }

//     if (!not_found)
//     {
//         *current_file = (FILE_TRAILER_T *)p;
//     }

//     return(not_found);
// }

static inline bool picofs_is_valid_trailer(const char *p, bool ignore_crc)
{
    if ((p < FS_START) || (p > (FS_END - sizeof(FILE_TRAILER_T))))
    {
        return false;
    }

    const FILE_TRAILER_T *t = (const FILE_TRAILER_T *)p;

    if ((strncmp(t->magic_number, "pfs", 4) != 0) ||
        (t->picofs_version != FS_VERION) ||
        (t->file_size < sizeof(FILE_TRAILER_T)) ||
        (t->file_size >= FS_MAX_FILE_SIZE))
    {
        return false;
    }

    const char *file_start = p + sizeof(FILE_TRAILER_T) - t->file_size;
    if (file_start < FS_START)
    {
        return false;
    }

    if (!ignore_crc)
    {
        size_t data_len = t->file_size - sizeof(FILE_TRAILER_T);
        if (t->crc != picofs_calculate_crc32((const uint8_t *)file_start, data_len))
        {
            return false;
        }
    }

    return true;
}

/*!
 * \brief Iterator function to move to the next file in flash searching backwards
 * \param[in,out] current_file  Pointer to current file trailer, or NULL to initiate a new walk
 * \param[in]     ignore_crc    If true, match trailers even if payload CRC validation fails
 * 
 * \return 0 on success (next file found), 1 when no more files exist
 */
int picofs_iter_next_file(FILE_TRAILER_T **current_file, bool ignore_crc)
{
    char *p = NULL;
    bool new_walk = false;

    if (!current_file)
    {
        return 1;
    }

    if (((char *)*current_file < FS_START) || ((char *)*current_file >= FS_END))
    {
        // Start at the highest 4-byte-aligned trailer slot in flash
        p = (char *)(((uintptr_t)(FS_END - sizeof(FILE_TRAILER_T))) & ~(uintptr_t)3u);
        new_walk = true;
    }
    else
    {
        // Align current pointer to 4-byte boundary as a defensive guard
        p = (char *)((uintptr_t)(*current_file) & ~(uintptr_t)3u);
    }

    while (p >= FS_START)
    {
        if (!new_walk)
        {
            // Jump past the current valid file (always verify CRC here so partially
            // overwritten/corrupt regions are scanned word-by-word rather than skipped)
            if (picofs_is_valid_trailer(p, false))
            {
                const FILE_TRAILER_T *t = (const FILE_TRAILER_T *)p;
                p = (char *)(((uintptr_t)(p - t->file_size)) & ~(uintptr_t)3u);
            }
            else
            {
                p -= 4;
            }
        }
        else
        {
            // On the first iteration of a new walk, inspect the initial slot directly
            new_walk = false;
        }

        if (p < FS_START)
        {
            break;
        }

        if (picofs_is_valid_trailer(p, ignore_crc))
        {
            *current_file = (FILE_TRAILER_T *)p;
            return 0;
        }
    }

    return 1;
}





// /*!
//  * \brief rebuild the global list of files
//  *     
//  * \return 0 on success
//  */
// int picofs_refresh_files(void) 
// {
//     int err = -1;
//     FILE_TRAILER_T *current = NULL;

//     memset(picofs_files, 0, sizeof(picofs_files));

//     while(!picofs_iter_next_file(&current, /*true*/ false))  // FOR DEBUG allow files with bad CRC in cache
//     {
//         if (current)
//         {
//             picofs_files[current->file_id].valid = true;

//             if (!picofs_files[current->file_id].trailer || (current->file_sequence >= picofs_files[current->file_id].trailer->file_sequence))
//             {
//                 picofs_files[current->file_id].trailer = current;
//             }
//         }
//         else
//         {
//             picofs_printf("picofs: error: next iter unexpectedly returned a NULL pointer without an error return value\n");
//             break;
//         }
//     }

//     return(0);
// }
/*!
 * \brief Rebuild the global list of latest file trailers from flash
 *
 * \return 0 on success
 */
int picofs_refresh_files(void)
{
    FILE_TRAILER_T *current = NULL;

    memset(picofs_files, 0, sizeof(picofs_files));

    while (!picofs_iter_next_file(&current, false))
    {
        if (current)
        {
            if (current->file_id < FS_NUM_FID)
            {
                picofs_files[current->file_id].valid = true;

                // Use strictly greater (>) so on identical sequence numbers the higher-address
                // trailer encountered first in the backwards walk wins
                if (!picofs_files[current->file_id].trailer ||
                    (current->file_sequence > picofs_files[current->file_id].trailer->file_sequence))
                {
                    picofs_files[current->file_id].trailer = current;
                }
            }
        }
        else
        {
            picofs_printf("picofs: error: next iter unexpectedly returned a NULL pointer without an error return value\n");
            break;
        }
    }

    return 0;
}



/*!
 * \brief increment sequence number and handle rollover
 * 
 * \param[in]   trailer     trailer to modify
 *     
 * \return 0 on success
 */
int picofs_increment_sequence(FILE_TRAILER_T *trailer)
{
    int err = -1;
    uint8_t new_fid = FS_INVALID_FID;

    if (trailer->file_sequence == (FS_MAX_SEQ -1))
    {
        // out of sequence numbers so change to new FID NB: caller is responsible for deleting the old fid
        new_fid = picofs_get_new_file_id();

        if (new_fid != FS_INVALID_FID)
        {
            trailer->file_id = new_fid;
            trailer->file_sequence = 0;

            err = 0;
        }
    }
    else
    {
        trailer->file_sequence++;
        err = 0; 
    }   

    return(err);
}



/*!
 * \brief check if deleted file has remnants in other sectors (this means it cannot be erased)
 * 
 * \param[in]   deleted_file     deleted file trailer
 * 
 * \return 0 on success
 */
bool picofs_deleted_file_has_remnants_in_other_sectors(FILE_TRAILER_T *deleted_file) 
{
    bool has_remnants = false;
    int i;
    FILE_TRAILER_T *current = NULL;
    int deleted_file_start_sector = 0;
    int deleted_file_end_sector = 0;
    int remnant_file_end_sector = 0;

    if (!(deleted_file->file_status & STS_DELETED))
    {
        picofs_printf("picofs: internal error: searching for remnants of [FID:%d SEQ:%d] but it is not deleted\n", deleted_file->file_id, deleted_file->file_sequence);
        return(false);        
    }

    deleted_file_start_sector = picofs_get_start_sector(deleted_file);
    deleted_file_end_sector = picofs_get_end_sector(deleted_file);

    if (deleted_file_start_sector != deleted_file_end_sector)
    {
        picofs_printf("picofs: error: deleted file spans sectors %d to %d\n", deleted_file_start_sector, deleted_file_end_sector);
        return(true);
    }

    while(!picofs_iter_next_file(&current, false))
    {
        if (current)
        {
            if (current->file_id == deleted_file->file_id)
            {
                remnant_file_end_sector = picofs_get_end_sector(current);

                // if ((deleted_file_start_sector != picofs_get_start_sector(current)) || 
                //     (deleted_file_start_sector != picofs_get_end_sector(current)))
                if ((remnant_file_end_sector != deleted_file_end_sector) && !(current->file_status & STS_DELETED))
                {
                    picofs_printf("picofs: deleted file %s [FID:%d SEQ:%d] with status %08b in sector %d has remnant in sector %d [FID:%d SEQ:%d]\n", deleted_file->name, deleted_file->file_id, deleted_file->file_sequence, deleted_file->file_status, deleted_file_end_sector, remnant_file_end_sector, current->file_id, current->file_sequence); 
                    has_remnants = true;
                    break;
                }
            }
        }
        else
        {
            picofs_printf("picofs: error: next iter unexpectedly returned a NULL pointer without an error return value\n");
            break;
        }
    }

    
    return(has_remnants);
}

/*!
 * \brief check if file is deleted and can erased
 * 
 * \param[in]   candidate_file     candidate file trailer
 *     
 * \return 0 on success
 */
bool picofs_deleted_file_ready_for_erasure(FILE_TRAILER_T *candidate_file)
{
    bool may_erase = false;

    // check if file is deleted
    if (candidate_file && (candidate_file->file_status & STS_DELETED))
    {        
        may_erase = !picofs_deleted_file_has_remnants_in_other_sectors(candidate_file);
    }

    return(may_erase);
}

/*!
 * \brief check if file is deleted and can erased
 * 
 * \param[in]   candidate_file     candidate file trailer
 *     
 * \return 0 on success
 */
bool picofs_is_filename_valid(const char *filename)
{
    if (*filename == '\0') return false;

    while (*filename) 
    {
        if (!isalnum((unsigned char)*filename) && *filename != '.')
        {
            return false; // Found a non-alphanumeric character
        }
        filename++;
    }

    return true; // All characters were alphanumeric
}

// /*!
//  * \brief find old file in flash by fid and sequence
//  * 
//  * \param[in]   filename     name to find
//  * \param[in]   file_id      fid to find
//  * 
//  * \param[out]  sequence       pointer to file header
//  *  *     
//  * \return 0 if latest, 1 if not latest sequence
//  */
// int picofs_find_old_file_in_flash(const char *filename, uint8_t file_id, uint8_t sequence, FILE_TRAILER_T **trailer) 
// {
//     bool found = false;
//     FILE_TRAILER_T *t = NULL;

//     while(!picofs_iter_next_file(&t, false))
//     {
//         if (t)
//         {
//             if (((t->file_id == file_id) || (strcmp(t->name, filename) == 0)) && (t->file_sequence == sequence))
//             {
//                found = true; 
//                *trailer = t;
//                break;
//             }
//         }
//         else
//         {
//             picofs_printf("picofs: error: next iter unexpectedly returned a NULL pointer without an error return value\n");
//             break;
//         }
//     }

//     return(!found);
// }
/*!
 * \brief Find a specific historical version of a file in flash by FID (or filename) and sequence number
 * 
 * \param[in]   filename   Name to find (used only if file_id == FS_INVALID_FID)
 * \param[in]   file_id    FID to find, or FS_INVALID_FID to search by filename
 * \param[in]   sequence   Target sequence number
 * \param[out]  trailer    Pointer to matching file trailer in flash
 * \return 0 on success (found), 1 if not found
 */
int picofs_find_old_file_in_flash(const char *filename, uint8_t file_id, uint8_t sequence, FILE_TRAILER_T **trailer)
{
    FILE_TRAILER_T *t = NULL;

    if (!trailer)
    {
        return 1;
    }

    *trailer = NULL;

    while (!picofs_iter_next_file(&t, false))
    {
        if (t)
        {
            if (!(t->file_status & STS_DELETED) && (t->file_sequence == sequence))
            {
                bool id_match = (file_id != FS_INVALID_FID) && (t->file_id == file_id);
                bool name_match = (file_id == FS_INVALID_FID) && filename &&
                                  (strncmp(t->name, filename, sizeof(t->name)) == 0);

                if (id_match || name_match)
                {
                    *trailer = t;
                    return 0;
                }
            }
        }
        else
        {
            picofs_printf("picofs: error: next iter unexpectedly returned a NULL pointer without an error return value\n");
            break;
        }
    }

    return 1;
}
