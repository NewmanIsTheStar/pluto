/*!
 * @file shared_data.h
 * @brief Unified thread-safe accessors and scope guards for pointer-based CONFIG
 *        structs (`sys`, `app`) and static WEB structs (`sys_web`, `app_web`).
 */

#ifndef SHARED_DATA_H
#define SHARED_DATA_H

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

extern SemaphoreHandle_t sys_cfg_mutex;
extern SemaphoreHandle_t app_cfg_mutex;
extern SemaphoreHandle_t sys_web_mutex;
extern SemaphoreHandle_t app_web_mutex;

bool shared_data_locks_init(void);

/* =========================================================================
 * Generic Scope Guards (these work for any Mutex)
 * ========================================================================= */

#define WITH_MUTEX(mtx, timeout) \
    for (BaseType_t _locked = ((mtx) != NULL) ? xSemaphoreTake((mtx), (timeout)) : pdFALSE; \
         _locked == pdTRUE; \
         xSemaphoreGive((mtx)), _locked = pdFALSE)

static inline void _generic_mutex_cleanup(SemaphoreHandle_t *mtx)
{
    if (mtx != NULL && *mtx != NULL) {
        xSemaphoreGive(*mtx);
    }
}

static inline SemaphoreHandle_t _generic_mutex_acquire(SemaphoreHandle_t mtx, TickType_t timeout)
{
    return (mtx != NULL && xSemaphoreTake(mtx, timeout) == pdTRUE) ? mtx : NULL;
}

#define MUTEX_GUARD(mtx, timeout) \
    SemaphoreHandle_t _guard_##__LINE__ __attribute__((cleanup(_generic_mutex_cleanup), unused)) = \
        _generic_mutex_acquire((mtx), (timeout))

/* =========================================================================
 * Generic Type-Safe Accessors (Accepts Any Struct Pointer `ptr_expr`)
 * ========================================================================= */

/*!
 * @brief Reads a scalar field from `(ptr_expr)->field` under `mtx`.
 */
#define SHARED_READ_FIELD(mtx, ptr_expr, field, default_val, timeout) ({             \
    __typeof__((ptr_expr)->field) _val = (default_val);                             \
    if ((mtx) != NULL && xSemaphoreTake((mtx), (timeout)) == pdTRUE) {              \
        __typeof__(ptr_expr) _p = (ptr_expr);                                       \
        if (_p != NULL) {                                                           \
            _val = _p->field;                                                       \
        }                                                                           \
        xSemaphoreGive((mtx));                                                      \
    }                                                                               \
    _val;                                                                           \
})

/*!
 * @brief Writes a scalar field to `(ptr_expr)->field` under `mtx`.
 */
#define SHARED_WRITE_FIELD(mtx, ptr_expr, field, new_val, timeout) ({                \
    bool _ok = false;                                                               \
    if ((mtx) != NULL && xSemaphoreTake((mtx), (timeout)) == pdTRUE) {              \
        __typeof__(ptr_expr) _p = (ptr_expr);                                       \
        if (_p != NULL) {                                                           \
            _p->field = (new_val);                                                  \
            _ok = true;                                                             \
        }                                                                           \
        xSemaphoreGive((mtx));                                                      \
    }                                                                               \
    _ok;                                                                            \
})

/*!
 * @brief Atomically increments a numeric field (`+= delta`) under `mtx` and returns new value.
 */
#define SHARED_ADD_FIELD(mtx, ptr_expr, field, delta, timeout) ({                    \
    __typeof__((ptr_expr)->field) _val = 0;                                         \
    if ((mtx) != NULL && xSemaphoreTake((mtx), (timeout)) == pdTRUE) {              \
        __typeof__(ptr_expr) _p = (ptr_expr);                                       \
        if (_p != NULL) {                                                           \
            _p->field += (delta);                                                   \
            _val = _p->field;                                                       \
        }                                                                           \
        xSemaphoreGive((mtx));                                                      \
    }                                                                               \
    _val;                                                                           \
})

/*!
 * @brief Copies a char array field (including 2D array rows like `time_server[i]`) safely.
 */
#define SHARED_READ_STR(mtx, ptr_expr, field, dest_buf, timeout) ({                  \
    bool _ok = false;                                                               \
    if ((dest_buf) != NULL && sizeof(dest_buf) > 0) {                               \
        (dest_buf)[0] = '\0';                                                       \
        if ((mtx) != NULL && xSemaphoreTake((mtx), (timeout)) == pdTRUE) {          \
            __typeof__(ptr_expr) _p = (ptr_expr);                                   \
            if (_p != NULL) {                                                       \
                strncpy((dest_buf), _p->field, sizeof(dest_buf) - 1);               \
                (dest_buf)[sizeof(dest_buf) - 1] = '\0';                            \
                _ok = true;                                                         \
            }                                                                       \
            xSemaphoreGive((mtx));                                                  \
        }                                                                           \
    }                                                                               \
    _ok;                                                                            \
})

/*!
 * @brief Writes a NUL-terminated string into a char array field safely.
 */
#define SHARED_WRITE_STR(mtx, ptr_expr, field, src_str, timeout) ({                  \
    bool _ok = false;                                                               \
    if ((src_str) != NULL && (mtx) != NULL &&                                       \
        xSemaphoreTake((mtx), (timeout)) == pdTRUE) {                               \
        __typeof__(ptr_expr) _p = (ptr_expr);                                       \
        if (_p != NULL) {                                                           \
            strncpy(_p->field, (src_str), sizeof(_p->field) - 1);                   \
            _p->field[sizeof(_p->field) - 1] = '\0';                                \
            _ok = true;                                                             \
        }                                                                           \
        xSemaphoreGive((mtx));                                                      \
    }                                                                               \
    _ok;                                                                            \
})

/*!
 * @brief Copies an entire struct or fixed-size sub-array (e.g. `mac` or `gpio_default`) safely.
 */
#define SHARED_GET_COPY(mtx, ptr_expr, dest_ptr, timeout) ({                         \
    bool _ok = false;                                                               \
    if ((dest_ptr) != NULL && (mtx) != NULL &&                                      \
        xSemaphoreTake((mtx), (timeout)) == pdTRUE) {                               \
        __typeof__(ptr_expr) _p = (ptr_expr);                                       \
        if (_p != NULL) {                                                           \
            memcpy((dest_ptr), _p, sizeof(*(dest_ptr)));                            \
            _ok = true;                                                             \
        }                                                                           \
        xSemaphoreGive((mtx));                                                      \
    }                                                                               \
    _ok;                                                                            \
})

/*!
 * @brief Atomically replaces a heap-allocated config pointer and outputs the old pointer.  TODO: Careful review needed!
 */
#define SHARED_REPLACE_PTR(mtx, target_ptr, new_ptr, old_out_ptr, timeout) ({        \
    bool _ok = false;                                                               \
    if ((mtx) != NULL && xSemaphoreTake((mtx), (timeout)) == pdTRUE) {              \
    typeof(target_ptr) _prev = (target_ptr);                                        \
    (target_ptr) = (new_ptr);                                                       \
    xSemaphoreGive((mtx));                                                          \
    if ((old_out_ptr) != NULL) {                                                    \
    *(old_out_ptr) = _prev;                                                         \
    }                                                                               \
    _ok = true;                                                                     \
    }                                                                               \
    _ok;                                                                            \
    })                                                                              \

/* =========================================================================
   Domain Convenience Wrappers (Clean Call-Site Ergonomics)
• ========================================================================= */

    /* --- SYSTEM_CONFIG_T *sys --- */
#define SYS_CFG_READ(field, def) SHARED_READ_FIELD(sys_cfg_mutex, sys, field, (def), portMAX_DELAY)
#define SYS_CFG_WRITE(field, val) SHARED_WRITE_FIELD(sys_cfg_mutex, sys, field, (val), portMAX_DELAY)
#define SYS_CFG_READ_STR(field, buf) SHARED_READ_STR(sys_cfg_mutex, sys, field, (buf), portMAX_DELAY)
#define SYS_CFG_WRITE_STR(field, str) SHARED_WRITE_STR(sys_cfg_mutex, sys, field, (str), portMAX_DELAY)
#define SYS_CFG_COPY(dest_ptr) SHARED_GET_COPY(sys_cfg_mutex, sys, (dest_ptr), portMAX_DELAY)
#define SYS_CFG_SWAP(new_p, old_out) SHARED_REPLACE_PTR(sys_cfg_mutex, sys, (new_p), (old_out), portMAX_DELAY)

/* --- APP_CONFIG_T *app --- */
#define APP_CFG_READ(field, def) SHARED_READ_FIELD(app_cfg_mutex, app, field, (def), portMAX_DELAY)
#define APP_CFG_WRITE(field, val) SHARED_WRITE_FIELD(app_cfg_mutex, app, field, (val), portMAX_DELAY)
#define APP_CFG_READ_STR(field, buf) SHARED_READ_STR(app_cfg_mutex, app, field, (buf), portMAX_DELAY)
#define APP_CFG_WRITE_STR(field, str) SHARED_WRITE_STR(app_cfg_mutex, app, field, (str), portMAX_DELAY)
#define APP_CFG_COPY(dest_ptr) SHARED_GET_COPY(app_cfg_mutex, app, (dest_ptr), portMAX_DELAY)
#define APP_CFG_SWAP(new_p, old_out) SHARED_REPLACE_PTR(app_cfg_mutex, app, (new_p), (old_out), portMAX_DELAY)

/* --- SYS_WEB_VARIABLES_T sys_web (passes &sys_web) --- */
#define SYS_WEB_READ(field, def) SHARED_READ_FIELD(sys_web_mutex, &sys_web, field, (def), portMAX_DELAY)
#define SYS_WEB_WRITE(field, val) SHARED_WRITE_FIELD(sys_web_mutex, &sys_web, field, (val), portMAX_DELAY)
#define SYS_WEB_INC(field) SHARED_ADD_FIELD(sys_web_mutex, &sys_web, field, 1, portMAX_DELAY)
#define SYS_WEB_READ_STR(field, buf) SHARED_READ_STR(sys_web_mutex, &sys_web, field, (buf), portMAX_DELAY)
#define SYS_WEB_WRITE_STR(field, str) SHARED_WRITE_STR(sys_web_mutex, &sys_web, field, (str), portMAX_DELAY)
#define SYS_WEB_COPY(dest_ptr) SHARED_GET_COPY(sys_web_mutex, &sys_web, (dest_ptr), portMAX_DELAY)

/* --- APP_WEB_VARIABLES_T app_web (passes &app_web) --- */
#define APP_WEB_READ(field, def) SHARED_READ_FIELD(app_web_mutex, &app_web, field, (def), portMAX_DELAY)
#define APP_WEB_WRITE(field, val) SHARED_WRITE_FIELD(app_web_mutex, &app_web, field, (val), portMAX_DELAY)
#define APP_WEB_READ_STR(field, buf) SHARED_READ_STR(app_web_mutex, &app_web, field, (buf), portMAX_DELAY)
#define APP_WEB_WRITE_STR(field, str) SHARED_WRITE_STR(app_web_mutex, &app_web, field, (str), portMAX_DELAY)
#define APP_WEB_COPY(dest_ptr) SHARED_GET_COPY(app_web_mutex, &app_web, (dest_ptr), portMAX_DELAY)

#endif /* SHARED_DATA_H */

/*
### Examples:

1. **Setting a string in a shared sys_web data structure:**

   char ts[sizeof(sys_web.watchdog_timestring)];
   get_timestamp(ts, sizeof(ts), false, true);
   SYS_WEB_WRITE_STR(watchdog_timestring, ts);

2. Incrementing network failure counters atomically from any task:

       SYS_WEB_INC(bind_failures);

3. Reading/writing 2D string arrays (time_server[4][32] or led_strip_remote_ip[6][32]):

       char ntp_host[32];
       SYS_CFG_READ_STR(time_server[0], ntp_host);
       APP_CFG_WRITE_STR(led_strip_remote_ip[2], "192.168.1.55");

       Note: the macro substitutes field directly into _p->field, indexed sub-arrays work automatically:
    
4. Reading double latitude / double longitude safely:

        SYS_CFG_READ(latitude, 0.0) 

        Note: On ARM Cortex-M33, double is 64-bit (8 bytes), which is not hardware-atomic across two 32-bit loads. 
        Using the mutext protected macro prevents torn 64-bit reads if a task updates coordinates while another reads them.

5. Swapping APP_CONFIG_T *app or SYSTEM_CONFIG_T *sys on config reload:

       APP_CONFIG_T *new_app = pvPortMalloc(sizeof(APP_CONFIG_T));
       // ... load from flash and verify CRC ...
       APP_CONFIG_T *old_app = NULL;
       if (APP_CFG_SWAP(new_app, &old_app) && old_app != NULL) 
       {
           vPortFree(old_app);
       }
*/