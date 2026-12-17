/*!
 * @file shared_data.c
 * @brief Unified thread-safe accessors and scope guards for pointer-based CONFIG
 *        structs (`sys`, `app`) and static WEB structs (`sys_web`, `app_web`).
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "FreeRTOS.h"
#include "semphr.h"

#include "system_config.h"
#include "system_web.h"
#include "application_config.h"
#include "application_web.h"

// extern SYSTEM_CONFIG_T     *sys;
// extern APP_CONFIG_T        *app;
extern SYS_WEB_VARIABLES_T  sys_web;
extern APP_WEB_VARIABLES_T  app_web;

// one mutex for each shared data structure
SemaphoreHandle_t sys_cfg_mutex;
SemaphoreHandle_t app_cfg_mutex;
SemaphoreHandle_t sys_web_mutex;
SemaphoreHandle_t app_web_mutex;

bool shared_data_locks_init(void)
{
    if (sys_cfg_mutex == NULL) sys_cfg_mutex = xSemaphoreCreateMutex();
    if (app_cfg_mutex == NULL) app_cfg_mutex = xSemaphoreCreateMutex();
    if (sys_web_mutex == NULL) sys_web_mutex = xSemaphoreCreateMutex();
    if (app_web_mutex == NULL) app_web_mutex = xSemaphoreCreateMutex();

    return (sys_cfg_mutex != NULL && app_cfg_mutex != NULL &&
            sys_web_mutex != NULL && app_web_mutex != NULL);
}

