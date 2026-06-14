/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_err.h"
#include "esp_check.h"
#include "driver/i2c_master.h"
#include "esp_board_device.h"
#include "esp_board_periph.h"
#include "gen_board_device_custom.h"
#include "bq27220_fuel_gauge.h"

static const char *TAG = "BQ27220_FUEL_GAUGE";

/* BQ27220 I2C address (7-bit) */
#define BQ27220_I2C_ADDR  0x55

/* BQ27220 Standard Commands */
#define BQ27220_CMD_CONTROL           0x00
#define BQ27220_CMD_AT_RATE           0x02
#define BQ27220_CMD_AT_RATE_TIME_TO_EMPTY 0x04
#define BQ27220_CMD_TEMPERATURE       0x06
#define BQ27220_CMD_VOLTAGE           0x08
#define BQ27220_CMD_BATTERY_STATUS    0x0A
#define BQ27220_CMD_CURRENT           0x0C
#define BQ27220_CMD_REMAINING_CAPACITY 0x10
#define BQ27220_CMD_FULL_CHARGE_CAPACITY 0x12
#define BQ27220_CMD_AVERAGE_CURRENT   0x14
#define BQ27220_CMD_TIME_TO_EMPTY     0x16
#define BQ27220_CMD_TIME_TO_FULL      0x18
#define BQ27220_CMD_STANDBY_CURRENT   0x1A
#define BQ27220_CMD_STANDBY_TIME_TO_EMPTY 0x1C
#define BQ27220_CMD_MAX_LOAD_CURRENT  0x1E
#define BQ27220_CMD_MAX_LOAD_TIME_TO_EMPTY 0x20
#define BQ27220_CMD_RAW_COULOMB_COUNT 0x22
#define BQ27220_CMD_AVERAGE_POWER     0x24
#define BQ27220_CMD_INTERNAL_TEMPERATURE 0x28
#define BQ27220_CMD_CYCLE_COUNT       0x2A
#define BQ27220_CMD_STATE_OF_CHARGE   0x2C
#define BQ27220_CMD_STATE_OF_HEALTH   0x2E
#define BQ27220_CMD_CHARGING_VOLTAGE  0x30
#define BQ27220_CMD_CHARGING_CURRENT  0x32
#define BQ27220_CMD_DESIGN_CAPACITY   0x3C
#define BQ27220_CMD_DESIGN_ENERGY     0x3E

/* Control Sub-commands */
#define BQ27220_CTRL_DEVICE_TYPE      0x0001
#define BQ27220_CTRL_FW_VERSION       0x0002
#define BQ27220_CTRL_HW_VERSION       0x0003
#define BQ27220_CTRL_CHECKSUM         0x0005

typedef struct {
    i2c_master_dev_handle_t i2c_handle;
    uint8_t i2c_addr;
} bq27220_handle_t;

static esp_err_t bq27220_read_word(i2c_master_dev_handle_t handle, uint8_t cmd, uint16_t *value)
{
    uint8_t data[2] = {0};
    esp_err_t err = i2c_master_transmit_receive(handle, &cmd, 1, data, 2, 1000);
    if (err == ESP_OK) {
        *value = (uint16_t)(data[1] << 8) | data[0];
    }
    return err;
}

static esp_err_t bq27220_write_word(i2c_master_dev_handle_t handle, uint8_t cmd, uint16_t value)
{
    uint8_t data[3] = {cmd, value & 0xFF, (value >> 8) & 0xFF};
    return i2c_master_transmit(handle, data, sizeof(data), 1000);
}

esp_err_t bq27220_get_battery_state(void *device_handle, bq27220_battery_state_t *state)
{
    ESP_RETURN_ON_FALSE(device_handle != NULL && state != NULL, ESP_ERR_INVALID_ARG, TAG, "Invalid arguments");

    bq27220_handle_t *handle = (bq27220_handle_t *)device_handle;
    esp_err_t err;

    /* Try to read voltage - if successful, battery is present */
    uint16_t voltage = 0;
    err = bq27220_read_word(handle->i2c_handle, BQ27220_CMD_VOLTAGE, &voltage);
    if (err == ESP_OK && voltage > 0) {
        state->is_present = true;
        state->has_voltage_mv = true;
        state->voltage_mv = voltage;
    } else {
        state->is_present = false;
        state->has_voltage_mv = false;
    }

    /* Read State of Charge (percentage) */
    uint16_t soc = 0;
    err = bq27220_read_word(handle->i2c_handle, BQ27220_CMD_STATE_OF_CHARGE, &soc);
    if (err == ESP_OK && soc <= 100) {
        state->has_percentage = true;
        state->percentage = (uint8_t)soc;
    } else {
        state->has_percentage = false;
    }

    /* Read temperature (in 0.1K units) */
    uint16_t temp = 0;
    err = bq27220_read_word(handle->i2c_handle, BQ27220_CMD_TEMPERATURE, &temp);
    if (err == ESP_OK) {
        state->has_temperature_k = true;
        state->temperature_k = temp;
    } else {
        state->has_temperature_k = false;
    }

    /* Read remaining capacity */
    uint16_t remaining_cap = 0;
    err = bq27220_read_word(handle->i2c_handle, BQ27220_CMD_REMAINING_CAPACITY, &remaining_cap);
    if (err == ESP_OK) {
        state->has_remaining_capacity_mah = true;
        state->remaining_capacity_mah = remaining_cap;
    } else {
        state->has_remaining_capacity_mah = false;
    }

    /* Read full charge capacity */
    uint16_t full_cap = 0;
    err = bq27220_read_word(handle->i2c_handle, BQ27220_CMD_FULL_CHARGE_CAPACITY, &full_cap);
    if (err == ESP_OK) {
        state->has_full_charge_capacity_mah = true;
        state->full_charge_capacity_mah = full_cap;
    } else {
        state->has_full_charge_capacity_mah = false;
    }

    /* Read average current (signed) */
    uint16_t avg_current_raw = 0;
    err = bq27220_read_word(handle->i2c_handle, BQ27220_CMD_AVERAGE_CURRENT, &avg_current_raw);
    if (err == ESP_OK) {
        state->has_average_current_ma = true;
        state->average_current_ma = (int16_t)avg_current_raw;
    } else {
        state->has_average_current_ma = false;
    }

    /* Read State of Health */
    uint16_t soh = 0;
    err = bq27220_read_word(handle->i2c_handle, BQ27220_CMD_STATE_OF_HEALTH, &soh);
    if (err == ESP_OK) {
        state->has_state_of_health = true;
        state->state_of_health = (uint8_t)(soh & 0xFF);
    } else {
        state->has_state_of_health = false;
    }

    return ESP_OK;
}

int bq27220_fuel_gauge_init(void *config, int cfg_size, void **device_handle)
{
    ESP_LOGI(TAG, "Initializing BQ27220 fuel gauge");
    dev_custom_bq27220_fuel_gauge_config_t *fuel_gauge_cfg = (dev_custom_bq27220_fuel_gauge_config_t *)config;

    if (strcmp(fuel_gauge_cfg->chip, "bq27220") != 0) {
        ESP_LOGE(TAG, "Unsupported fuel gauge chip: %s", fuel_gauge_cfg->chip);
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = ESP_OK;

    err = esp_board_periph_init(fuel_gauge_cfg->peripheral_name);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to init fuel gauge peripheral");
        return err;
    }

    i2c_master_bus_handle_t i2c_master_handle = NULL;
    err = esp_board_periph_get_handle(fuel_gauge_cfg->peripheral_name, (void **)&i2c_master_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get i2c handle");
        return err;
    }

    bq27220_handle_t *handle = calloc(1, sizeof(bq27220_handle_t));
    if (handle == NULL) {
        ESP_LOGE(TAG, "Failed to allocate fuel gauge handle");
        return ESP_ERR_NO_MEM;
    }

    handle->i2c_addr = fuel_gauge_cfg->i2c_addr;

    const i2c_device_config_t bq27220_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = handle->i2c_addr,
        .scl_speed_hz = fuel_gauge_cfg->frequency,
    };
    err = i2c_master_bus_add_device(i2c_master_handle, &bq27220_config, &handle->i2c_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to add BQ27220 device to I2C bus");
        free(handle);
        return err;
    }

    /* Verify communication by reading device type */
    uint16_t device_type = 0;
    err = bq27220_write_word(handle->i2c_handle, BQ27220_CMD_CONTROL, BQ27220_CTRL_DEVICE_TYPE);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Failed to send control command");
    }

    vTaskDelay(pdMS_TO_TICKS(10));

    err = bq27220_read_word(handle->i2c_handle, BQ27220_CMD_CONTROL, &device_type);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "BQ27220 device type: 0x%04X", device_type);
    } else {
        ESP_LOGW(TAG, "Could not read device type, continuing anyway");
    }

    *device_handle = handle;
    ESP_LOGI(TAG, "BQ27220 fuel gauge initialized successfully");

    return ESP_OK;
}

int bq27220_fuel_gauge_deinit(void *device_handle)
{
    if (device_handle == NULL) {
        ESP_LOGW(TAG, "Fuel gauge device handle is NULL");
        return ESP_ERR_INVALID_ARG;
    }

    bq27220_handle_t *handle = (bq27220_handle_t *)device_handle;
    esp_err_t err = i2c_master_bus_rm_device(handle->i2c_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to remove BQ27220 device from I2C bus");
    }
    free(handle);
    return ESP_OK;
}

CUSTOM_DEVICE_IMPLEMENT(bq27220_fuel_gauge, bq27220_fuel_gauge_init, bq27220_fuel_gauge_deinit);
