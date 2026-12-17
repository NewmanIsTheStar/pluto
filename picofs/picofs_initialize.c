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
#include "pico/flash.h"
#include <hardware/flash.h>
#include "picofs.h"


//prototypes


// external variables
extern PICOFS_FD_T custom_fds[FS_MAX_FILE_DESCRIPTORS];
extern FILE_STATUS_T picofs_files[FS_NUM_FID]; 

// global variable
int tab_completion_sequence = 1;  // used to track changes to filesystem for shell tab-completion
SemaphoreHandle_t picofs_mutex = NULL;
SemaphoreHandle_t crc_mutex = NULL;

//static variables


int picofs_initialize(void)
{
    int err = 0;
    static bool init_fds = true;

    // check file system location is sane
    assert(((int)FS_START)%FS_EXE_BLOCK_SIZE == 0);
    assert(((int)FS_SIZE)%FS_SECTOR_SIZE == 0);

    printf("START = %0x\n", FS_START);
    printf("SIZE  = %0x\n", FS_SIZE);
    printf("END   = %0x\n", FS_END);

    // track file system changes for shell tab-completion of file names
    tab_completion_sequence = 1;

    // zero out all file descriptors once before using file system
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


