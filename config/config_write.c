/**
 * Copyright (c) 2024 NewmanIsTheStar
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */


// be cautious what you include here lwip and fcntl have some important conflicts related to BSD / sockets

#include "lwip/sockets.h"
#include "system_config.h"
#include "application_config.h"
#include "FreeRTOS.h"
#include "task.h"
#include "config.h"
#include "utility.h"
#include "picofs.h"


//#define DISABLE_CONFIG_WRITE (1)

//TODO: use a special segment to automatically register/discover multiple configs at build time (remove hard dependices in this source file)
extern CONFIG_CONVERSION_T syscfg_info[];
extern int syscfg_info_rows;
extern CONFIG_CONVERSION_T appcfg_info[];
extern int appcfg_info_rows;

// prototypes
int config_sync_changes(char *filename, void *configuration_buffer, int configuration_len, CONFIG_CONVERSION_T conversion_table[], int conversion_table_rows);

/*!
 * \brief Copy the configuration from RAM into flash if they differ.
 * 
 * \return 0 on success, -1 on error
 */
int config_write(void)
{
    int err = 0;


    #ifdef DISABLE_CONFIG_WRITE
        printf("Configuration Writes are disabled!\n");
    #else
        // write configuration to flash if altered recently
        if (config_dirty(true))
        {
            // wait for 5 second period with no config changes
            do 
            {
                SLEEP_MS(5000);
            } while (config_dirty(true));

            config_sync_changes(SYS_CONFIG_FILE_NAME, sys, sizeof(SYSTEM_CONFIG_T), syscfg_info, syscfg_info_rows);
            config_sync_changes(APP_CONFIG_FILE_NAME, cfg, sizeof(APP_CONFIG_T),    appcfg_info, appcfg_info_rows);        
        }  
    #endif

    return(err);
}


/*!
 * \brief Copy the configuration from RAM into flash if they differ.
 * 
 * \return 0 on success, -1 on error
 */
int config_sync_changes(char *filename, void *configuration_buffer, int configuration_len, CONFIG_CONVERSION_T conversion_table[], int conversion_table_rows)
{
    int err = 0;
    int row = -1;
    uint16_t crc = 0;

    row = config_get_conversion_row(conversion_table, conversion_table_rows, configuration_buffer);

    if (row < 0)
    {
        printf("config_sync_changes: error no conversion table row found\n");
        return(-1);
    }

    // update crc
    crc = crc_buffer((uint8_t *)configuration_buffer, conversion_table[row].crc_offset); 
    *((uint16_t *)((uint8_t *)configuration_buffer + conversion_table[row].crc_offset)) = crc; 
              
    //*((uint16_t *)((uint8_t *)configuration_buffer + conversion_table[row].crc_offset)) = crc_buffer((uint8_t *)configuration_buffer, conversion_table[row].crc_offset); 
        
    // compare ram and flash copies
    if (config_compare_flash_ram(filename, configuration_buffer, configuration_len, false, false))
    {
        printf("Writing %s to flash\n", filename);

        if (err = config_sync_file(configuration_buffer, configuration_len))
        {
            printf("Failed to write %s to flash (%d)\n", filename, err);                
        } 
        else if (config_compare_flash_ram(filename, configuration_buffer, configuration_len, false, true))  // we just wrote the config so there shoud now be no differences
        {
            printf("config_sync_changes: DUMPING CONFIG BUFFER because difference found after writing to flash! (CRC = %0x)\n", crc);
            hex_dump((const uint8_t *)configuration_buffer, configuration_len);
        }          
    }           
    else
    {
        printf("Refusing to write %s to flash as RAM and flash copies are identical\n", filename);
    }

    // check for collision
    if (*((uint16_t *)((uint8_t *)configuration_buffer + conversion_table[row].crc_offset)) != crc_buffer((uint8_t *)configuration_buffer, conversion_table[row].crc_offset))
    {
        // config was updated by another task after we computed the crc and possibly before we wrote to flash
        printf("Configuration update occured while writing %s to flash, will retry\n", filename);
        
        config_changed();

        err = -1;
    }          
     


    return(err);
}

/*!
 * \brief Compare flash and RAM copies of configuration
 * 
 * \return 0 = no difference, 1 = difference
 */
bool config_compare_flash_ram(char *filename, void *configuration_buffer, size_t configuration_len, bool stop_at_first_difference, bool print_differences)
{
    int i;
    bool difference_found = false;
    char *config_location_in_flash = NULL;

    config_location_in_flash = config_get_flash_location(filename);

    if (config_location_in_flash)
    {
        if (print_differences)
        {
            for (i=0; i<configuration_len; i++)
            {
                if (config_location_in_flash[i] != ((char *)configuration_buffer)[i])
                {
                    if (!difference_found)
                    {
                        // printf headings
                        printf("     offset\tflash\tram\n");
                    }

                    // print difference
                    printf("%08x:\t%02x \t%02x\n", i, config_location_in_flash[i], ((char *)configuration_buffer)[i]);
                    
                    difference_found = true;

                    if (stop_at_first_difference)
                    {
                        break;
                    }
                }
            }
        }
        else
        {
            if (memcmp(config_location_in_flash, ((char *)configuration_buffer), configuration_len))
            {
                printf("config_compare_flash_ram: memcmp() found difference.  flash location = %p\n", config_location_in_flash);
                difference_found = true;
            }
        }
    }
    else
    {
        printf("config_compare_flash_ram: DEFAULTING TO DIFFERENCE FOUND\n");
        difference_found = true;
    }
    
    return(difference_found);
}



