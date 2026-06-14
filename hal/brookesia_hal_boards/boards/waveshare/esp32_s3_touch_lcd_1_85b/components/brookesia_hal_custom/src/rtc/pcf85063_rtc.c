/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_err.h"
#include "esp_check.h"
#include "driver/i2c_master.h"
#include "esp_board_device.h"
#include "esp_board_periph.h"
#include "gen_board_device_custom.h"
#include "rtc/pcf85063_rtc.h"

static const char *TAG = "PCF85063_RTC";

/* PCF85063 I2C address (7-bit) */
#define PCF85063_I2C_ADDR  0x51

/* PCF85063 Register Addresses */
#define PCF85063_REG_CONTROL_1       0x00
#define PCF85063_REG_CONTROL_2       0x01
#define PCF85063_REG_OFFSET          0x02
#define PCF85063_REG_RAM_BYTE        0x03
#define PCF85063_REG_SECONDS         0x04
#define PCF85063_REG_MINUTES         0x05
#define PCF85063_REG_HOURS           0x06
#define PCF85063_REG_DAYS            0x07
#define PCF85063_REG_WEEKDAYS        0x08
#define PCF85063_REG_MONTHS          0x09
#define PCF85063_REG_YEARS           0x0A
#define PCF85063_REG_SECOND_ALARM    0x0B
#define PCF85063_REG_MINUTE_ALARM    0x0C
#define PCF85063_REG_HOUR_ALARM      0x0D
#define PCF85063_REG_DAY_ALARM       0x0E
#define PCF85063_REG_WEEKDAY_ALARM   0x0F
#define PCF85063_REG_TIMER_VALUE     0x10
#define PCF85063_REG_TIMER_MODE      0x11

/* CONTROL_1 bits */
#define PCF85063_CTRL1_STOP          (1 << 5)
#define PCF85063_CTRL1_12_24         (1 << 1)

/* CONTROL_2 bits */
#define PCF85063_CTRL2_ALARM_AIE     (1 << 7)
#define PCF85063_CTRL2_ALARM_AF      (1 << 6)
#define PCF85063_CTRL2_MI            (1 << 5)
#define PCF85063_CTRL2_HMI           (1 << 4)
#define PCF85063_CTRL2_TF            (1 << 3)
#define PCF85063_CTRL2_COF           (0x07)

/* ALARM bits */
#define PCF85063_ALARM_ENABLE        (1 << 7)

/* TIMER_MODE bits */
#define PCF85063_TIMER_TE            (1 << 7)
#define PCF85063_TIMER_TI_TP         (1 << 6)
#define PCF85063_TIMER_TCF           (0x07)

typedef struct {
    i2c_master_dev_handle_t i2c_handle;
    uint8_t i2c_addr;
} pcf85063_handle_t;

static uint8_t bcd_to_dec(uint8_t bcd)
{
    return ((bcd >> 4) * 10) + (bcd & 0x0F);
}

static uint8_t dec_to_bcd(uint8_t dec)
{
    return ((dec / 10) << 4) | (dec % 10);
}

static esp_err_t pcf85063_read_reg(pcf85063_handle_t *handle, uint8_t reg, uint8_t *value)
{
    return i2c_master_transmit_receive(handle->i2c_handle, &reg, 1, value, 1, 1000);
}

static esp_err_t pcf85063_write_reg(pcf85063_handle_t *handle, uint8_t reg, uint8_t value)
{
    uint8_t data[2] = {reg, value};
    return i2c_master_transmit(handle->i2c_handle, data, 2, 1000);
}

static esp_err_t pcf85063_read_regs(pcf85063_handle_t *handle, uint8_t reg, uint8_t *buf, size_t len)
{
    return i2c_master_transmit_receive(handle->i2c_handle, &reg, 1, buf, len, 1000);
}

esp_err_t pcf85063_get_time(void *device_handle, pcf85063_time_t *time)
{
    ESP_RETURN_ON_FALSE(device_handle != NULL && time != NULL, ESP_ERR_INVALID_ARG, TAG, "Invalid arguments");

    pcf85063_handle_t *handle = (pcf85063_handle_t *)device_handle;
    esp_err_t ret;

    uint8_t buf[7];
    ret = pcf85063_read_regs(handle, PCF85063_REG_SECONDS, buf, 7);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read time registers");
        return ret;
    }

    /* Mask out unused bits */
    time->seconds = bcd_to_dec(buf[0] & 0x7F);
    time->minutes = bcd_to_dec(buf[1] & 0x7F);
    time->hours = bcd_to_dec(buf[2] & 0x3F);
    time->days = bcd_to_dec(buf[3] & 0x3F);
    time->weekdays = buf[4] & 0x07;
    time->months = bcd_to_dec(buf[5] & 0x1F);
    time->years = bcd_to_dec(buf[6]);

    return ESP_OK;
}

esp_err_t pcf85063_set_time(void *device_handle, const pcf85063_time_t *time)
{
    ESP_RETURN_ON_FALSE(device_handle != NULL && time != NULL, ESP_ERR_INVALID_ARG, TAG, "Invalid arguments");

    pcf85063_handle_t *handle = (pcf85063_handle_t *)device_handle;
    esp_err_t ret;

    /* Stop RTC */
    uint8_t ctrl1;
    ret = pcf85063_read_reg(handle, PCF85063_REG_CONTROL_1, &ctrl1);
    if (ret != ESP_OK) {
        return ret;
    }
    ret = pcf85063_write_reg(handle, PCF85063_REG_CONTROL_1, ctrl1 | PCF85063_CTRL1_STOP);
    if (ret != ESP_OK) {
        return ret;
    }

    /* Write time registers */
    uint8_t buf[8];
    buf[0] = PCF85063_REG_SECONDS;
    buf[1] = dec_to_bcd(time->seconds);
    buf[2] = dec_to_bcd(time->minutes);
    buf[3] = dec_to_bcd(time->hours);
    buf[4] = dec_to_bcd(time->days);
    buf[5] = time->weekdays & 0x07;
    buf[6] = dec_to_bcd(time->months);
    buf[7] = dec_to_bcd(time->years % 100);

    ret = i2c_master_transmit(handle->i2c_handle, buf, sizeof(buf), 1000);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to write time registers");
        return ret;
    }

    /* Start RTC */
    ret = pcf85063_write_reg(handle, PCF85063_REG_CONTROL_1, ctrl1 & ~PCF85063_CTRL1_STOP);
    if (ret != ESP_OK) {
        return ret;
    }

    return ESP_OK;
}

esp_err_t pcf85063_set_alarm(void *device_handle, const pcf85063_alarm_t *alarm)
{
    ESP_RETURN_ON_FALSE(device_handle != NULL && alarm != NULL, ESP_ERR_INVALID_ARG, TAG, "Invalid arguments");

    pcf85063_handle_t *handle = (pcf85063_handle_t *)device_handle;
    esp_err_t ret;

    /* Write alarm registers */
    uint8_t buf[6];
    buf[0] = PCF85063_REG_SECOND_ALARM;
    buf[1] = (alarm->enable_seconds ? PCF85063_ALARM_ENABLE : 0) | dec_to_bcd(alarm->seconds);
    buf[2] = (alarm->enable_minutes ? PCF85063_ALARM_ENABLE : 0) | dec_to_bcd(alarm->minutes);
    buf[3] = (alarm->enable_hours ? PCF85063_ALARM_ENABLE : 0) | dec_to_bcd(alarm->hours);
    buf[4] = (alarm->enable_days ? PCF85063_ALARM_ENABLE : 0) | dec_to_bcd(alarm->days);
    buf[5] = (alarm->enable_weekdays ? PCF85063_ALARM_ENABLE : 0) | (alarm->weekdays & 0x07);

    ret = i2c_master_transmit(handle->i2c_handle, buf, sizeof(buf), 1000);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to write alarm registers");
        return ret;
    }

    /* Enable alarm interrupt */
    uint8_t ctrl2;
    ret = pcf85063_read_reg(handle, PCF85063_REG_CONTROL_2, &ctrl2);
    if (ret != ESP_OK) {
        return ret;
    }
    ret = pcf85063_write_reg(handle, PCF85063_REG_CONTROL_2, ctrl2 | PCF85063_CTRL2_ALARM_AIE);
    if (ret != ESP_OK) {
        return ret;
    }

    return ESP_OK;
}

esp_err_t pcf85063_clear_alarm_flag(void *device_handle)
{
    ESP_RETURN_ON_FALSE(device_handle != NULL, ESP_ERR_INVALID_ARG, TAG, "Invalid arguments");

    pcf85063_handle_t *handle = (pcf85063_handle_t *)device_handle;
    esp_err_t ret;

    uint8_t ctrl2;
    ret = pcf85063_read_reg(handle, PCF85063_REG_CONTROL_2, &ctrl2);
    if (ret != ESP_OK) {
        return ret;
    }

    /* Clear alarm flag */
    ret = pcf85063_write_reg(handle, PCF85063_REG_CONTROL_2, ctrl2 & ~PCF85063_CTRL2_ALARM_AF);
    if (ret != ESP_OK) {
        return ret;
    }

    return ESP_OK;
}

esp_err_t pcf85063_is_alarm_triggered(void *device_handle, bool *triggered)
{
    ESP_RETURN_ON_FALSE(device_handle != NULL && triggered != NULL, ESP_ERR_INVALID_ARG, TAG, "Invalid arguments");

    pcf85063_handle_t *handle = (pcf85063_handle_t *)device_handle;
    esp_err_t ret;

    uint8_t ctrl2;
    ret = pcf85063_read_reg(handle, PCF85063_REG_CONTROL_2, &ctrl2);
    if (ret != ESP_OK) {
        return ret;
    }

    *triggered = (ctrl2 & PCF85063_CTRL2_ALARM_AF) != 0;

    return ESP_OK;
}

time_t pcf85063_time_to_epoch(const pcf85063_time_t *time)
{
    struct tm t = {0};
    t.tm_sec = time->seconds;
    t.tm_min = time->minutes;
    t.tm_hour = time->hours;
    t.tm_mday = time->days;
    t.tm_mon = time->months - 1;
    t.tm_year = time->years + 100;  /* Years since 1900 */
    t.tm_isdst = -1;

    return mktime(&t);
}

void pcf85063_epoch_to_time(time_t epoch, pcf85063_time_t *time)
{
    struct tm *t = localtime(&epoch);
    time->seconds = t->tm_sec;
    time->minutes = t->tm_min;
    time->hours = t->tm_hour;
    time->days = t->tm_mday;
    time->weekdays = t->tm_wday;
    time->months = t->tm_mon + 1;
    time->years = t->tm_year - 100;
}

int pcf85063_rtc_init(void *config, int cfg_size, void **device_handle)
{
    ESP_LOGI(TAG, "Initializing PCF85063 RTC");
    dev_custom_pcf85063_rtc_config_t *rtc_cfg = (dev_custom_pcf85063_rtc_config_t *)config;

    if (strcmp(rtc_cfg->chip, "pcf85063") != 0) {
        ESP_LOGE(TAG, "Unsupported RTC chip: %s", rtc_cfg->chip);
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = ESP_OK;

    err = esp_board_periph_init(rtc_cfg->peripheral_name);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to init RTC peripheral");
        return err;
    }

    i2c_master_bus_handle_t i2c_master_handle = NULL;
    err = esp_board_periph_get_handle(rtc_cfg->peripheral_name, (void **)&i2c_master_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get i2c handle");
        return err;
    }

    pcf85063_handle_t *handle = calloc(1, sizeof(pcf85063_handle_t));
    if (handle == NULL) {
        ESP_LOGE(TAG, "Failed to allocate RTC handle");
        return ESP_ERR_NO_MEM;
    }

    handle->i2c_addr = rtc_cfg->i2c_addr;

    const i2c_device_config_t pcf85063_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = handle->i2c_addr,
        .scl_speed_hz = rtc_cfg->frequency,
    };
    err = i2c_master_bus_add_device(i2c_master_handle, &pcf85063_config, &handle->i2c_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to add PCF85063 device to I2C bus");
        free(handle);
        return err;
    }

    /* Verify device by reading control register */
    uint8_t ctrl1 = 0;
    err = pcf85063_read_reg(handle, PCF85063_REG_CONTROL_1, &ctrl1);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read control register");
        goto cleanup;
    }

    ESP_LOGI(TAG, "PCF85063 control register: 0x%02X", ctrl1);

    /* Ensure RTC is running */
    if (ctrl1 & PCF85063_CTRL1_STOP) {
        ESP_LOGI(TAG, "Starting RTC");
        err = pcf85063_write_reg(handle, PCF85063_REG_CONTROL_1, ctrl1 & ~PCF85063_CTRL1_STOP);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Failed to start RTC");
            goto cleanup;
        }
    }

    /* Clear any pending alarms */
    err = pcf85063_write_reg(handle, PCF85063_REG_CONTROL_2, 0x00);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Failed to clear alarm flags");
    }

    *device_handle = handle;
    ESP_LOGI(TAG, "PCF85063 RTC initialized successfully");

    return ESP_OK;

cleanup:
    i2c_master_bus_rm_device(handle->i2c_handle);
    free(handle);
    return err;
}

int pcf85063_rtc_deinit(void *device_handle)
{
    if (device_handle == NULL) {
        ESP_LOGW(TAG, "RTC device handle is NULL");
        return ESP_ERR_INVALID_ARG;
    }

    pcf85063_handle_t *handle = (pcf85063_handle_t *)device_handle;
    esp_err_t err = i2c_master_bus_rm_device(handle->i2c_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to remove PCF85063 device from I2C bus");
    }
    free(handle);
    return ESP_OK;
}

CUSTOM_DEVICE_IMPLEMENT(pcf85063_rtc, pcf85063_rtc_init, pcf85063_rtc_deinit);
