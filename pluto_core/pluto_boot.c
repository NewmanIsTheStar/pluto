/*
 * Copyright (c) 2026 NewmanIsTheStar
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "lwip/opt.h"
#if !LWIP_HTTPD_SUPPORT_WEBSOCKET
#error "LWIP_HTTPD_SUPPORT_WEBSOCKET must be enabled in lwipopts.h to use this file!"
#endif

#include "hardware/watchdog.h"
#include "hardware/flash.h"
#include "hardware/structs/qmi.h"
#include "pico/bootrom.h"
#include "FreeRTOS.h"
#include "application_config.h"
#include "picofs.h"


// Strict hardware base mappings for dependency-free processing
#define RAW_FLASH_BASE      0x1C000000     // RP2350 Physical Flash Flat Array View
#define FLASH_CHIP_SIZE     (4*1024*1024)  // 4 MB Chip Limit
#define SCAN_GRID_STEP      (64*1024)      // 64 KB Grid Alignments

#define QMI_BASE            0x400D0000
#define QMI_ATRANS0         (*(volatile uint32_t *)(QMI_BASE + 0x00))

//#define PPB_BASE            0xE000E000
#define SYSTICK_CTRL        (*(volatile uint32_t *)(PPB_BASE + 0x10))
#define SCB_VTOR            (*(volatile uint32_t *)(PPB_BASE + 0xD08))


// prototypes
void __no_inline_not_in_flash_func(remap_and_boot_app)(uint32_t physical_flash_offset);
u32_t __attribute__((section(".boot_entry"))) pluto_boot_software_crc32(u8_t *ptr, u32_t length);
int pluto_boot_strcmp(char *str_a, char *str_b);
int pluto_find_boot_image(uint32_t *physical_flash_offset);

/*!
 * \brief select and execute code
 *
 * \param none
 *
 * \return 0
 */
int pluto_boot_status(void)
{
    // must be called after stdio initialized
    if ((watchdog_hw->scratch[2] == 0xFEEDC0DE) &&          
        (watchdog_hw->scratch[3] == 0xFEEDC0DE))
    {
        printf("Launching executable with address translation\nNominal Address : %0x \nVirtual Address : %0x\n", XIP_BASE+watchdog_hw->scratch[0], watchdog_hw->scratch[1]);
    }
    else if ((watchdog_hw->scratch[2] == 0xDEADD00D) &&          
             (watchdog_hw->scratch[3] == 0xDEADD00D))
    {
        printf("Launched executable with address translation\nNominal Address : %0x \nVirtual Address : %0x\n", XIP_BASE+watchdog_hw->scratch[0], watchdog_hw->scratch[1]);
    }
    else
    {
        printf("Launched without address translation\n");
    }
}

/*!
 * \brief   load the executable location into watchdog scratch registers in preparation for the next reset
 * \details Address Translation is altered to make it appear that the the code is executing at the expected
 *          location.  The code stored in the file system can then be executed without modification.  
 *          
 *          This allows N copies of the application to be stored in the file system or N different
 *          applications to be stored at once.
 * \param exe_flash_offset       real location of the executable as an offset from the start of flash
 * \param exe_linker_start_addr  location the executable was intended to run from when built
 *
 * \return 0 if scheduler stops (should never happen)
 */
int pluto_boot_setup(u_int32_t exe_flash_offset, char *exe_linker_start_addr)
{
    // addresses
    watchdog_hw->scratch[0] = (u32_t)exe_flash_offset;
    watchdog_hw->scratch[1] = (u32_t)exe_linker_start_addr;    
    
    // inverted addresses 
    watchdog_hw->scratch[2] = ~(u32_t)exe_flash_offset;
    watchdog_hw->scratch[3] = ~(u32_t)exe_linker_start_addr;     

    return(0);
}

/*!
* \brief select and execute code
* \details Uses information stored in watchdog scratch registers to orchestrate boot boot sequence.
 *         This function may be executed under several different conditions so be careful in modifying it.
 *         In a typical boot it will run twice.
 *             1. The copy of this function in the first sector of flash will run.  It will scan flash
 *                to find the file "boot.txt" and look inside for an executable filename.  It will then 
 *                scan flash to find that executable file. Once the location of that file is found its memory 
 *                location is loaded into the scratch registers, memory is remapped and execution
 *                jumps into the executable at that location; now running in remapped or "virtual" memory.
 *             2. The copy of this function at start of the executable we jumped to will then execute.  
 *                Using the information stored in the scratch registers it will recognize that it is
 *                the code that we intend to execute, update the scratch registers and then return from
 *                this function so that the rest of the application can execute. 
 *          This function also handles booting an image by setting the scratch registers and then performing 
 *          a CPU reset.  This allows a trial boot without permatently altering boot.txt.   Failure to
 *          find the desired boot image will result in this function returning  so that the application
 *          it is attached to will run (usually the first execuable in flash).  
 * 
 * \param none
 *
 * \return 0
 */
int pluto_boot_launch(void)
{
    uint32_t flash_offset = 0; 

    // check watchdog scratch registers for valid address mapping    
    if ((watchdog_hw->scratch[0] == ~ watchdog_hw->scratch[2]) &&   // data integrity check
        (watchdog_hw->scratch[1] == ~ watchdog_hw->scratch[3]) &&   // data integrity check
        (watchdog_hw->scratch[0] !=   watchdog_hw->scratch[1]) &&   // addresses different  
        (watchdog_hw->scratch[0]%(64*1024) == 0))                   // physical address on 64K boundary
    {
        flash_offset = watchdog_hw->scratch[0];

        // set scratch registers to launch pattern
        watchdog_hw->scratch[2] = 0xFEEDC0DE;
        watchdog_hw->scratch[3] = 0xFEEDC0DE;              

        remap_and_boot_app(flash_offset);
    }
    else if ((watchdog_hw->scratch[2] == 0xFEEDC0DE) &&          
             (watchdog_hw->scratch[3] == 0xFEEDC0DE))
    {        
        // set scratch registers to application running pattern
        watchdog_hw->scratch[2] = 0xDEADD00D;
        watchdog_hw->scratch[3] = 0xDEADD00D;          
    }
    else
    {
        // set scratch registers to bootloader running pattern
        watchdog_hw->scratch[0] = 0x1BADB002;
        watchdog_hw->scratch[1] = 0x1BADB002;
        watchdog_hw->scratch[2] = 0x1BADB002;
        watchdog_hw->scratch[3] = 0x1BADB002; 
        
        rom_flash_reset_address_trans();

        if(!pluto_find_boot_image(&flash_offset))
        {
            pluto_boot_setup(flash_offset, (char *)XIP_BASE);

            // set scratch registers to launch pattern
            watchdog_hw->scratch[2] = 0xFEEDC0DE;
            watchdog_hw->scratch[3] = 0xFEEDC0DE; 

            remap_and_boot_app(flash_offset);

        }
    }
   

    return(0);
}



void __no_inline_not_in_flash_func(remap_and_boot_app)(uint32_t physical_flash_offset) 
{
    // permanently silence interrupts while we manipulate hardware mappings
    uint32_t ints = save_and_disable_interrupts();

    // disable the Watchdog Timer to prevent background chip resets
    watchdog_disable(); 
    
    // completely disable the ARM SysTick Timer and its interrupts
    volatile uint32_t *systick_ctrl = (volatile uint32_t *)0xE000E010;
    *systick_ctrl = 0; 

    // clear out the primary XIP cache to discard obsolete vector mappings
    flash_flush_cache();

    /* 
     * Force an explicit 4MB size pool configuration mask (size = 4) 
     * instead of trying to read back unreadable register bits.
     */
    uint32_t full_chip_size_mask = (4 << 22);
    
    // inject the mapping page along with the explicit 4MB size property
    qmi_hw->atrans[0] = full_chip_size_mask | (physical_flash_offset >> 12); 

    flash_flush_cache();

    // read the vectors directly from the newly translated virtual window
    uint32_t *vector_table = (uint32_t *)XIP_BASE; 
    uint32_t stack_pointer = vector_table[0]; 
    uint32_t reset_handler = vector_table[1]; 

    // enforce ARM Thumb Mode bit on the entry address to avoid a UsageFault
    reset_handler |= 1;

    volatile uint32_t *vtor_reg = (volatile uint32_t *)0xE000ED08;
    *vtor_reg = XIP_BASE;

    // reset the Main Stack Pointer to the new application's stack frame
    __asm volatile ("msr msp, %0" : : "r" (stack_pointer) : "memory");

    // clear PRIMASK to leave the CPU in a clean, raw execution state
    __asm volatile ("cpsie i" : : : "memory");

    // jump directly into the remap binary reset entry vector
    void (*target_entry)(void) = (void (*)(void))reset_handler;
    target_entry();
}



/*!
 * \brief check if filenames are the same without relying on library code
 * \param[in]   str_a     file name to compare
 * \param[out]  str_b     file name to compare
 * \return 0 on success
 */
int pluto_boot_strcmp(char *str_a, char *str_b)
{
    int err = 0;
    int i;

    for(i=0; i<16; i++)
    {
        if (str_a[i] != str_b[i])
        {
            err++;
            break;
        }

        if (str_a[i] == 0)
        {
            break;
        }

        if (str_b[i] == 0)
        {
            break;
        }        
    }

    return(err);
}

/*!
 * \brief find the highest sequence file with the given name
 * \param[in]   filename     name to find
 * \param[out]  trailer      pointer to pointer to file trailer
 * \return 0 on success
 */
int pluto_boot_find_file(char *filename, FILE_TRAILER_T **trailer)
{
    int err = -1;
    int i, pass;
    char * p;
    FILE_TRAILER_T *t = NULL;
    u8_t best_fid = FS_NUM_FID;
    uint32_t calculated_crc = 0;
    char best_sequence[256];  // indexed by fid, we store the highest sequence for every file named "boot.tx"

    // clear best sequence array
    memset(best_sequence, 0, sizeof(best_sequence));

    // two passes required in case best fid is found to be a deleted file near the end of the first pass
    for(pass=0; pass < 2; pass++)
    {
        // find file called "boot"
        for(p=FS_START; p < FS_END; p++)
        {
            if ((p[0] == 'p') && (p[1] == 'f') && (p[2] == 's') && (p[3] == 0))
            {
                t = (FILE_TRAILER_T *)p;

                if ((t->picofs_version == FS_VERION) &&
                    (best_sequence[t->file_id] == 0) &&
                    (best_sequence[t->file_id] != FS_MAX_SEQ) &&
                    (pluto_boot_strcmp(filename, t->name) || (t->file_status & STS_DELETED)))
                {
                    // invalidate this fid because it has the wrong name or is deleted
                    best_sequence[t->file_id] = FS_MAX_SEQ;

                    if (best_fid == t->file_id)
                    {
                        best_fid = FS_NUM_FID;
                    }
                }
                else if ((t->picofs_version == FS_VERION) &&
                        (!(t->file_status & STS_DELETED)) &&
                        (best_sequence[t->file_id] != FS_MAX_SEQ) &&
                        (!pluto_boot_strcmp(filename, t->name)) &&
                        (t->file_sequence >= best_sequence[t->file_id])) 
                {
                    // record highest sequence for each FID matching the name
                    best_sequence[t->file_id] = t->file_sequence;

                    // calculate crc
                    calculated_crc = pluto_boot_software_crc32(p + sizeof(FILE_TRAILER_T) - t->file_size, t->file_size - sizeof(FILE_TRAILER_T)); 

                    // check if file crc is correct
                    if (calculated_crc == t->crc)
                    {
                        best_fid = t->file_id;
                        *trailer = t;
                    }
                } 
            }
        }

        if (best_fid < FS_NUM_FID)
        {
            err = 0;
            break;
        }        
    }

    return(err);
}


/*!
 * \brief find the boot image using minimal software (no file system functions, no dma based crc)
 * \details This is also the boot method of last resort. This code lives at the start of flash and
 *          should NEVER be erased!
 *          This function will find the boot image if it exists in flash.  It is intended to work
 *          when all else fails due to flash corruption.
 * \param[in]   filename     name to find
 * \param[in]   fid          fid to find or FS_INVALID_FID, if valid the fid is used instead of the name
 * \param[out]  trailer      pointer to file trailer
 * \return 0 on success
 */
int pluto_find_boot_image(uint32_t *physical_flash_offset)
{
    int err = -1;
    int i;
    FILE_TRAILER_T *boot_trailer = NULL;
    FILE_TRAILER_T *exe_trailer = NULL;
    char *exe = NULL;
    char exe_filename[16];
    char *boot_text = NULL;
    

    // for boot.txt file
    if (!pluto_boot_find_file("boot.txt", &boot_trailer) && boot_trailer)
    {
        // extract executable filename from the first line of the file
        boot_text = (char *)boot_trailer + sizeof(FILE_TRAILER_T) - boot_trailer->file_size;

        for(i=0; i<16; i++)
        {
            exe_filename[i] = boot_text[i];

            if ((exe_filename[i] == '\n') || (i >= (boot_trailer->file_size - sizeof(FILE_TRAILER_T))))
            {
                exe_filename[i] = 0;
                break;
            }
        }

        // look for file name of file to boot on first line of boot.txt file
        if (!pluto_boot_find_file(exe_filename, &exe_trailer) && exe_trailer)
        {
            exe = (char *)exe_trailer + sizeof(FILE_TRAILER_T) - exe_trailer->file_size;
            *physical_flash_offset = (u_int32_t)((char *)exe - FS_BASE);
            err = 0;
        }
    }
    
    return(err);
}

/**
 * Pure software CRC32 engine. Operates bit-by-bit to avoid 1KB lookup tables.
 * Leaves the RP2350 DMA and Sniffer hardware completely untouched.
 */
u32_t __attribute__((section(".boot_entry"))) pluto_boot_software_crc32(u8_t *ptr, u32_t length)
{
    u32_t crc = 0xFFFFFFFF;
    //volatile u8_t *ptr = (volatile u8_t *)(RAW_FLASH_BASE + physical_start);

    for (u32_t i = 0; i < length; i++)
    {
        crc ^= ptr[i];
        for (int bit = 0; bit < 8; bit++)
        {
            if (crc & 1)
            {
                crc = (crc >> 1) ^ 0xEDB88320; // Standard reversed polynomial
            }
            else
            {
                crc >>= 1;
            }
        }
    }
    return ~crc;
}

// /**
//  * Immutable boot recovery scan loop. Placed permanently in Sector 0.
//  */
// void __attribute__((section(".boot_entry"))) picofs_trailer_scan_and_boot(void)
// {
//     // Safety check: Bypass if an app is already handling its running loop
//     volatile uint32_t *scratch0 = (volatile uint32_t *)0x400D800C;
//     if (*scratch0 == 0xFEEDC0DE || *scratch0 == 0xDEADD00D)
//     {
//         return;
//     }

//     // Scan physical flash block endpoints.
//     // Start at offset 64KB to leave this bootloader block completely untouched.
//     for (uint32_t block_base = SCAN_GRID_STEP; block_base < FLASH_CHIP_SIZE; block_base += SCAN_GRID_STEP)
//     {
//         volatile uint32_t *vector_table = (volatile uint32_t *)(RAW_FLASH_BASE + block_base);
//         uint32_t target_stack = vector_table[0];
//         uint32_t target_handler = vector_table[1];

//         // Basic Vector validation: Ensure pointers match valid RAM and XIP windows
//         if (target_stack < 0x20000000 || target_stack > 0x20080000 ||
//             target_handler < 0x10000000 || target_handler > 0x11000000)
//         {
//             continue;
//         }

//         // Trace out to find the trailer matching this 64KB block's structural endpoint
//         uint32_t theoretical_trailer_ptr = RAW_FLASH_BASE + block_base + SCAN_GRID_STEP - sizeof(FILE_TRAILER_T);
//         volatile FILE_TRAILER_T *trailer = (volatile FILE_TRAILER_T *)theoretical_trailer_ptr;

//         while ((uint32_t)trailer < (RAW_FLASH_BASE + FLASH_CHIP_SIZE))
//         {
//             if (trailer->magic_number[0] == 'p' &&
//                 trailer->magic_number[1] == 'f' &&
//                 trailer->magic_number[2] == 's')
//             {
//                 break; // Valid structural endpoint identified
//             }
//             trailer = (volatile FILE_TRAILER_T *)((uint32_t)trailer + SCAN_GRID_STEP);
//         }

//         if ((uint32_t)trailer >= (RAW_FLASH_BASE + FLASH_CHIP_SIZE))
//         {
//             continue;
//         }

//         u8_t status = trailer->file_status;
//         if ((status & STS_EXECUTABLE) && !(status & STS_DELETED))
//         {
//             u32_t file_length = trailer->file_size;

//             // Safety guard: validate size parameters before iterating memory
//             if (file_length > 0 && file_length < FLASH_CHIP_SIZE)
//             {
//                 // Verify the file content using the software CRC32 engine
//                 u32_t computed_crc = picofs_software_crc32(block_base, file_length);

//                 if (computed_crc != trailer->crc)
//                 {
//                     continue; // CRC mismatch; skip corrupt file and continue scanning
//                 }
//             }
//             else
//             {
//                 continue;
//             }

//             // 3. CRC Pass Verified. Shut down background ticks and map the target app.
//             SYSTICK_CTRL = 0;

//             // Remap virtual 0x10000000 cleanly to this physical 64KB grid boundary block.
//             QMI_ATRANS0 = (4 << 22) | (block_base >> 12);

//             // Execute explicit memory fences to force a QMI router table pipeline refresh
//             __asm volatile("dsb sy" : : : "memory");
//             __asm volatile("isb sy" : : : "memory");

//             // Redirect the Vector Table Offset Register (VTOR) to XIP Space
//             SCB_VTOR = 0x10000000;

//             uint32_t target_entry = target_handler | 1;

//             // Reset Stack Pointer, open core interrupts, and branch into the target application
//             __asm volatile(
//                 "msr msp, %0\n"
//                 "cpsie i\n"
//                 "bx %1\n"
//                 : : "r"(target_stack), "r"(target_entry) : "memory");

//             while (1);
//         }
//     }
// }