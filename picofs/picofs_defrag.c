/**
 * Copyright (c) 2025 NewmanIsTheStar
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include "FreeRTOS.h"
#include "semphr.h"
#include "picofs.h"

//prototypes

// external variables
extern PICOFS_FD_T custom_fds[FS_MAX_FILE_DESCRIPTORS];
extern SemaphoreHandle_t picofs_mutex;
#if FAKE_FLASH == 1
extern FILE_TEST_T test_filesystem[FS_TEST_ROWS];
#endif

//static variables
FILE_STATUS_T consoldation_files[FS_NUM_FID]; 


// /*!
//  * \brief consolidate all files in the file system into a sequential block
//  * 
//  * \param[in]   filename     name to find
//  * 
//  * \param[out]  header       pointer to file header
//  *  *     
//  * \return 0 on success
//  */
// int picofs_consolidate_all_files_in_flash(void)
// {
//     int err = -1;
//     int i,j;
//     FILE_TRAILER_T *current = NULL;
//     int size_files = 0;
//     uint8_t *consolidation_area = NULL;
//     size_t consolidation_area_size = 0;
//     int total_written = 0;
//     FILE_TRAILER_T modified_trailer;

//     if (xSemaphoreTake(picofs_mutex, pdMS_TO_TICKS(1000)) == pdTRUE)
//     {
//         memset(consoldation_files, 0, sizeof(consoldation_files));

//         // create list of the latest version of each file including deletions
//         while(!picofs_iter_next_file(&current, false))
//         {
//             if (current)
//             {
//                 if ((!(current->file_status & STS_EXECUTABLE)) &&         
//                     (!picofs_file_in_use(current, FS_INVALID_FILE_DESCRIPTOR)))
//                 {
//                     consoldation_files[current->file_id].valid = true;

//                     if (current->file_sequence >= consoldation_files[current->file_id].trailer->file_sequence) 
//                     {
//                         consoldation_files[current->file_id].trailer = current;
//                     }
//                 }
//             }
//             else
//             {
//                 picofs_printf("picofs: error: next iter unexpectedly returned a NULL pointer without an error return value\n");
//                 break;
//             }
//         }

//         // purge deleted files at risk of rollover and compute space required for consolidated files
//         for (i=0; i<FS_NUM_FID; i++)
//         {
//             if (consoldation_files[i].valid)
//             {
//                 // check for deleted file that is running out of sequence numbers
//                 if ((consoldation_files[i].trailer->file_status & STS_DELETED) && (consoldation_files[i].trailer->file_sequence > (FS_MAX_SEQ-2)))
//                 {
//                     // remove this deleted file from consolidation list
//                     consoldation_files[i].valid = false;
//                 }
//                 else
//                 {
//                     size_files += consoldation_files[i].trailer->file_size;
//                 }                
//             }
//         }

//         // find free flash to store the consolidated files
//         picofs_find_contiguous_free_area(size_files, &consolidation_area, &consolidation_area_size, PFS_ALIGN_SECTOR);

//         if (!consolidation_area)
//         {
//             picofs_printf("picofs: attempt to free up space by erasing obsolete blocks\n");
//             picofs_purge_file_system(true);

//             if (picofs_find_contiguous_free_area(size_files, &consolidation_area, &consolidation_area_size, PFS_ALIGN_SECTOR))
//             {
//                 picofs_printf("After erasure, we still have insufficent space to consolidate.  --DEFRAG ABORTED--\n"); 
//                 consolidation_area = NULL;

//                 //TODO: try asking for less space and try packing files in reverse order (smallest first) or dropping large files
//             }
//         }

//         // sort list by size
//         qsort(consoldation_files, NUM_ROWS(consoldation_files), sizeof(FILE_STATUS_T), picofs_descending_size_compare);

//         total_written = 0;

//         if (consolidation_area)
//         {
//             for(i=0; i<FS_NUM_FID; i++)
//             {
//                 if (consoldation_files[i].valid && consoldation_files[i].trailer)
//                 {             
//                     // append file data and exclude trailer
//                     picofs_append_to_flash(consolidation_area, size_files, (char *)consoldation_files[i].trailer + sizeof(FILE_TRAILER_T) - consoldation_files[i].trailer->file_size, consoldation_files[i].trailer->file_size - sizeof(FILE_TRAILER_T));
                    
//                     // make local copy of trailer and increment sequence
//                     memcpy(&modified_trailer, consoldation_files[i].trailer, sizeof(FILE_TRAILER_T));
//                     picofs_increment_sequence(&modified_trailer);

//                     // append modified trailer
//                     picofs_append_to_flash(consolidation_area, size_files, (char *)&modified_trailer, sizeof(FILE_TRAILER_T));
                    
//                     total_written += consoldation_files[i].trailer->file_size;
//                     picofs_printf("picofs: consolidated file: %d bytes\t\t%s\n", consoldation_files[i].trailer->file_size, consoldation_files[i].trailer->name);

//                     // check for FID rollover
//                     if (modified_trailer.file_id != consoldation_files[i].trailer->file_id)
//                     {
//                         // roll over occured so need to delete old FID if space permits
//                         if (consolidation_area_size > (size_files + sizeof(FILE_TRAILER_T)))
//                         {
//                             size_files += sizeof(FILE_TRAILER_T);

//                             // create empty file indicating the deletion of old fid
//                             modified_trailer.file_id = consoldation_files[i].trailer->file_id;
//                             modified_trailer.file_sequence = FS_MAX_SEQ;               // last sequence
//                             modified_trailer.file_status |= STS_DELETED;               // mark for deletion
//                             modified_trailer.file_size = sizeof(FILE_TRAILER_T);       // empty file
//                             modified_trailer.crc = 0;                                  // CRC of an empty file is zero  

//                             picofs_append_to_flash(consolidation_area, size_files, (char *)&modified_trailer, sizeof(FILE_TRAILER_T));
        
//                             total_written += sizeof(FILE_TRAILER_T);    
                            
//                             picofs_printf("Rollover: deleted inline name = %s FID = %d\n", modified_trailer.name, modified_trailer.file_sequence);
//                         }
//                         else
//                         {
//                             consoldation_files[i].pending_deletion = true;
//                         }
//                     }
//                 }

//                 if(total_written >= size_files/*consolidation_area_size*/)  // TODO: use consolidation_area_size for all appends and this test 
//                 {
//                     picofs_printf("picofs: consolidate: reached total consolidated size of %d bytes @ FID %d\n", size_files, consoldation_files[i].trailer->file_id);

//                     for(j=i+1; j<FS_NUM_FID; j++)
//                     {
//                         if (consoldation_files[j].valid && consoldation_files[j].trailer)
//                         {
//                             picofs_printf("picofs: NOT consolidating: %s\n", consoldation_files[j].trailer->name);
//                         }
//                     }
//                     break;
//                 }
//             }

//             // flush the last page to flash
//             picofs_append_to_flash(NULL, 0, NULL, 0);

//             // find and delete all duplicates created by rollovers that could not be handled during consolidation
//             // note: since we sorted the array i is no longer equivalent to fid
//             for (i=0; i<FS_NUM_FID; i++)
//             {        
//                 if ((consoldation_files[i].valid) && (consoldation_files[i].trailer) && (consoldation_files[i].pending_deletion))
//                 {
//                     picofs_unlink(consoldation_files[i].trailer->name, consoldation_files[i].trailer->file_id);
//                     consoldation_files[i].pending_deletion = false;
//                     picofs_printf("picofs: cleanup after FID rollover of %s\n", consoldation_files[i].trailer->name); 
//                 }
//             }
//         }

//         picofs_printf("picofs: consolidation completed consolidated size is %d bytes (out of %d bytes)\n", total_written, size_files);

//         if (total_written == size_files)
//         {
//             err = 0;
//         }

//         picofs_refresh_files();

//         xSemaphoreGive(picofs_mutex);
//     }
    
//     return(err);
// }
int picofs_consolidate_all_files_in_flash(void)
{
    int err = -1;
    int i, j;
    FILE_TRAILER_T *current = NULL;
    int size_files = 0;
    uint8_t *consolidation_area = NULL;
    size_t consolidation_area_size = 0;
    int total_written = 0;
    FILE_TRAILER_T modified_trailer;
    const uint8_t pad_bytes[4] = {0xFF, 0xFF, 0xFF, 0xFF};

    if (xSemaphoreTake(picofs_mutex, pdMS_TO_TICKS(1000)) == pdTRUE)
    {
        memset(consoldation_files, 0, sizeof(consoldation_files));

        // create list of the latest version of each file including deletions
        while(!picofs_iter_next_file(&current, false))
        {
            if (current)
            {
                if ((!(current->file_status & STS_EXECUTABLE)) &&         
                    (!picofs_file_in_use(current, FS_INVALID_FILE_DESCRIPTOR)))
                {
                    consoldation_files[current->file_id].valid = true;

                    // Guard against NULL trailer on first occurrence of this file_id
                    if (!consoldation_files[current->file_id].trailer ||
                        (current->file_sequence >= consoldation_files[current->file_id].trailer->file_sequence)) 
                    {
                        consoldation_files[current->file_id].trailer = current;
                    }
                }
            }
            else
            {
                picofs_printf("picofs: error: next iter unexpectedly returned a NULL pointer without an error return value\n");
                break;
            }
        }

        // purge deleted files at risk of rollover and compute space required for consolidated files
        for (i = 0; i < FS_NUM_FID; i++)
        {
            if (consoldation_files[i].valid)
            {
                // check for deleted file that is running out of sequence numbers
                if ((consoldation_files[i].trailer->file_status & STS_DELETED) && (consoldation_files[i].trailer->file_sequence > (FS_MAX_SEQ - 2)))
                {
                    // remove this deleted file from consolidation list
                    consoldation_files[i].valid = false;
                }
                else
                {
                    // Round each file's reservation up to a 4-byte multiple so worst-case padding fits
                    size_files += (consoldation_files[i].trailer->file_size + 3) & ~3;
                }                
            }
        }

        // find free flash to store the consolidated files
        picofs_find_contiguous_free_area(size_files, &consolidation_area, &consolidation_area_size, PFS_ALIGN_SECTOR);

        if (!consolidation_area)
        {
            picofs_printf("picofs: attempt to free up space by erasing obsolete blocks\n");
            picofs_purge_file_system(true);

            if (picofs_find_contiguous_free_area(size_files, &consolidation_area, &consolidation_area_size, PFS_ALIGN_SECTOR))
            {
                picofs_printf("After erasure, we still have insufficent space to consolidate.  --DEFRAG ABORTED--\n"); 
                consolidation_area = NULL;
            }
        }

        // sort list by size
        qsort(consoldation_files, NUM_ROWS(consoldation_files), sizeof(FILE_STATUS_T), picofs_descending_size_compare);

        // Recompute exact size_files after qsort so total_written == size_files holds accurately
        size_files = 0;
        for (i = 0; i < FS_NUM_FID; i++)
        {
            if (consoldation_files[i].valid && consoldation_files[i].trailer)
            {
                uint32_t end_misalign = (size_files + consoldation_files[i].trailer->file_size) & 3u;
                uint32_t pad = end_misalign ? (4u - end_misalign) : 0u;
                size_files += pad + consoldation_files[i].trailer->file_size;
            }
        }

        total_written = 0;

        if (consolidation_area)
        {
            for (i = 0; i < FS_NUM_FID; i++)
            {
                if (consoldation_files[i].valid && consoldation_files[i].trailer)
                {
                    // Insert 0..3 bytes of 0xFF padding BEFORE the file so (total_written + file_size)
                    // lands on a 4-byte boundary, guaranteeing FILE_TRAILER_T is 4-byte aligned.
                    uint32_t end_misalign = (total_written + consoldation_files[i].trailer->file_size) & 3u;
                    if (end_misalign != 0)
                    {
                        uint32_t pad = 4u - end_misalign;
                        picofs_append_to_flash(consolidation_area, size_files, (char *)pad_bytes, pad);
                        total_written += pad;
                    }

                    // append file data and exclude trailer
                    picofs_append_to_flash(consolidation_area, size_files, (char *)consoldation_files[i].trailer + sizeof(FILE_TRAILER_T) - consoldation_files[i].trailer->file_size, consoldation_files[i].trailer->file_size - sizeof(FILE_TRAILER_T));
                    
                    // make local copy of trailer and increment sequence
                    memcpy(&modified_trailer, consoldation_files[i].trailer, sizeof(FILE_TRAILER_T));
                    picofs_increment_sequence(&modified_trailer);

                    // append modified trailer
                    picofs_append_to_flash(consolidation_area, size_files, (char *)&modified_trailer, sizeof(FILE_TRAILER_T));
                    
                    total_written += consoldation_files[i].trailer->file_size;
                    picofs_printf("picofs: consolidated file: %d bytes\t\t%s\n", consoldation_files[i].trailer->file_size, consoldation_files[i].trailer->name);

                    // check for FID rollover
                    if (modified_trailer.file_id != consoldation_files[i].trailer->file_id)
                    {
                        // Note: total_written is already 4-byte aligned here, and sizeof(FILE_TRAILER_T) is 32 bytes,
                        // so appending this deletion trailer automatically stays 4-byte aligned!
                        if (consolidation_area_size > (size_files + sizeof(FILE_TRAILER_T)))
                        {
                            size_files += sizeof(FILE_TRAILER_T);

                            modified_trailer.file_id = consoldation_files[i].trailer->file_id;
                            modified_trailer.file_sequence = FS_MAX_SEQ;
                            modified_trailer.file_status |= STS_DELETED;
                            modified_trailer.file_size = sizeof(FILE_TRAILER_T);
                            modified_trailer.crc = 0;

                            picofs_append_to_flash(consolidation_area, size_files, (char *)&modified_trailer, sizeof(FILE_TRAILER_T));
                            total_written += sizeof(FILE_TRAILER_T);    
                            
                            picofs_printf("Rollover: deleted inline name = %s FID = %d\n", modified_trailer.name, modified_trailer.file_sequence);
                        }
                        else
                        {
                            consoldation_files[i].pending_deletion = true;
                        }
                    }
                }

                if (total_written >= size_files)
                {
                    picofs_printf("picofs: consolidate: reached total consolidated size of %d bytes @ FID %d\n", size_files, consoldation_files[i].trailer->file_id);

                    for (j = i + 1; j < FS_NUM_FID; j++)
                    {
                        if (consoldation_files[j].valid && consoldation_files[j].trailer)
                        {
                            picofs_printf("picofs: NOT consolidating: %s\n", consoldation_files[j].trailer->name);
                        }
                    }
                    break;
                }
            }

            // flush the last page to flash
            picofs_append_to_flash(NULL, 0, NULL, 0);

            for (i = 0; i < FS_NUM_FID; i++)
            {        
                if ((consoldation_files[i].valid) && (consoldation_files[i].trailer) && (consoldation_files[i].pending_deletion))
                {
                    picofs_unlink(consoldation_files[i].trailer->name, consoldation_files[i].trailer->file_id);
                    consoldation_files[i].pending_deletion = false;
                    picofs_printf("picofs: cleanup after FID rollover of %s\n", consoldation_files[i].trailer->name); 
                }
            }
        }

        picofs_printf("picofs: consolidation completed consolidated size is %d bytes (out of %d bytes)\n", total_written, size_files);

        if (total_written == size_files)
        {
            err = 0;
        }

        picofs_refresh_files();

        xSemaphoreGive(picofs_mutex);
    }
    
    return(err);
}

int picofs_append_to_flash(char *dst, size_t dst_len, char *src, size_t src_len)
{
    static char *current_destination = NULL;
    static char page_buffer[256];
    static int page_index = 0;
    static size_t total_bytes = 0;
    int src_index = 0;


    if (dst && (((int)(dst - FS_START))%256))
    {
        picofs_printf("MASSIVE ERROR! Consolidaton area is not page aligned %p\n", dst);
    }


    if (dst && (dst != current_destination))
    {
        // start new consolidation
        page_index = 0;
        total_bytes = 0;
        current_destination = dst;

        // accumulate and write flash once page ready
        for (src_index = 0; src_index < src_len; src_index++)
        {
            page_buffer[page_index] = src[src_index];

            if (++page_index == 256)
            {
                // program page
                picofs_flash_program(dst+total_bytes, page_buffer, 256); 
                page_index = 0;
                total_bytes += 256;               
            }
        }        
    }
    else if (dst && (dst == current_destination))
    {
        // accumulate and write flash once page ready
        for (src_index = 0; src_index < src_len; src_index++)
        {
            page_buffer[page_index] = src[src_index];

            if (++page_index == 256)
            {
                // program page
                picofs_flash_program(dst+total_bytes, page_buffer, 256);  
                page_index = 0;
                total_bytes += 256;               
            }
        }
    }
    else
    {
        if (current_destination)
        {
            // end of files -- flush remaining data to flash
            picofs_printf("flushing partially filled page with %d bytes of data\n", page_index);
            for (; page_index < 256; page_index++)
            {
                page_buffer[page_index] = FS_ERASED_CELL_VALUE;
            }

            // program page
            picofs_flash_program(current_destination+total_bytes, page_buffer, 256); 
            page_index = 0;
            total_bytes += 256; 
            current_destination = NULL;            
        }
    }


    return(0);
}

// /*!
//  * \brief consolidate as many files as possible to the given buffer
//  * 
//  * \param[in]   buffer       buffer to place output
//  * \param[out]  len          size of buffer
//  * \param[out]  exclude_fid  FID to exclude (use 255 to not exlude anything)  
//  * \return 0 on success
//  */
// int picofs_consolidate_files_to_buffer(char * buffer, int len, uint8_t exclude_fid)
// {
//     int err = -1;
//     int i;
//     FILE_TRAILER_T *current = NULL;
//     int size_files = 0;
//     uint8_t *consolidation_area = NULL;
//     int total_written = 0;

//     memset(consoldation_files, 0, sizeof(consoldation_files));
//     memset(buffer, FS_ERASED_CELL_VALUE, len); 

//     // create list of the latest version of each file including deletions
//     while(!picofs_iter_next_file(&current, false))
//     {
//         if (current)
//         {
//             if (!(current->file_status & STS_EXECUTABLE) &&
//                 (!picofs_file_in_use(current, FS_INVALID_FILE_DESCRIPTOR)))  
//             {
//                 consoldation_files[current->file_id].valid = true;

//                 if (current->file_sequence >= consoldation_files[current->file_id].trailer->file_sequence) 
//                 {
//                     consoldation_files[current->file_id].trailer = current;
//                 }
//             }
//         }
//         else
//         {
//             picofs_printf("picofs: error: next iter unexpectedly returned a NULL pointer without an error return value\n");
//             break;
//         }
//     }

//     // purge deleted files at risk of rollover and compute space required for consolidated files
//     for (i=0; i<FS_NUM_FID; i++)
//     {
//         if (consoldation_files[i].valid)
//         {
//             // check for deleted file that is running out of sequence numbers
//             if ((consoldation_files[i].trailer->file_status & STS_DELETED) && (consoldation_files[i].trailer->file_sequence > (FS_MAX_SEQ-2)))
//             {
//                 // remove this deleted file from consolidation list
//                 consoldation_files[i].valid = false;
//             }
//             else
//             {
//                 size_files += consoldation_files[i].trailer->file_size;
//             }               
//         }
//     }

//     // sort list by size
//     qsort(consoldation_files, NUM_ROWS(consoldation_files), sizeof(FILE_STATUS_T), picofs_descending_size_compare);

//     total_written = 0;
//     consolidation_area = buffer;

//     if (consolidation_area)
//     {
//         for(i=0; i<FS_NUM_FID; i++)
//         {
//             if ((consoldation_files[i].valid && consoldation_files[i].trailer) &&
//                 (consoldation_files[i].trailer->file_size < (len - total_written)) &&
//                 (consoldation_files[i].trailer->file_id != exclude_fid) &&
//                 (consoldation_files[i].trailer->file_sequence < (FS_MAX_SEQ-1)))
//             {
//                 // normal consolidation
//                 memcpy(consolidation_area + total_written, (char *)consoldation_files[i].trailer + sizeof(FILE_TRAILER_T) - consoldation_files[i].trailer->file_size, consoldation_files[i].trailer->file_size);
//                 picofs_increment_sequence((FILE_TRAILER_T *)(consolidation_area + total_written + consoldation_files[i].trailer->file_size - sizeof(FILE_TRAILER_T)));
//                 total_written += consoldation_files[i].trailer->file_size;
//             }
//             else if ((consoldation_files[i].valid && consoldation_files[i].trailer) &&
//                      ((consoldation_files[i].trailer->file_size + sizeof(FILE_TRAILER_T)) < (len - total_written)) &&
//                      (consoldation_files[i].trailer->file_id != exclude_fid) &&
//                      (consoldation_files[i].trailer->file_sequence == (FS_MAX_SEQ-1)))
//             {
//                 // special case: consolidation with FID rollover, requires extra space for a trailer marking file deletion 
//                 memcpy(consolidation_area + total_written, (char *)consoldation_files[i].trailer + sizeof(FILE_TRAILER_T) - consoldation_files[i].trailer->file_size, consoldation_files[i].trailer->file_size);
//                 if (!picofs_increment_sequence((FILE_TRAILER_T *)(consolidation_area + total_written + consoldation_files[i].trailer->file_size - sizeof(FILE_TRAILER_T))))
//                 {
//                     total_written += consoldation_files[i].trailer->file_size;
                    
//                     // append empty file marking the deletion of the old FID that had run out of sequence numbers
//                     memcpy(consolidation_area + total_written, (char *)consoldation_files[i].trailer, sizeof(FILE_TRAILER_T));
//                     ((FILE_TRAILER_T *)(consolidation_area + total_written))->file_status |= STS_DELETED;          // mark for deletion
//                     ((FILE_TRAILER_T *)(consolidation_area + total_written))->file_size = sizeof(FILE_TRAILER_T);  // empty file
//                     ((FILE_TRAILER_T *)(consolidation_area + total_written))->file_sequence = FS_MAX_SEQ;          // last sequence
//                     ((FILE_TRAILER_T *)(consolidation_area + total_written))->crc = 0;                             // CRC of an empty file is zero
//                     total_written += sizeof(FILE_TRAILER_T);
//                 }
//             }            

//             if(total_written >= len)
//             {
//                 break;
//             }
//         }
//     }

//     return(0);
// }

int picofs_consolidate_files_to_buffer(char * buffer, int len, uint8_t exclude_fid)
{
    int err = -1;
    int i;
    FILE_TRAILER_T *current = NULL;
    int size_files = 0;
    uint8_t *consolidation_area = NULL;
    int total_written = 0;

    memset(consoldation_files, 0, sizeof(consoldation_files));
    memset(buffer, FS_ERASED_CELL_VALUE, len); 

    // create list of the latest version of each file including deletions
    while(!picofs_iter_next_file(&current, false))
    {
        if (current)
        {
            if (!(current->file_status & STS_EXECUTABLE) &&
                (!picofs_file_in_use(current, FS_INVALID_FILE_DESCRIPTOR)))  
            {
                consoldation_files[current->file_id].valid = true;

                // Guard against NULL trailer on first occurrence of this file_id
                if (!consoldation_files[current->file_id].trailer ||
                    (current->file_sequence >= consoldation_files[current->file_id].trailer->file_sequence)) 
                {
                    consoldation_files[current->file_id].trailer = current;
                }
            }
        }
        else
        {
            picofs_printf("picofs: error: next iter unexpectedly returned a NULL pointer without an error return value\n");
            break;
        }
    }

    // purge deleted files at risk of rollover and compute space required for consolidated files
    for (i = 0; i < FS_NUM_FID; i++)
    {
        if (consoldation_files[i].valid)
        {
            // check for deleted file that is running out of sequence numbers
            if ((consoldation_files[i].trailer->file_status & STS_DELETED) && (consoldation_files[i].trailer->file_sequence > (FS_MAX_SEQ - 2)))
            {
                // remove this deleted file from consolidation list
                consoldation_files[i].valid = false;
            }
            else
            {
                size_files += consoldation_files[i].trailer->file_size;
            }               
        }
    }

    // sort list by size
    qsort(consoldation_files, NUM_ROWS(consoldation_files), sizeof(FILE_STATUS_T), picofs_descending_size_compare);

    total_written = 0;
    consolidation_area = (uint8_t *)buffer;

    if (consolidation_area)
    {
        for (i = 0; i < FS_NUM_FID; i++)
        {
            if (consoldation_files[i].valid && consoldation_files[i].trailer &&
                (consoldation_files[i].trailer->file_id != exclude_fid))
            {
                uint32_t fsize = consoldation_files[i].trailer->file_size;

                // Compute 0..3 bytes of padding needed BEFORE this file so the end of the file
                // (and thus FILE_TRAILER_T) lands on a 4-byte boundary.
                // Note: buffer is already pre-filled with FS_ERASED_CELL_VALUE (0xFF), so advancing
                // total_written by `pad` leaves valid 0xFF padding bytes in place.
                uint32_t end_misalign = ((uintptr_t)(consolidation_area + total_written + fsize)) & 3u;
                uint32_t pad = end_misalign ? (4u - end_misalign) : 0u;

                if (((pad + fsize) <= (uint32_t)(len - total_written)) &&
                    (consoldation_files[i].trailer->file_sequence < (FS_MAX_SEQ - 1)))
                {
                    // normal consolidation
                    total_written += pad;
                    memcpy(consolidation_area + total_written, (char *)consoldation_files[i].trailer + sizeof(FILE_TRAILER_T) - fsize, fsize);
                    picofs_increment_sequence((FILE_TRAILER_T *)(consolidation_area + total_written + fsize - sizeof(FILE_TRAILER_T)));
                    total_written += fsize;
                }
                else if (((pad + fsize + sizeof(FILE_TRAILER_T)) <= (uint32_t)(len - total_written)) &&
                         (consoldation_files[i].trailer->file_sequence == (FS_MAX_SEQ - 1)))
                {
                    // special case: consolidation with FID rollover, requires extra space for a trailer marking file deletion 
                    total_written += pad;
                    memcpy(consolidation_area + total_written, (char *)consoldation_files[i].trailer + sizeof(FILE_TRAILER_T) - fsize, fsize);
                    if (!picofs_increment_sequence((FILE_TRAILER_T *)(consolidation_area + total_written + fsize - sizeof(FILE_TRAILER_T))))
                    {
                        total_written += fsize;
                        
                        // append empty file marking the deletion of the old FID that had run out of sequence numbers
                        // (already 4-byte aligned because previous file ended on a 4-byte boundary)
                        FILE_TRAILER_T *del_trailer = (FILE_TRAILER_T *)(consolidation_area + total_written);
                        memcpy(del_trailer, (char *)consoldation_files[i].trailer, sizeof(FILE_TRAILER_T));
                        del_trailer->file_status |= STS_DELETED;          // mark for deletion
                        del_trailer->file_size = sizeof(FILE_TRAILER_T);  // empty file
                        del_trailer->file_sequence = FS_MAX_SEQ;          // last sequence
                        del_trailer->crc = 0;                             // CRC of an empty file is zero
                        total_written += sizeof(FILE_TRAILER_T);
                    }
                    else
                    {
                        // Roll back padding if sequence increment failed
                        total_written -= pad;
                    }
                }
            }

            if (total_written >= len)
            {
                break;
            }
        }
    }

    return(0);
}
