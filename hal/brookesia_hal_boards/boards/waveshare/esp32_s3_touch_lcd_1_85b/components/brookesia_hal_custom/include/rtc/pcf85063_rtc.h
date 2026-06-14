/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif  /* __cplusplus */

/**
 * @brief PCF85063 RTC time structure
 */
typedef struct {
    uint8_t seconds;        /* 0-59 */
    uint8_t minutes;        /* 0-59 */
    uint8_t hours;          /* 0-23 */
    uint8_t days;           /* 1-31 */
    uint8_t weekdays;       /* 0-6 (Sunday=0) */
    uint8_t months;         /* 1-12 */
    uint16_t years;         /* 0-99 (offset from 2000) */
} pcf85063_time_t;

/**
 * @brief PCF85063 alarm structure
 */
typedef struct {
    bool enable_seconds;    /* Enable seconds alarm */
    bool enable_minutes;    /* Enable minutes alarm */
    bool enable_hours;      /* Enable hours alarm */
    bool enable_days;       /* Enable days alarm */
    bool enable_weekdays;   /* Enable weekdays alarm */
    uint8_t seconds;        /* 0-59 */
    uint8_t minutes;        /* 0-59 */
    uint8_t hours;          /* 0-23 */
    uint8_t days;           /* 1-31 */
    uint8_t weekdays;       /* 0-6 */
} pcf85063_alarm_t;

/**
 * @brief PCF85063 timer configuration
 */
typedef struct {
    bool enable;            /* Enable timer */
    bool interrupt;         /* Enable interrupt */
    uint16_t value;         /* Timer value */
    uint8_t clock_freq;     /* Timer clock frequency */
} pcf85063_timer_t;

/**
 * @brief Initialize PCF85063 RTC
 *
 * @param[in] config Pointer to device config (dev_custom_pcf85063_rtc_config_t)
 * @param[in] cfg_size Size of config structure
 * @param[out] device_handle Pointer to store device handle
 * @return 0 on success, negative on error
 */
int pcf85063_rtc_init(void *config, int cfg_size, void **device_handle);

/**
 * @brief Deinitialize PCF85063 RTC
 *
 * @param[in] device_handle Device handle from init
 * @return 0 on success, negative on error
 */
int pcf85063_rtc_deinit(void *device_handle);

/**
 * @brief Get current time from RTC
 *
 * @param[in] device_handle Device handle from init
 * @param[out] time Time structure to fill
 * @return ESP_OK on success
 */
esp_err_t pcf85063_get_time(void *device_handle, pcf85063_time_t *time);

/**
 * @brief Set time to RTC
 *
 * @param[in] device_handle Device handle from init
 * @param[in] time Time structure to set
 * @return ESP_OK on success
 */
esp_err_t pcf85063_set_time(void *device_handle, const pcf85063_time_t *time);

/**
 * @brief Set alarm
 *
 * @param[in] device_handle Device handle from init
 * @param[in] alarm Alarm configuration
 * @return ESP_OK on success
 */
esp_err_t pcf85063_set_alarm(void *device_handle, const pcf85063_alarm_t *alarm);

/**
 * @brief Clear alarm flag
 *
 * @param[in] device_handle Device handle from init
 * @return ESP_OK on success
 */
esp_err_t pcf85063_clear_alarm_flag(void *device_handle);

/**
 * @brief Check if alarm is triggered
 *
 * @param[in] device_handle Device handle from init
 * @param[out] triggered Pointer to store alarm status
 * @return ESP_OK on success
 */
esp_err_t pcf85063_is_alarm_triggered(void *device_handle, bool *triggered);

/**
 * @brief Convert PCF85063 time to time_t
 *
 * @param[in] time PCF85063 time structure
 * @return time_t value
 */
time_t pcf85063_time_to_epoch(const pcf85063_time_t *time);

/**
 * @brief Convert time_t to PCF85063 time
 *
 * @param[in] epoch time_t value
 * @param[out] time PCF85063 time structure
 */
void pcf85063_epoch_to_time(time_t epoch, pcf85063_time_t *time);

#ifdef __cplusplus
}
#endif  /* __cplusplus */
