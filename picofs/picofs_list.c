/**
 * Copyright (c) 2025 NewmanIsTheStar
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
// #include <stdio.h>
// #include <stdlib.h>
#include <errno.h>
#include <limits.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <hardware/flash.h>
#include "picofs.h"
#include "FreeRTOS.h"
#include "semphr.h"



//prototypes
int picofs_print_trailer_info(FILE_TRAILER_T *trailer);


// external variables
extern PICOFS_FD_T custom_fds[FS_MAX_FILE_DESCRIPTORS];
#if FAKE_FLASH == 1
extern FILE_TEST_T test_filesystem[FS_TEST_ROWS];
#endif
extern FILE_STATUS_T picofs_files[FS_NUM_FID];
extern int tab_completion_sequence;
extern SemaphoreHandle_t picofs_mutex;

//static variables
FILE_STATUS_T list_files[FS_NUM_FID];

// /*!
//  * \brief get a list of file ids within a specified size range
//  * \param[in]   size_lo          minimum file size
//  * \param[in]   size_hi          maximum file size
//  * \param[out]   file_id_list    file id list
//  * \param[out]   file_size_list  file size list
//  * \param[out]   list_len        list length
//  * \return number of files found list of file_id and sizes
//  */
// uint8_t picofs_list_files_within_size_range(int size_lo, int size_hi, uint8_t *file_id_list, int *file_size_list, int list_len)
// {
//     int err = -1;
//     int i = 0;
//     int num_matching_files = 0;
//     uint8_t *p = NULL;
//     FILE_TRAILER_T *t = NULL;
//     bool found = false;
//     bool already_in_list = false;
    

//     // initialize lists
//     memset(file_id_list, FS_INVALID_FID, sizeof(uint8_t)*list_len);
//     memset(file_size_list, 0, sizeof(int)*list_len);

//     // scan backwards through flash
//     p = FS_END - 1 - sizeof(FILE_TRAILER_T);

//     // scan flash
//     while (((char *)p) >= FS_START)
//     {
//         t = (FILE_TRAILER_T *)p;

//         if ((strncmp(t->magic_number, "pfs", 4) == 0) &&
//             (t->picofs_version == FS_VERION))
//         {
//             // check range
//             if ((t->file_size >= size_lo) && (t->file_size < size_hi) && picofs_is_latest_file_sequence_from_flash(t->name, t->file_id, t->file_sequence))
//             {
//                 already_in_list = false;
//                 for(i=0; i<num_matching_files; i++)
//                 {
//                     if (t->file_id == file_id_list[i])
//                     {
//                         already_in_list = true;
//                         break;
//                     }
//                 }

//                 if (!already_in_list)
//                 {
//                     if (num_matching_files<list_len)
//                     {
//                         // add file to list 
//                         file_id_list[num_matching_files] = t->file_id;
//                         file_size_list[num_matching_files] = t->file_size;

//                         picofs_printf("file_id = %d file_size = %d file_name = %s\n", file_id_list[num_matching_files], file_size_list[num_matching_files], t->name);
//                         num_matching_files++;
//                     }
//                 }
//             }

//             p = p - t->file_size;  
//         }
//         else
//         {
//             p--;
//         }

//         if (num_matching_files >= list_len)
//         {
//             // list full so abort search
//             break;
//         }
//     }

//     return(num_matching_files);
// }

/*!
 * \brief Get a list of active file IDs and logical sizes within [size_lo, size_hi)
 * \param[in]   size_lo         Minimum logical file size (inclusive)
 * \param[in]   size_hi         Maximum logical file size (exclusive)
 * \param[out]  file_id_list    Output array of matching file IDs
 * \param[out]  file_size_list  Output array of matching logical file sizes
 * \param[in]   list_len        Maximum number of entries in output arrays
 * \return Number of matching files added to the lists
 */
uint8_t picofs_list_files_within_size_range(int size_lo, int size_hi, uint8_t *file_id_list, int *file_size_list, int list_len)
{
    int num_matching_files = 0;
    FILE_TRAILER_T *t = NULL;

    if (!file_id_list || !file_size_list || (list_len <= 0))
    {
        return 0;
    }

    // Initialize output lists
    memset(file_id_list, FS_INVALID_FID, sizeof(uint8_t) * (size_t)list_len);
    memset(file_size_list, 0, sizeof(int) * (size_t)list_len);

    if (size_hi <= size_lo)
    {
        return 0;
    }

    // Walk valid, CRC-verified, 4-byte-aligned trailers backwards through flash
    while (!picofs_iter_next_file(&t, false))
    {
        if (!t)
        {
            picofs_printf("picofs: error: next iter unexpectedly returned a NULL pointer without an error return value\n");
            break;
        }

        // Skip deleted tombstones
        if (t->file_status & STS_DELETED)
        {
            continue;
        }

        // Compute logical payload size (excluding 32B trailer and 0..3B tail padding)
        size_t overhead = sizeof(FILE_TRAILER_T) + PICOFS_GET_TAIL_PAD(t->file_status);
        int logical_size = (t->file_size >= overhead) ? (int)PICOFS_LOGICAL_DATA_LEN(t) : 0;

        if ((logical_size >= size_lo) && (logical_size < size_hi) &&
            picofs_is_latest_file_sequence_from_flash(t->name, t->file_id, t->file_sequence))
        {
            bool already_in_list = false;
            for (int i = 0; i < num_matching_files; i++)
            {
                if (t->file_id == file_id_list[i])
                {
                    already_in_list = true;
                    break;
                }
            }

            if (!already_in_list)
            {
                file_id_list[num_matching_files] = t->file_id;
                file_size_list[num_matching_files] = logical_size;

                picofs_printf("file_id = %d file_size = %d file_name = %s\n",
                              file_id_list[num_matching_files],
                              file_size_list[num_matching_files],
                              t->name);
                num_matching_files++;

                if (num_matching_files >= list_len)
                {
                    break;
                }
            }
        }
    }

    return (uint8_t)num_matching_files;
}


/*!
 * \brief iterator function to move to the next file in flash
 * \param[in]   current_file      pointer to current file or NULL to initiate new walk
 * 
 * \return 0 on success
 */
int picofs_ascending_size_compare(const void *a, const void *b)
{
    int size_a = 0;
    int size_b = 0;

    if (((FILE_STATUS_T *)a)->valid)
    {
        size_a = ((FILE_STATUS_T*)a)->trailer->file_size;
    }

    if (((FILE_STATUS_T *)b)->valid)
    {
        size_b = ((FILE_STATUS_T*)b)->trailer->file_size;
    }

    return (size_a - size_b);
}

/*!
 * \brief iterator function to move to the next file in flash
 * \param[in]   current_file      pointer to current file or NULL to initiate new walk
 * 
 * \return 0 on success
 */
int picofs_descending_size_compare(const void *a, const void *b)
{
    int size_a = 0;
    int size_b = 0;

    if (((FILE_STATUS_T *)a)->valid)
    {
        size_a = ((FILE_STATUS_T*)a)->trailer->file_size;
    }

    if (((FILE_STATUS_T *)b)->valid)
    {
        size_b = ((FILE_STATUS_T*)b)->trailer->file_size;
    }

    return (size_b - size_a);
}

/*!
 * \brief list files by size
 * 
 * \return 0 on success
 */
int picofs_list_files_by_size(void)
{
    int err = -1;
    int i;
    FILE_TRAILER_T *current = NULL;

    memset(list_files, 0, sizeof(list_files));

    while(!picofs_iter_next_file(&current, false))
    {
        if (current)
        {
            list_files[current->file_id].valid = true;

            if (!list_files[current->file_id].trailer || (current->file_sequence >= list_files[current->file_id].trailer->file_sequence)) 
            {
                list_files[current->file_id].trailer = current;
            }
        }
        else
        {
            picofs_printf("picofs: error: next iter unexpectedly returned a NULL pointer without an error return value\n");
            break;
        }
    }

    qsort(list_files, NUM_ROWS(list_files), sizeof(FILE_STATUS_T), picofs_ascending_size_compare);

    picofs_printf("LIST sorted by size\n");

    for (i=0; i<FS_NUM_FID; i++)
    {
        if (list_files[i].valid)
        {
            picofs_printf("%08d\t%d\t%d\t%s\n", list_files[i].trailer->file_size, list_files[i].trailer->file_id, list_files[i].trailer->file_sequence, list_files[i].trailer->name);
        }
    }

    return(0);
}

/*!
 * \brief compare file names
 * \param[in]   a      pointer to data structure to compare
 * \param[in]   b      pointer to data structure to compare 
 * \return 0 on success
 */
int picofs_metrics_name_compare(const void *a, const void *b)
{
    char *name_a = "";
    char *name_b = "";

    if (((FILE_STATUS_T *)a)->valid)
    {
        name_a = ((FILE_STATUS_T*)a)->trailer->name;
    }

    if (((FILE_STATUS_T *)b)->valid)
    {
        name_b = ((FILE_STATUS_T*)b)->trailer->name;
    }

    return (strcmp(name_a, name_b));
}

/*!
 * \brief Print a list of all files in the file system
 * 
 * \param[in]   filename     name to find
 * 
 * \param[out]  header       pointer to file header
 *  *     
 * \return 0 on success
 */
int picofs_list_all_files_from_flash(char *filter, bool ignore_crc)
{
    int i;
    FILE_TRAILER_T *current = NULL;
    int num_files = 0;
    int size_files = 0;
    int size_files_plus_remnants = 0;  // remnants include deleted files and old versions of files that are no longer visible but are taking up space in flash
    uint32_t calculated_crc = 0;
    bool heading_printed = false;
    int first_sector = 0;
    int last_sector = 0;


    if (!ignore_crc) // well ordered list  -- will miss files if corrupted or partially deleted files are present
    {
        memset(list_files, 0, sizeof(list_files));

        while(!picofs_iter_next_file(&current, ignore_crc))
        {
            if (current)
            {
                list_files[current->file_id].valid = true;
                num_files++;
                size_files_plus_remnants += current->file_size;

                if (!list_files[current->file_id].trailer ||
                    (current->file_sequence >= list_files[current->file_id].trailer->file_sequence))

                {
                    list_files[current->file_id].trailer = current;
                }
            }
            else
            {
                picofs_printf("picofs: error: next iter unexpectedly returned a NULL pointer without an error return value\n");
                break;
            }
        }

        qsort(list_files, NUM_ROWS(list_files), sizeof(FILE_STATUS_T), picofs_metrics_name_compare);

        if (!heading_printed)
        {
            picofs_printf("Size\t\tFID\tSEQ\tCRC calc\tCRC file\tName\n");
            heading_printed = true;
        }  

        for (i=0; i<FS_NUM_FID; i++)
        {
            if (list_files[i].valid && list_files[i].trailer && !(list_files[i].trailer->file_status & STS_DELETED))
            {
                if ((!filter) || (filter[0] == 0) || picofs_wildcard_match(filter, list_files[i].trailer->name))
                {
                    // calculate crc
                    calculated_crc = picofs_calculate_crc32(((const uint8_t *)(list_files[i].trailer)) + sizeof(FILE_TRAILER_T) - list_files[i].trailer->file_size, list_files[i].trailer->file_size - sizeof(FILE_TRAILER_T));
                    picofs_printf("%08d\t%d\t%d\t%08x\t%08x\t%-16s%s\n", PICOFS_LOGICAL_DATA_LEN(list_files[i].trailer)/*list_files[i].trailer->file_size*/, list_files[i].trailer->file_id, list_files[i].trailer->file_sequence, calculated_crc, list_files[i].trailer->crc, list_files[i].trailer->name, calculated_crc == list_files[i].trailer->crc?"":"*");

                    size_files += PICOFS_LOGICAL_DATA_LEN(list_files[i].trailer)/*list_files[i].trailer->file_size*/;
                }
            }
        }

        picofs_printf("\nTotal size    %08d\n", size_files);
        picofs_printf("Remnants size %08d\n", size_files_plus_remnants - size_files);
    }
    else  // display raw file remnants -- cannot assume self consistency as CRCs are being ignored!
    {
        while(!picofs_iter_next_file(&current, ignore_crc))
        {
            if (current)
            {
                if (!heading_printed)
                {
                    picofs_printf("Size\t\tFID\tSEQ\tCRC calc\tCRC file\tName\t\t\tSectors\n");
                    heading_printed = true;
                }    

                if ((!filter) || (filter[0] == 0) || picofs_wildcard_match(filter, current->name))
                {
                    // compute first and last page
                    first_sector = (((char *)current + sizeof(FILE_TRAILER_T) - current->file_size) - FS_START)/FS_SECTOR_SIZE;
                    last_sector = (((char *)current + sizeof(FILE_TRAILER_T) - 1) - FS_START) / FS_SECTOR_SIZE;


                    // calculate crc
                    calculated_crc = picofs_calculate_crc32(((const uint8_t *)current + sizeof(FILE_TRAILER_T) - current->file_size), current->file_size - sizeof(FILE_TRAILER_T));
                    picofs_printf("%08d\t%d\t%d\t%08x\t%08x\t%-16s%s%s\t[%d,%d]\n", PICOFS_LOGICAL_DATA_LEN(current)/*current->file_size*/, current->file_id, current->file_sequence, calculated_crc, current->crc, current->name, calculated_crc == current->crc?"":" *", (current->file_status & STS_DELETED)?"^":"", first_sector, last_sector);

                    num_files++;
                }
            }
            else
            {
                picofs_printf("picofs: error: next iter unexpectedly returned a NULL pointer without an error return value\n");
                break;
            }
        }
    }

    return(0);
}

/*!
 * \brief Print a list of all files in the file system cache
 * 
 * \param[in]   filename     name to find
 * 
 * \param[out]  header       pointer to file header
 *  *     
 * \return 0 on success
 */
int picofs_list_all_files_from_cache(char *filter)
{
    int err = -1;
    int i;
    bool heading = false;
    int size_files = 0;
    int first_sector = 0;
    int last_sector = 0;


    memcpy(list_files, picofs_files, sizeof(list_files));

    qsort(list_files, NUM_ROWS(list_files), sizeof(FILE_STATUS_T), picofs_metrics_name_compare);

    for (i=0; i<FS_NUM_FID; i++)
    {
        if (list_files[i].valid && !(list_files[i].trailer->file_status & STS_DELETED))
        {
            if (!heading)
            {
                picofs_printf("Size\t\tFID\tSEQ\tCRC     \tName\t\t\tSectors\n");
                heading = true;
            }
            
            if ((!filter) || (filter[0] == 0) || picofs_wildcard_match(filter, list_files[i].trailer->name))
            {
                // compute first and last page
                first_sector = (((char *)list_files[i].trailer + sizeof(FILE_TRAILER_T) - list_files[i].trailer->file_size) - FS_START)/FS_SECTOR_SIZE;
                last_sector =  (((char *)list_files[i].trailer + sizeof(FILE_TRAILER_T)) - FS_START)/FS_SECTOR_SIZE;

                picofs_printf("%8d\t%3d\t%3d\t%8x\t%-16s\t[%d,%d]\n", list_files[i].trailer->file_size - sizeof(FILE_TRAILER_T), list_files[i].trailer->file_id, list_files[i].trailer->file_sequence, list_files[i].trailer->crc, list_files[i].trailer->name, first_sector, last_sector);
                size_files += list_files[i].trailer->file_size;
            }           
        }
    }

    picofs_printf("\n%8d bytes\n", size_files);

    return(0);
}

/*!
 * \brief generate filename tab completion list
 * 
 * \param[in]   filename     name to find
 * 
 * \param[out]  header       pointer to file header
 *  *     
 * \return 0 on success
 */
int picofs_generate_tab_completion_file_list(char *buffer, int len)
{
    int err = -1;
    int i;
    char version[16];

    STRNCAT(buffer, "{\"v\": ", len);
    sprintf(version, "%d", tab_completion_sequence);
    STRNCAT(buffer, version, len);
    STRNCAT(buffer, ", \"words\": ", len);
    STRNCAT(buffer, "[", len);
    STRNCAT(buffer, "\"help\",", len);
    STRNCAT(buffer, "\"ip\",", len);
    STRNCAT(buffer, "\"ls\",", len);
    STRNCAT(buffer, "\"cat\",", len);
    STRNCAT(buffer, "\"uptime\",", len);
    STRNCAT(buffer, "\"date\",", len);
    STRNCAT(buffer, "\"hd\",", len);
    STRNCAT(buffer, "\"rm\",", len);  
    STRNCAT(buffer, "\"mv\",", len);  
    STRNCAT(buffer, "\"cp\",", len);  
    STRNCAT(buffer, "\"defrag\",", len);   
    STRNCAT(buffer, "\"cleanup\",", len); 
    STRNCAT(buffer, "\"run\",", len);     
    STRNCAT(buffer, "\"edit\",", len);                                               
    STRNCAT(buffer, "\"df\"", len);   // <====  no tailing comma on last item before file list!

    for (i=0; i<FS_NUM_FID; i++)
    {
        if (picofs_files[i].valid && !(picofs_files[i].trailer->file_status & STS_DELETED))
        {
            STRNCAT(buffer, ", \"", len);
            STRNCAT(buffer, picofs_files[i].trailer->name, len);
            STRNCAT(buffer, "\"", len);
        }
    }
    STRNCAT(buffer, "]}\n", len);

    //picofs_printf("%s\n", buffer);

    return(0);
}

// /*!
//  * \brief size of application data within file
//  * 
//  * \param[in]   filename     name to find
//  * 
//  *  
//  * \return 0 on success
//  */
// int picofs_get_file_size(char *filename)
// {
//     int i;
//     int size_files = 0;


//     memcpy(list_files, picofs_files, sizeof(list_files));

//     for (i=0; i<FS_NUM_FID; i++)
//     {
//         if (list_files[i].valid && list_files[i].trailer && !(list_files[i].trailer->file_status & STS_DELETED) && (strcasecmp(filename, list_files[i].trailer->name) == 0))
//         {
//             // size_files = list_files[i].trailer->file_size - sizeof(FILE_TRAILER_T);
//             size_files = PICOFS_LOGICAL_DATA_LEN(list_files[i].trailer);
//             break;
//         }
//     }

//     return(size_files);
// }
/*!
 * \brief Get logical application data size of a file in flash
 * 
 * \param[in]   filename   Name of file to query (also supports "FID:<id>[:<seq>]")
 * \return Logical data size in bytes (>= 0) on success, or -1 if file is not found or invalid
 */
int picofs_get_file_size(const char *filename)
{
    FILE_TRAILER_T *trailer = NULL;

    if (!filename || (filename[0] == '\0'))
    {
        return -1;
    }

    if ((picofs_find_file(filename, FS_INVALID_FID, &trailer) != 0) || !trailer)
    {
        return -1;
    }

    size_t overhead = sizeof(FILE_TRAILER_T) + PICOFS_GET_TAIL_PAD(trailer->file_status);
    if (trailer->file_size < overhead)
    {
        return -1;
    }

    size_t logical_len = PICOFS_LOGICAL_DATA_LEN(trailer);
    if (logical_len > (size_t)INT_MAX)
    {
        return -1;
    }

    return (int)logical_len;
}


// /*!
//  * \brief size of application data within file
//  * 
//  * \param[in]   filename     name to find
//  * 
//  *  
//  * \return size of open file or -1 on error
//  */
// int picofs_get_file_size_from_fd(int fd)
// {
//     int size_files = -1;

//     if (custom_fds[fd].in_use)
//     {
//         size_files =  custom_fds[fd].data_len;
//     }

//     return(size_files);
// }

/*!
 * \brief Return logical application data size for an open file descriptor
 * 
 * \param[in]   fd   Internal file descriptor index (0 .. FS_MAX_FILE_DESCRIPTORS - 1)
 * \return Logical size in bytes on success, or -1 if fd is invalid/closed
 */
int picofs_get_file_size_from_fd(int fd)
{
    if ((fd < 0) || (fd >= FS_MAX_FILE_DESCRIPTORS) || !custom_fds[fd].in_use)
    {
        return -1;
    }

    if (custom_fds[fd].data_len > (size_t)INT_MAX)
    {
        return -1;
    }

    return (int)custom_fds[fd].data_len;
}


/*!
 * \brief Print file info from trailer
 * 
 * \param[in]   filename     name to find
 * 
 *  *     
 * \return 0 on success
 */
int picofs_print_trailer_info(FILE_TRAILER_T *trailer)
{
    picofs_printf("File Name       = %s\n", trailer->name);    
    picofs_printf("File Identifier = %d\n", trailer->file_id);
    picofs_printf("Sequence number = %d\n", trailer->file_sequence);
    picofs_printf("Status          = %08b\n", trailer->file_status);
    picofs_printf("     Deleted    = %s\n", (trailer->file_status & STS_DELETED)?"yes":"no");
    picofs_printf("     Executable = %s\n", (trailer->file_status & STS_EXECUTABLE)?"yes":"no");
    picofs_printf("  Padding Bytes = %d\n", PICOFS_GET_TAIL_PAD((trailer)->file_status));        
    picofs_printf("File Length     = %d\n", PICOFS_LOGICAL_DATA_LEN(trailer));
    picofs_printf("Size in flash   = %d\n", trailer->file_size);    
    picofs_printf("CRC             = %08x\n", trailer->crc);
    picofs_printf("Flash address   = %p\n", (char *)trailer + sizeof(FILE_TRAILER_T) - trailer->file_size);
    picofs_printf("Flash offset    = %p\n", (char *)trailer + sizeof(FILE_TRAILER_T) - trailer->file_size - FS_BASE);  
    picofs_printf("Trailer address = %p\n", (char *)trailer);   

    return(0);
}

/*!
 * \brief Print details about a file
 * 
 * \param[in]   filename     name to find
 * 
 *  *     
 * \return 0 on success
 */
int picofs_stat(char *filename)
{
    int err = -1;
    int i;
    FILE_TRAILER_T *trailer = NULL;

    // check for exact match
    if (!picofs_find_file(filename, FS_INVALID_FID, &trailer) && trailer)
    {
        picofs_print_trailer_info(trailer);
    }
    else // scan for pattern match
    {
        for (i=0; i<FS_NUM_FID; i++)
        {
            if (picofs_files[i].valid && !(picofs_files[i].trailer->file_status & STS_DELETED))
            {                
                if ((!filename) || (filename[0] == 0) || picofs_wildcard_match(filename, picofs_files[i].trailer->name))
                {
                    picofs_print_trailer_info(picofs_files[i].trailer);
                    picofs_printf("\n");                  
                }           
            }
        }        
    }

    return(0);
}


// /*!
//  * \brief Print details about a file
//  * 
//  * \param[in]   filename     name to find
//  * 
//  *  *     
//  * \return 0 on success
//  */
// int picofs_fstat(char *filename)
// {
//     int err = -1;
//     int i;
//     FILE_TRAILER_T *trailer = NULL;

//     // check for exact match
//     if (!picofs_find_file(filename, FS_INVALID_FID, &trailer) && trailer)
//     {
//         picofs_print_trailer_info(trailer);
//     }
//     else // scan for pattern match
//     {
//         for (i=0; i<FS_NUM_FID; i++)
//         {
//             if (picofs_files[i].valid && !(picofs_files[i].trailer->file_status & STS_DELETED))
//             {                
//                 if ((!filename) || (filename[0] == 0) || picofs_wildcard_match(filename, picofs_files[i].trailer->name))
//                 {
//                     picofs_print_trailer_info(picofs_files[i].trailer);
//                     picofs_printf("\n");                  
//                 }           
//             }
//         }        
//     }

//     return(0);
// }
/*!
 * \brief Print details about a file (supports exact name, "FID:<id>[:<seq>]", or wildcard pattern)
 * 
 * \param[in]   filename   Name/pattern to find, or NULL/empty to print all active files
 * \return 0 if at least one file matched (or listing all files), -1 if not found
 */
int picofs_fstat(const char *filename)
{
    int matches = 0;
    FILE_TRAILER_T *trailer = NULL;
    bool list_all = (!filename) || (filename[0] == '\0');

    if (xSemaphoreTake(picofs_mutex, pdMS_TO_TICKS(1000)) != pdTRUE)
    {
        errno = EBUSY;
        return -1;
    }

    // Check for exact match (or direct "FID:..." lookup)
    if (!list_all && (picofs_find_file(filename, FS_INVALID_FID, &trailer) == 0) && trailer)
    {
        picofs_print_trailer_info(trailer);
        matches++;
    }
    else
    {
        // Scan for wildcard pattern match (or print all active files when list_all is true)
        for (int i = 0; i < FS_NUM_FID; i++)
        {
            if (picofs_files[i].valid &&
                picofs_files[i].trailer &&
                !(picofs_files[i].trailer->file_status & STS_DELETED))
            {
                if (list_all || picofs_wildcard_match(filename, picofs_files[i].trailer->name))
                {
                    picofs_print_trailer_info(picofs_files[i].trailer);
                    picofs_printf("\n");
                    matches++;
                }
            }
        }
    }

    xSemaphoreGive(picofs_mutex);

    if (!list_all && (matches == 0))
    {
        errno = ENOENT;
        return -1;
    }

    return 0;
}




// bool picofs_wildcard_match(const char *pattern, const char *str) 
// {
//     // Base case: both reach the end of the string
//     if (*pattern == '\0' && *str == '\0') return true;

//     // If pattern has '*', it can match 0 or more characters
//     if (*pattern == '*') 
//     {
//         // Skip consecutive asterisks
//         while (*(pattern + 1) == '*') pattern++;
        
//         // Try matching the rest of the pattern with current/subsequent str positions
//         while (*str != '\0') 
//         {
//             if (picofs_wildcard_match(pattern + 1, str)) return true;
//             str++;
//         }
//         return picofs_wildcard_match(pattern + 1, str);
//     }

//     // Match single character '?' or exact character match
//     if (*pattern == '?' && *str != '\0') 
//     {
//         return picofs_wildcard_match(pattern + 1, str + 1);
//     }
    
//     if (*pattern == *str) 
//     {
//         return picofs_wildcard_match(pattern + 1, str + 1);
//     }

//     return false;
// }

bool picofs_wildcard_match(const char *pattern, const char *str) 
{
    const char *p_track = pattern;
    const char *s_track = str;
    const char *p_star  = NULL;
    const char *s_star  = NULL;

    while (*s_track != '\0') 
    {
        if (*p_track == *s_track || *p_track == '?') 
        {
            // Case 1: Exact match or single-character wildcard '?'
            p_track++;
            s_track++;
        }
        else if (*p_track == '*') 
        {
            // Case 2: Multi-character wildcard '*' encountered
            p_star = p_track; // Track the location of the '*'
            s_star = s_track; // Track where the string was when we hit the '*'
            p_track++;        // Move pattern past the '*'
        }
        else if (p_star != NULL) 
        {
            // Case 3: Mismatch, but we have a previous '*' fallback
            p_track = p_star + 1; // Backtrack pattern to just after the '*'
            s_star++;             // Advance string fallback position
            s_track = s_star;     // Reset current string pointer
        }
        else 
        {
            // Case 4: Mismatch and no previous '*' to fall back on
            return false;
        }
    }

    // Eat up any trailing asterisks in the pattern
    while (*p_track == '*') 
    {
        p_track++;
    }

    // If we consumed the entire pattern, it's a match
    return (*p_track == '\0');
}
