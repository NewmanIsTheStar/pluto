/**
 * Copyright (c) 2024 NewmanIsTheStar
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

// ACRONYMS
// MOD = Minute of Day  :: range 0 to 1439 where 0 = midnight
// MOW = Minute of Week :: range 0 to 10079 where 0 = midnight on the first day of the week (user configurable as either Sunday or Monday)

#define _GNU_SOURCE
#include "lwip/sockets.h"
#include "FreeRTOS.h"
#include "task.h"
#include "calendar.h"


// global variable
volatile uint32_t unix_time = 0;

// static variables
static uint32_t unix_time_delta_in_ticks = 0;
static uint32_t sntp_update_counter = 0;


/*!
 * \brief Set fake RTC -- called by lwip sntp code when a time update is received
 *
 */
#include "FreeRTOS.h"
#include "task.h"
#include <stdint.h>
#include <stdbool.h>



int8_t rtc_set_datetime(uint32_t sec)
{
    taskENTER_CRITICAL();

    uint32_t current = unix_time;

    if (sec >= current)
    {
        __atomic_store_n(&unix_time, sec, __ATOMIC_RELAXED);
        unix_time_delta_in_ticks = 0;
    }
    else
    {
        uint32_t diff_sec = current - sec;

        // Check in seconds first to prevent uint32_t overflow when multiplying by 1000
        if (diff_sec > 60)
        {
            __atomic_store_n(&unix_time, sec, __ATOMIC_RELAXED);
            unix_time_delta_in_ticks = 0;
        }
        else
        {
            unix_time_delta_in_ticks = diff_sec * 1000;
        }
    }

    sntp_update_counter++;

    taskEXIT_CRITICAL();

    return 1;
}

uint32_t rtc_update(void)
{
    static TickType_t last_tick = 0;
    static bool initialized = false;

    TickType_t current_tick = xTaskGetTickCount();

    if (!initialized)
    {
        last_tick = current_tick;
        initialized = true;
        return 0;
    }

    taskENTER_CRITICAL();

    TickType_t elapsed = current_tick - last_tick;

    // Shave up to 100 ms per update when elapsed > 200 ms
    if (unix_time_delta_in_ticks > 0 && elapsed > 200)
    {
        uint32_t shave = (unix_time_delta_in_ticks > 100) ? 100 : unix_time_delta_in_ticks;
        elapsed -= shave;
        last_tick += shave; // Consume the shaved ticks so they aren't re-counted next call
        unix_time_delta_in_ticks -= shave;
    }

    uint32_t inc_sec = elapsed / 1000;
    if (inc_sec > 0)
    {
        last_tick += inc_sec * 1000;
        __atomic_fetch_add(&unix_time, inc_sec, __ATOMIC_RELAXED);
    }

    uint32_t remaining_delta = unix_time_delta_in_ticks;

    taskEXIT_CRITICAL();

    return remaining_delta;
}


/*!
 * \brief Get seconds part of the current real time
 *
 * \param[out]   dow day of week, 0-6 where 0 = Sunday  
 * 
 * \param[out]   mod minute of day, 0 - 1439    
 * 
 * \return 0-59 on success or 0 if unable to read rtc
 */
int8_t rtc_get_datetime(datetime_t *date)
{
   struct tm * timeinfo;
   time_t t;

   t = unix_time; // TODO make atomic

	timeinfo = gmtime(&t);

	memset(date, 0, sizeof(datetime_t));
	date->sec = timeinfo->tm_sec;
	date->min = timeinfo->tm_min;
	date->hour = timeinfo->tm_hour;
	date->day = timeinfo->tm_mday;
	date->month = timeinfo->tm_mon + 1;
	date->year = timeinfo->tm_year + 1900;

   date->dotw = get_day_of_week(date->month, date->day, date->year);

   return(1);
}


/*!
 * \brief check sntp is receiving updates
 *
 */
bool sntp_alive(void)
{
   bool alive = true;
   static long int poll_counter = 0;
   static long int last_sntp_update_counter= 0;
   
   poll_counter++;

   if (sntp_update_counter != last_sntp_update_counter)
   {
      printf("sntp updates: %d @ poll number %d\n", sntp_update_counter, poll_counter);
      // an sntp update has occured since the last poll so reset counter
      poll_counter = 0;
      last_sntp_update_counter = sntp_update_counter;
   }
   else if (poll_counter > 60*60*24)
   {
      alive = false;
   }

   return(alive);
}

/*!
 * \brief Get seconds part of the current real time
 *
 * \param[out]   dow day of week, 0-6 where 0 = Sunday  
 * 
 * \param[out]   mod minute of day, 0 - 1439    
 * 
 * \return 0-59 on success or 0 if unable to read rtc
 */
int8_t get_real_time_clock_seconds(void)
{
   datetime_t date;

   date.sec = 0;
   rtc_get_datetime(&date);

   return(date.sec);
}

/*!
 * \brief Used by lwip sntp application to set the rtc 
 *
 * \param sec time in seconds since epoch (1970)
 *
 * \return nothing
 */
void setTimeSec(uint32_t sec)
{
	#ifdef FAKE_RTC
	rtc_set_datetime(sec);
	#else
	datetime_t date;
	struct tm * timeinfo;
	time_t t;
    time_t offset_hours = 0;
    time_t offset_minutes = 0;
    

    // offset from UTC
    t = sec + (60 * 60 * offset_hours) + offset_minutes* 60;

	timeinfo = gmtime(&t);

	memset(&date, 0, sizeof(date));
	date.sec = timeinfo->tm_sec;
	date.min = timeinfo->tm_min;
	date.hour = timeinfo->tm_hour;
	date.day = timeinfo->tm_mday;
	date.month = timeinfo->tm_mon + 1;
	date.year = timeinfo->tm_year + 1900;

    date.dotw = get_day_of_week(date.month, date.day, date.year);
    //printf(">>>>>>>>>>>>>>>>>>>>>>>>>>>>>SETTING RTC to: year = %u month = %u day = %u hour = %u min = %u sec = %u\n", date.year, date.month, date.day, date.hour, date.min, date.sec);

	rtc_set_datetime (&date);
	#endif
}