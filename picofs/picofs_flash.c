/**
 * Copyright (c) 2025 NewmanIsTheStar
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

 #include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include "pico/flash.h"
#include <hardware/flash.h>
#include "FreeRTOS.h"
#include "task.h"
#include "picofs.h"
#include "utility.h"

#define BREAKPOINT_FLASH_WRTIE_FAIL (1)


// typedefs
typedef struct picofs_flash_range
{
    uint32_t dst_offset;
    char *src;  
    size_t len;
} PICOFS_FLASH_RANGE_T;




//prototypes


// external variables
extern PICOFS_FD_T custom_fds[FS_MAX_FILE_DESCRIPTORS];
#if FAKE_FLASH == 1
extern FILE_TEST_T test_filesystem[FS_TEST_ROWS];
#endif

//static variables



// /*!
//  * \brief Shim for programming flash pages with second core suspended and interrupts disabled
//  * 
//  * \param[in]   ptr flash offset, RAM source and data length 
//  */
// void __no_inline_not_in_flash_func(picofs_flash_program_shim)(void *ptr)
// {
//     PICOFS_FLASH_RANGE_T *parameters = ptr;

//     if (ptr)
//     {
//         if (parameters->dst_offset%FS_PAGE_SIZE)
//         {
//             return;
//         }

//         if ((parameters->len%FS_PAGE_SIZE) || ((char *)(parameters->len + parameters->dst_offset + FS_FLASH_BASE) > FS_END))  
//         {
//             return;
//         }

//         // program the configuation in 256 byte pages (range is rounded up to the nearest multiple of 256 Bytes)
//         #if FS_FAKE_FLASH
//             memcpy((char *)(FS_FLASH_BASE+parameters->dst_offset), parameters->src, parameters->len);
//         #else            
//             flash_range_program(parameters->dst_offset, parameters->src, parameters->len);
//         #endif
//     }

//     return;
// }

// /*!
//  * \brief program flash pages (256 bytes)
//  * 
//  * \return 0 on success
//  */
// int picofs_flash_program(char *dst, char *src, size_t len)
// {
//     int err = 0;
//     uint32_t flash_offset = (uint32_t)dst - (uint32_t)FS_FLASH_BASE;
//     PICOFS_FLASH_RANGE_T shim_parameters;

//     // TEST TEST TEST
//     // {
//     //     int i;
//     //     for(i=0; i<len; i++)
//     //     {
//     //         if (dst[i] != 0xFF)
//     //         {
//     //             printf("ERROR: ATTEMPTING TO WRITE TO NON-EMPTY FLASH PAGE\n");
//     //             return(-1);
//     //             break;
//     //         }
//     //     }
//     // }
    
//     if (flash_offset%FS_PAGE_SIZE)
//     {
//         picofs_printf("picofs: error: picofs_flash_program(): invalid page offset (%d)\n", flash_offset);
//         return(-1);
//     }

//     if ((len%FS_PAGE_SIZE) || ((dst) < FS_START) || ((dst+len) >= FS_END))
//     {
//         picofs_printf("picofs: error: picofs_flash_program(): invalid length (%#0x) [dst+len = %#0p FS_END = $%p]\n", len, dst+len, FS_END);
//         return(-2);
//     }

//     // prepare parameters for shim
//     shim_parameters.dst_offset = flash_offset;
//     shim_parameters.src = src;
//     shim_parameters.len = len;

//     // printf("FLASH PROGRAM: offset = %#0x len = %#0x plus FS_BASE = %#0x\n", shim_parameters.dst_offset, shim_parameters.len, FS_FLASH_BASE+shim_parameters.dst_offset+shim_parameters.len);
//     // hex_dump(src, len);

//     err = flash_safe_execute(picofs_flash_program_shim, &shim_parameters, 5000);
    
//     if (!err)
//     {
//         // yeild to let the lockout thread delete itself (otherwise heap can be totally consumed and we get a nasty crash)
//         vTaskDelay(pdMS_TO_TICKS(1));
//     }
//     else
//     {
//         // one retry after a long delay
//         vTaskDelay(pdMS_TO_TICKS(100));
//         err = flash_safe_execute(picofs_flash_program_shim, &shim_parameters, 5000);
//     }

//     if (err)
//     {
//         picofs_printf("picofs: error programming flash: flash_safe_execute() returned error %d\n", err);

//         #ifdef BREAKPOINT_FLASH_WRTIE_FAIL        
//             // Hardcoded breakpoint instruction tells the SWD debugger to freeze right here
//             __asm volatile("bkpt #0"); 
//             while(1); // Infinite loop prevents the chip from executing further code/resetting
//         #endif
//     }
//     else
//     {
//         #if FLASH_CACHE_DUPLICATION_POSSIBLE == 1
//             flash_flush_cache();
//         #endif

//         // verify programming result
//         err = memcmp(dst, src, len);

//         if (err)
//         {
//             picofs_printf("picofs: error: picofs_flash_program(): verification failed @%p\n", dst);
//         }
//     }
    
//     return(err);
// }

/*!
 * \brief Shim for programming flash pages with second core suspended and interrupts disabled
 * 
 * \param[in]   ptr   Pointer to PICOFS_FLASH_RANGE_T (flash offset, SRAM source, and byte length)
 */
void __no_inline_not_in_flash_func(picofs_flash_program_shim)(void *ptr)
{
    PICOFS_FLASH_RANGE_T *parameters = (PICOFS_FLASH_RANGE_T *)ptr;

    if (!parameters || !parameters->src || (parameters->len == 0))
    {
        return;
    }

    if ((parameters->dst_offset % FS_PAGE_SIZE) != 0)
    {
        return;
    }

    if (((parameters->len % FS_PAGE_SIZE) != 0) ||
        ((parameters->dst_offset + parameters->len) > ((uintptr_t)FS_END - (uintptr_t)FS_FLASH_BASE)))
    {
        return;
    }

#if FS_FAKE_FLASH
    memcpy((uint8_t *)FS_FLASH_BASE + parameters->dst_offset, parameters->src, parameters->len);
#else
    flash_range_program(parameters->dst_offset, (const uint8_t *)parameters->src, parameters->len);
#endif
}

/*!
 * \brief Program one or more 256-byte flash pages
 * 
 * \param[in]   dst   Destination address in XIP flash (must be 256-byte aligned within [FS_START, FS_END))
 * \param[in]   src   Source buffer in SRAM
 * \param[in]   len   Number of bytes to program (must be a non-zero multiple of 256)
 * \return 0 on success, negative error code on failure
 */
int picofs_flash_program(char *dst, char *src, size_t len)
{
    if (!dst || !src || (len == 0))
    {
        picofs_printf("picofs: error: picofs_flash_program(): invalid NULL/zero argument\n");
        return -1;
    }

    uintptr_t dst_addr   = (uintptr_t)dst;
    uintptr_t src_addr   = (uintptr_t)src;
    uintptr_t flash_base = (uintptr_t)FS_FLASH_BASE;
    uintptr_t fs_start   = (uintptr_t)FS_START;
    uintptr_t fs_end     = (uintptr_t)FS_END;

    // Validate destination bounds and alignment (use > fs_end so the final page [FS_END-256, FS_END) is allowed)
    if ((dst_addr < fs_start) || (dst_addr >= fs_end) || (len > (fs_end - dst_addr)))
    {
        picofs_printf("picofs: error: picofs_flash_program(): out of bounds [dst=%p len=0x%zx FS_END=%p]\n", dst, len, FS_END);
        return -2;
    }

    if ((len % FS_PAGE_SIZE) != 0)
    {
        picofs_printf("picofs: error: picofs_flash_program(): length 0x%zx not a multiple of page size\n", len);
        return -2;
    }

    uint32_t flash_offset = (uint32_t)(dst_addr - flash_base);
    if ((flash_offset % FS_PAGE_SIZE) != 0)
    {
        picofs_printf("picofs: error: picofs_flash_program(): invalid page offset (0x%lx)\n", (unsigned long)flash_offset);
        return -1;
    }

    // Ensure source buffer resides in SRAM (cannot read from XIP flash while programming flash)
    if ((src_addr >= flash_base) && (src_addr < fs_end))
    {
        picofs_printf("picofs: error: picofs_flash_program(): source buffer %p cannot reside in XIP flash\n", src);
        return -3;
    }

    // Verify target flash region is erased (0xFF) before programming
    for (size_t i = 0; i < len; i++)
    {
        if ((uint8_t)dst[i] != (uint8_t)FS_ERASED_CELL_VALUE)
        {
            picofs_printf("picofs: error: attempting to write to non-empty flash page @%p (offset 0x%zx = 0x%02x)\n",
                          dst, i, (uint8_t)dst[i]);
            return -4;
        }
    }

    PICOFS_FLASH_RANGE_T shim_parameters = {
        .dst_offset = flash_offset,
        .src        = src,
        .len        = len,
    };

    int err = flash_safe_execute(picofs_flash_program_shim, &shim_parameters, 5000);
    if (err != 0)
    {
        // One retry after a long delay
        vTaskDelay(pdMS_TO_TICKS(100));
        err = flash_safe_execute(picofs_flash_program_shim, &shim_parameters, 5000);
    }

    if (err != 0)
    {
        picofs_printf("picofs: error programming flash: flash_safe_execute() returned error %d\n", err);

#ifdef BREAKPOINT_FLASH_WRTIE_FAIL
        __asm volatile("bkpt #0");
        while (1);
#endif
        return err;
    }

    // Yield to let the lockout thread clean up its stack/TCB after flash_safe_execute()
    vTaskDelay(pdMS_TO_TICKS(1));

#if FLASH_CACHE_DUPLICATION_POSSIBLE == 1
    flash_flush_cache();
#endif

    // Verify programmed flash contents against source buffer
    if (memcmp(dst, src, len) != 0)
    {
        picofs_printf("picofs: error: picofs_flash_program(): verification failed @%p\n", dst);
        return -5;
    }

    return 0;
}



// /*!
//  * \brief Shim for erasing flash pages with second core suspended and interrupts disabled
//  * 
//  * \param[in]   ptr flash offset, RAM source and data length 
//  */
// void __no_inline_not_in_flash_func(picofs_flash_erase_shim)(void *ptr)
// {
//     PICOFS_FLASH_RANGE_T *parameters = ptr;

//     if (ptr)
//     {
//         if (parameters->dst_offset%FS_PAGE_SIZE)
//         {
//             return;
//         }

//         if ((parameters->len%FS_PAGE_SIZE) || ((char *)(parameters->len + parameters->dst_offset + FS_FLASH_BASE) > FS_END))
//         {
//             return;
//         }

//         // erase a flash block (4 KBytes)
//         #if FS_FAKE_FLASH
//             memset((char *)(FS_FLASH_BASE+parameters->dst_offset), FS_ERASED_CELL_VALUE, parameters->len);
//         #else            
//             flash_range_erase(parameters->dst_offset, parameters->len);
//         #endif   

//     }

//     return;
// }

// /*!
//  * \brief erase flash sectors (4096 bytes)
//  * 
//  * \return 0 on success
//  */
// int picofs_flash_erase(char *dst, size_t len)
// {
//     int err = 0;
//     uint32_t flash_offset = (uint32_t)dst - (uint32_t)FS_FLASH_BASE;
//     PICOFS_FLASH_RANGE_T shim_parameters;    

//     if (flash_offset%FS_SECTOR_SIZE)
//     {
//         picofs_printf("picofs: error: picofs_flash_erase(): invalid sector offset\n");
//         return(-1);
//     }

//     if ((len%FS_SECTOR_SIZE) || ((dst+len) > FS_END))        
//     {
//         // BUG!  picofs: error: picofs_flash_erase(): invalid length (1024) [offset = 2048 fs_size = 2560

//         picofs_printf("picofs: error: picofs_flash_erase(): invalid length ($%0x) [dst+len= $%p FS_END = $%p]\n", dst+len, FS_END);
//         return(-2);
//     }
   
//     // prepare parameters for shim
//     shim_parameters.dst_offset = flash_offset;
//     shim_parameters.src = NULL;
//     shim_parameters.len = len;

   
//     err = flash_safe_execute(picofs_flash_erase_shim, &shim_parameters, 5000);

//     if (err)
//     {
//         picofs_printf("picofs: error erasing flash: flash_safe_execute() returned error %d\n", err); 
//     } 
//     else
//     {
//         #if FS_BASE == _u(0x10400000) 
//         flash_flush_cache();
//         #endif
//     }  

//     return(err);
// }

/*!
 * \brief Shim for erasing flash sectors with second core suspended and interrupts disabled
 * 
 * \param[in]   ptr   Pointer to PICOFS_FLASH_RANGE_T (flash offset and byte length)
 */
void __no_inline_not_in_flash_func(picofs_flash_erase_shim)(void *ptr)
{
    PICOFS_FLASH_RANGE_T *parameters = (PICOFS_FLASH_RANGE_T *)ptr;

    if (!parameters || (parameters->len == 0))
    {
        return;
    }

    if ((parameters->dst_offset % FS_SECTOR_SIZE) != 0)
    {
        return;
    }

    if (((parameters->len % FS_SECTOR_SIZE) != 0) ||
        ((parameters->dst_offset + parameters->len) > ((uintptr_t)FS_END - (uintptr_t)FS_FLASH_BASE)))
    {
        return;
    }

#if FS_FAKE_FLASH
    memset((uint8_t *)FS_FLASH_BASE + parameters->dst_offset, FS_ERASED_CELL_VALUE, parameters->len);
#else
    flash_range_erase(parameters->dst_offset, parameters->len);
#endif
}

/*!
 * \brief Erase one or more 4096-byte flash sectors
 * 
 * \param[in]   dst   Start address in XIP flash (must be sector-aligned within [FS_START, FS_END))
 * \param[in]   len   Number of bytes to erase (must be a non-zero multiple of FS_SECTOR_SIZE)
 * \return 0 on success, negative error code on failure
 */
int picofs_flash_erase(char *dst, size_t len)
{
    if (!dst || (len == 0))
    {
        picofs_printf("picofs: error: picofs_flash_erase(): invalid NULL/zero argument\n");
        return -1;
    }

    uintptr_t dst_addr   = (uintptr_t)dst;
    uintptr_t flash_base = (uintptr_t)FS_FLASH_BASE;
    uintptr_t fs_start   = (uintptr_t)FS_START;
    uintptr_t fs_end     = (uintptr_t)FS_END;

    // Enforce both lower (FS_START) and upper (FS_END) bounds so firmware outside the FS cannot be erased
    if ((dst_addr < fs_start) || (dst_addr >= fs_end) || (len > (fs_end - dst_addr)))
    {
        picofs_printf("picofs: error: picofs_flash_erase(): out of bounds [dst=%p len=0x%zx FS_START=%p FS_END=%p]\n",
                      dst, len, FS_START, FS_END);
        return -2;
    }

    if ((len % FS_SECTOR_SIZE) != 0)
    {
        picofs_printf("picofs: error: picofs_flash_erase(): invalid length (0x%zx) [dst+len=%p FS_END=%p]\n",
                      len, dst + len, FS_END);
        return -2;
    }

    uint32_t flash_offset = (uint32_t)(dst_addr - flash_base);
    if ((flash_offset % FS_SECTOR_SIZE) != 0)
    {
        picofs_printf("picofs: error: picofs_flash_erase(): invalid sector offset (0x%lx)\n", (unsigned long)flash_offset);
        return -1;
    }

    PICOFS_FLASH_RANGE_T shim_parameters = {
        .dst_offset = flash_offset,
        .src        = NULL,
        .len        = len,
    };

    int err = flash_safe_execute(picofs_flash_erase_shim, &shim_parameters, 5000);
    if (err != 0)
    {
        vTaskDelay(pdMS_TO_TICKS(100));
        err = flash_safe_execute(picofs_flash_erase_shim, &shim_parameters, 5000);
    }

    if (err != 0)
    {
        picofs_printf("picofs: error erasing flash: flash_safe_execute() returned error %d\n", err);
        return err;
    }

    // Yield to let the lockout thread clean up its stack/TCB after flash_safe_execute()
    vTaskDelay(pdMS_TO_TICKS(1));

#if FLASH_CACHE_DUPLICATION_POSSIBLE == 1
    flash_flush_cache();
#endif

    // Verify all erased bytes read back as FS_ERASED_CELL_VALUE (0xFF)
    for (size_t i = 0; i < len; i++)
    {
        if ((uint8_t)dst[i] != (uint8_t)FS_ERASED_CELL_VALUE)
        {
            picofs_printf("picofs: error: picofs_flash_erase(): verification failed @%p (offset 0x%zx = 0x%02x)\n",
                          dst, i, (uint8_t)dst[i]);
            return -5;
        }
    }

    return 0;
}


// /*!
//  * \brief erase a sequential set of sectors
//  * 
//  * \param[in]   start_sector     first sector to erase
//  * 
//  * \param[out]  end_sector       last sector to erase
//  *  *     
//  * \return 0 on success
//  */
// int picofs_flash_erase_sector_range(int start_sector, int end_sector)
// {
//     int err = 0;
    
//     picofs_flash_erase(FS_START + start_sector*FS_SECTOR_SIZE, (end_sector-start_sector+1)*FS_SECTOR_SIZE);

//     return(err);
// }

/*!
 * \brief Erase a sequential range of sectors [start_sector, end_sector] (inclusive)
 * 
 * \param[in]   start_sector   First 0-based sector index to erase
 * \param[in]   end_sector     Last 0-based sector index to erase (inclusive)
 * \return 0 on success, negative error code on failure
 */
int picofs_flash_erase_sector_range(int start_sector, int end_sector)
{
    if ((start_sector < 0) || (end_sector < start_sector) || (end_sector >= FS_NUM_SECTORS))
    {
        picofs_printf("picofs: error: picofs_flash_erase_sector_range(): invalid range [%d..%d]\n",
                      start_sector, end_sector);
        return -1;
    }

    char *dst = (char *)FS_START + ((size_t)start_sector * FS_SECTOR_SIZE);
    size_t len = (size_t)(end_sector - start_sector + 1) * FS_SECTOR_SIZE;

    return picofs_flash_erase(dst, len);
}
