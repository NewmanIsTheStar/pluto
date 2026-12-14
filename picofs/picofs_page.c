/**
 * Copyright (c) 2025 NewmanIsTheStar
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <hardware/flash.h>
#include "time.h"
#include "FreeRTOS.h"
#include "task.h"
#include "picofs.h"




//prototypes
bool picofs_is_cell_reserved(const uint8_t *cell, uint8_t **reserved_flash_start, uint8_t **reserved_flash_end);


// external variables

extern PICOFS_FD_T custom_fds[FS_MAX_FILE_DESCRIPTORS];
#if FAKE_FLASH == 1
extern FILE_TEST_T test_filesystem[FS_TEST_ROWS];
#endif

//static variables



/*!
 * \brief Identify the status of each flash page
 * 
 * \param[in]   filename     name to find
 * 
 * \param[out]  header       pointer to file header
 *  *     
 * \return 0 on success
 */
int picofs_find_page_status(PFS_DISPLAY_TYPE_T display)
{
    char *cell = NULL;
    uint32_t erase_sector_absolute = 0;
    uint32_t erase_sector_relative = 0;    
    uint32_t page_relative = 0;
    uint32_t free_pages = 0;
    uint32_t total_pages = 0;
    TickType_t start_tick;
    TickType_t elapsed_ticks = 0;
    FILE_TRAILER_T *trailer = NULL;
    uint8_t file_id = FS_INVALID_FID;
    uint8_t file_sequence = 0;

    start_tick = xTaskGetTickCount();

    for(cell = FLASH_SCAN_START; cell < FLASH_SCAN_END;)
    {

        erase_sector_absolute = ((uint32_t)cell)/FS_SECTOR_SIZE;
        erase_sector_relative = (uint32_t)(cell - FLASH_SCAN_START)/FS_SECTOR_SIZE;            
        page_relative = ((uint32_t)(cell - FLASH_SCAN_START)%FS_SECTOR_SIZE)/FS_PAGE_SIZE;  
        

        switch(display)
        {
        case PFS_DISPLAY_PAGE_MAP:
            if (((((uint32_t)(cell - FLASH_SCAN_START))%FS_SECTOR_SIZE) == 0))
            {
                picofs_printf("\n[Sector%04d]", erase_sector_relative);
            }        
            break;
        case PFS_DISPLAY_SHELL_PAGE_MAP:
            if (((((uint32_t)(cell - FLASH_SCAN_START))%FS_SECTOR_SIZE) == 0))
            {
                picofs_printf("\n[Sector%04d]", erase_sector_relative);
            }  
            break;
        default:
            break;
        }

        if (*cell != FS_ERASED_CELL_VALUE)
        {
            switch(display)
            {
            default:
            case PFS_DISPLAY_QUIET:
                break;
            case PFS_DISPLAY_PAGE_NUMBERS:
                picofs_printf("[Sector%04d, Page%02d]\tused\n", erase_sector_relative, page_relative);
                break;
            case PFS_DISPLAY_PAGE_MAP:
                picofs_printf("\u25A0");
                break;
            case PFS_DISPLAY_SHELL_PAGE_NUMBERS:
                picofs_printf("[Sector%04d, Page%02d]\tused\n", erase_sector_relative, page_relative);
                //hex_dump((char *)test_filesystem, 512);
                break;            
            case PFS_DISPLAY_SHELL_PAGE_MAP:
                picofs_printf("\u25A0");
                break;
            }
            
            // skip to next page
            cell = FLASH_SCAN_START + erase_sector_relative*FS_SECTOR_SIZE+((page_relative+1)*FS_PAGE_SIZE);
        }
        else if (((cell - FLASH_SCAN_START)%FS_PAGE_SIZE) == (FS_PAGE_SIZE-1))  // reached last cell of page
        {
            switch(display)
            {
            default:
            case PFS_DISPLAY_QUIET:
                break;
            case PFS_DISPLAY_PAGE_NUMBERS:
                picofs_printf("[Sector%04d, Page%02d]\tfree\n", erase_sector_relative, page_relative);
                break;
            case PFS_DISPLAY_PAGE_MAP:
                picofs_printf("\u25A1");
                break;
            case PFS_DISPLAY_SHELL_PAGE_NUMBERS:
                picofs_printf("[Sector%04d, Page%02d]\tfree\n", erase_sector_relative, page_relative);
                break;            
            case PFS_DISPLAY_SHELL_PAGE_MAP:
                picofs_printf("\u25A1");
                break;                            
            }            
                        
            free_pages++;
            cell++;            
        }
        else
        {
            cell++;
        }
    }

    switch(display)
    {
    case PFS_DISPLAY_PAGE_MAP:
        picofs_printf("\n");      
        break;
    case PFS_DISPLAY_SHELL_PAGE_MAP:
        picofs_printf("\n");
        break;
    default:
        break;
    }    

    elapsed_ticks = xTaskGetTickCount() - start_tick;
    total_pages = (FLASH_SCAN_END - FLASH_SCAN_START)/FS_PAGE_SIZE;

    switch(display)
    {
    default:
    case PFS_DISPLAY_QUIET:
        break;
    case PFS_DISPLAY_PAGE_NUMBERS:
    case PFS_DISPLAY_PAGE_MAP:
        picofs_printf("Free Pages = %d out of %d total pages (%d%%)\n", free_pages, total_pages, (free_pages*100)/total_pages);
        picofs_printf("flash scan completed in %d ms\n", elapsed_ticks);
        break;
    case PFS_DISPLAY_SHELL_PAGE_NUMBERS:          
    case PFS_DISPLAY_SHELL_PAGE_MAP:
        picofs_printf("Free Pages = %d out of %d total pages (%d%%)\n", free_pages, total_pages, (free_pages*100)/total_pages);
        picofs_printf("flash scan completed in %d ms\n", elapsed_ticks);
        break;                          
    }   

    return(0);
}

// /*!
//  * \brief Identify contiguous erased area large enough to hold size bytes
//  * 
//  * \param[in]   size             number of bytes
//  * 
//  * \param[out]  start_of_area    pointer to found area
//  *  *     
//  * \return 0 on success
//  */
// int picofs_find_contiguous_free_area(size_t requested_size, uint8_t **start_of_area, size_t *actual_size, PFS_ALIGNMENT_TYPE_T flash_alignment)
// {
//     int err = 1;
//     char *cell = NULL;
//     uint32_t erase_sector_relative = 0;  
//     uint32_t executable_block_relative = 0;        
//     uint32_t page_relative = 0;
//     uint32_t free_pages = 0;
//     TickType_t start_tick;
//     TickType_t elapsed_ticks = 0;
//     uint32_t contiguous_pages_required = 0;
//     uint32_t contiguous_pages_found = 0;    
//     uint8_t *reserved_flash_end = NULL;
//     start_tick = xTaskGetTickCount();

//     contiguous_pages_required = requested_size/FS_PAGE_SIZE + (requested_size%FS_PAGE_SIZE?1:0);
//     //picofs_printf("seeking %d contiguous pages\n", contiguous_pages_required);

//     *start_of_area = FLASH_SCAN_START;
    
//     for(cell = FLASH_SCAN_START; cell < FLASH_SCAN_END;)
//     {
//         // erase_sector_absolute = ((uint32_t)cell)/FS_SECTOR_SIZE;
//         erase_sector_relative = (uint32_t)(cell - FLASH_SCAN_START)/FS_SECTOR_SIZE;  
//         executable_block_relative = (uint32_t)(cell - FLASH_SCAN_START)/FS_EXE_BLOCK_SIZE;            
//         page_relative = ((uint32_t)(cell - FLASH_SCAN_START)%FS_SECTOR_SIZE)/FS_PAGE_SIZE;          
        
//         // skip past reserved flash
//         if (picofs_is_cell_reserved(cell, NULL, &reserved_flash_end))
//         {
//             cell = reserved_flash_end;

//             // reset counter
//             contiguous_pages_found = 0;

//             // remember start address
//             *start_of_area = cell;            
//         }

//         if ((*cell != FS_ERASED_CELL_VALUE))
//         {
//             switch(flash_alignment)
//             {
//             default:
//             case PFS_ALIGN_BYTE:
//             case PFS_ALIGN_PAGE:
//                 // skip to next page
//                 cell = FLASH_SCAN_START + erase_sector_relative*FS_SECTOR_SIZE+((page_relative+1)*FS_PAGE_SIZE);
//                 break;
//             case PFS_ALIGN_SECTOR:
//                 // skip to next sector
//                 cell = FLASH_SCAN_START + (erase_sector_relative+1)*FS_SECTOR_SIZE;
//                 break;
//             case PFS_ALIGN_BLOCK:
//                 // skip to next executable block
//                 cell = FLASH_SCAN_START + (executable_block_relative+1)*FS_EXE_BLOCK_SIZE; 
//                 break;                            
//             }

//             // reset counter
//             contiguous_pages_found = 0;

//             // remember start address
//             *start_of_area = cell;
//         }
//         else if (((cell - FLASH_SCAN_START)%FS_PAGE_SIZE) == (FS_PAGE_SIZE-1))
//         {                                  
//             contiguous_pages_found++;
//             free_pages++;
//             cell++;            

//             if (contiguous_pages_found == contiguous_pages_required)
//             {
//                 // check for additional erased space beyond that requested 
//                 for( ; (cell < FLASH_SCAN_END) && (*cell == FS_ERASED_CELL_VALUE); cell++);

//                 *actual_size = (size_t)(cell - (char *)*start_of_area);

//                 //picofs_printf("Contiguous area: request %d actual %d\n", requested_size, *actual_size);
//                 err = 0;
//                 break;
//             }
//         }
//         else
//         {
//             cell++;
//         }
//     }

//     elapsed_ticks = xTaskGetTickCount() - start_tick;
    
//     if (!err)
//     {
//         // picofs_printf("Found erased region starting @%p with size %d in %d ms\n", *start_of_area, size, elapsed_ticks);
//         // hex_dump(*start_of_area, 16);
//     }
//     else
//     {
//         // picofs_printf("failed to find erased pages\n");
//         *start_of_area = NULL;
//         *actual_size = 0;
//     }
    
//     return(err);
// }
static inline uintptr_t picofs_align_up_offset(uintptr_t offset, PFS_ALIGNMENT_TYPE_T alignment)
{
    uintptr_t mask = 0;

    switch (alignment)
    {
    case PFS_ALIGN_PAGE:
        mask = FS_PAGE_SIZE - 1u;
        break;
    case PFS_ALIGN_SECTOR:
        mask = FS_SECTOR_SIZE - 1u;
        break;
    case PFS_ALIGN_BLOCK:
        mask = FS_EXE_BLOCK_SIZE - 1u;
        break;
    case PFS_ALIGN_BYTE:
    default:
        return offset;
    }

    return (offset + mask) & ~mask;
}

int picofs_find_contiguous_free_area(size_t requested_size, uint8_t **start_of_area, size_t *actual_size, PFS_ALIGNMENT_TYPE_T flash_alignment)
{
    if (!start_of_area || !actual_size || (requested_size == 0))
    {
        if (start_of_area) *start_of_area = NULL;
        if (actual_size) *actual_size = 0;
        return 1;
    }

    const uint8_t *scan_start = (const uint8_t *)FLASH_SCAN_START;
    const uint8_t *scan_end   = (const uint8_t *)FLASH_SCAN_END;
    const uint8_t *cell       = scan_start;
    const uint8_t *candidate  = scan_start;

    uint32_t contiguous_pages_required = (requested_size + FS_PAGE_SIZE - 1u) / FS_PAGE_SIZE;
    uint32_t contiguous_pages_found = 0;

    while (cell < scan_end)
    {
        uint8_t *reserved_flash_end = NULL;

        // Skip past reserved flash and re-align the next candidate start address
        if (picofs_is_cell_reserved((char *)cell, NULL, &reserved_flash_end))
        {
            uintptr_t next_offset = picofs_align_up_offset((uintptr_t)(reserved_flash_end - scan_start), flash_alignment);
            cell = scan_start + next_offset;
            candidate = cell;
            contiguous_pages_found = 0;
            continue;
        }

        if (*cell != (uint8_t)FS_ERASED_CELL_VALUE)
        {
            uintptr_t current_offset = (uintptr_t)(cell - scan_start);
            uintptr_t next_offset;

            switch (flash_alignment)
            {
            case PFS_ALIGN_SECTOR:
                next_offset = ((current_offset / FS_SECTOR_SIZE) + 1u) * FS_SECTOR_SIZE;
                break;
            case PFS_ALIGN_BLOCK:
                next_offset = ((current_offset / FS_EXE_BLOCK_SIZE) + 1u) * FS_EXE_BLOCK_SIZE;
                break;
            case PFS_ALIGN_BYTE:
            case PFS_ALIGN_PAGE:
            default:
                next_offset = ((current_offset / FS_PAGE_SIZE) + 1u) * FS_PAGE_SIZE;
                break;
            }

            cell = scan_start + next_offset;
            candidate = cell;
            contiguous_pages_found = 0;
        }
        else if ((((uintptr_t)(cell - scan_start)) % FS_PAGE_SIZE) == (FS_PAGE_SIZE - 1u))
        {
            contiguous_pages_found++;
            cell++;

            if (contiguous_pages_found == contiguous_pages_required)
            {
                // Extend through any additional contiguous non-reserved erased space
                while ((cell < scan_end) &&
                       (*cell == (uint8_t)FS_ERASED_CELL_VALUE) &&
                       (!picofs_is_cell_reserved((char *)cell, NULL, NULL)))
                {
                    cell++;
                }

                *start_of_area = (uint8_t *)candidate;
                *actual_size = (size_t)(cell - candidate);
                return 0;
            }
        }
        else
        {
            cell++;
        }
    }

    *start_of_area = NULL;
    *actual_size = 0;
    return 1;
}


// /*!
//  * \brief check if flash cell is reserved by an open file
//  * 
//  * \param[in]   size             number of bytes
//  * 
//  * \param[out]  start_of_area    pointer to found area
//  *  *     
//  * \return 0 on success
//  */
// bool picofs_is_cell_reserved(uint8_t *cell, uint8_t **reserved_flash_start, uint8_t **reserved_flash_end)
// {
//     bool reserved = false;
//     int i;

//     for(i=0; i<FS_MAX_FILE_DESCRIPTORS; i++)
//     {
//         if (custom_fds[i].in_use && custom_fds[i].flash_reserved_start && custom_fds[i].flash_reserved_end)
//         {
//             if ((cell >= custom_fds[i].flash_reserved_start) && (cell < custom_fds[i].flash_reserved_end))
//             {
//                 picofs_printf("CELL is RESERVED! cell @ %p fd = %d start = %p end = %p name = %s\n", cell, i, custom_fds[i].flash_reserved_start, custom_fds[i].flash_reserved_end, custom_fds[i].cache_trailer.name);
                
//                 if (reserved_flash_start)
//                 {
//                     *reserved_flash_start = custom_fds[i].flash_reserved_start;
//                 }

//                 if (reserved_flash_end)
//                 {
//                     *reserved_flash_end = custom_fds[i].flash_reserved_end;
//                 }

//                 // cell is within a region reserved for a large open file
//                 reserved = true;
//                 break;
//             }
//         }
//     }

//     return(reserved);
// }

/*!
 * \brief Check if a flash cell falls within a region reserved by an open file
 * 
 * \param[in]   cell                  Pointer to flash address to check
 * \param[out]  reserved_flash_start  Optional start of the reserved region
 * \param[out]  reserved_flash_end    Optional end (exclusive) of the reserved region
 *     
 * \return true if cell is reserved, false otherwise
 */
bool picofs_is_cell_reserved(const uint8_t *cell, uint8_t **reserved_flash_start, uint8_t **reserved_flash_end)
{
    bool reserved = false;
    uint8_t *min_start = NULL;
    uint8_t *max_end = NULL;

    for (int i = 0; i < FS_MAX_FILE_DESCRIPTORS; i++)
    {
        if (custom_fds[i].in_use && custom_fds[i].flash_reserved_start && custom_fds[i].flash_reserved_end)
        {
            if ((cell >= custom_fds[i].flash_reserved_start) && (cell < custom_fds[i].flash_reserved_end))
            {
                picofs_printf("CELL is RESERVED! cell @ %p fd = %d start = %p end = %p name = %s\n",
                              cell, i, custom_fds[i].flash_reserved_start, custom_fds[i].flash_reserved_end,
                              custom_fds[i].cache_trailer.name);

                if (!reserved || (custom_fds[i].flash_reserved_start < min_start))
                {
                    min_start = custom_fds[i].flash_reserved_start;
                }

                if (!reserved || (custom_fds[i].flash_reserved_end > max_end))
                {
                    max_end = custom_fds[i].flash_reserved_end;
                }

                reserved = true;
            }
        }
    }

    if (reserved)
    {
        if (reserved_flash_start)
        {
            *reserved_flash_start = min_start;
        }
        if (reserved_flash_end)
        {
            *reserved_flash_end = max_end;
        }
    }

    return reserved;
}
