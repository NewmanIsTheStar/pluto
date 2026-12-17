/*!
 * @file    picofs_config.h
 * @brief   picofs configuration customized for pluto
 *
 * This file contains the specific picofs configuration used by pluto
 *
 * @author  NewmanIsTheStar
 * @date    2026-12-15
 */

// set this to 1 to direct text output to the http shell rather than stdout
#define USE_HTTP_SHELL (1)

// uncached and untranslated file system access to flash
// Explanation: the file system always sees flash at the same location even when the executable code  
// is using address translation to run from a non-standard location (aka "virtual memory")
#define FS_BASE XIP_NOCACHE_NOALLOC_NOTRANSLATE_BASE 

// set this to 1 if FS_BASE is set to use a cached address range when the file system accesses flash
// note: this will slow code execution and is not advisable
#define FLASH_CACHE_DUPLICATION_POSSIBLE (0)

// set the start address in flash for the file system
// note: it must fall on a 64K boundary
#define FS_START ((char *)(FS_BASE + (PICO_FLASH_SIZE_BYTES/2)))       /*start at the beginning of the second half of flash*/

// set the size of the file system
// note: it must be a multiple of 4K
#define FS_SIZE ((PICO_FLASH_SIZE_BYTES/2) - (2*FLASH_SECTOR_SIZE))   /*use the entire second half of flash excluding the last two sectors -- erratum RP2350-E10*/
