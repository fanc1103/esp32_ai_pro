/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif  /* __cplusplus */

/**
 * @brief BQ27220 fuel gauge battery state
 */
typedef struct {
    bool is_present;                    ///< Whether battery is detected
    bool has_voltage_mv;               ///< Whether voltage reading is valid
    uint32_t voltage_mv;               ///< Battery voltage in mV
    bool has_percentage;               ///< Whether percentage is valid
    uint8_t percentage;                ///< Battery percentage [0-100]
    bool has_temperature_k;            ///< Whether temperature is valid
    uint16_t temperature_k;            ///< Battery temperature in 0.1K units
    bool has_remaining_capacity_mah;   ///< Whether remaining capacity is valid
    uint16_t remaining_capacity_mah;   ///< Remaining capacity in mAh
    bool has_full_charge_capacity_mah; ///< Whether full charge capacity is valid
    uint16_t full_charge_capacity_mah; ///< Full charge capacity in mAh
    bool has_average_current_ma;       ///< Whether average current is valid
    int16_t average_current_ma;        ///< Average current in mA (signed, negative=discharge)
    bool has_state_of_health;          ///< Whether SOH is valid
    uint8_t state_of_health;           ///< State of Health [0-100]
} bq27220_battery_state_t;

/**
 * @brief Initialize BQ27220 fuel gauge
 *
 * @param[in] config Pointer to device config (dev_custom_bq27220_fuel_gauge_config_t)
 * @param[in] cfg_size Size of config structure
 * @param[out] device_handle Pointer to store device handle
 * @return 0 on success, negative on error
 */
int bq27220_fuel_gauge_init(void *config, int cfg_size, void **device_handle);

/**
 * @brief Deinitialize BQ27220 fuel gauge
 *
 * @param[in] device_handle Device handle from init
 * @return 0 on success, negative on error
 */
int bq27220_fuel_gauge_deinit(void *device_handle);

/**
 * @brief Get battery state from BQ27220
 *
 * @param[in] device_handle Device handle from init
 * @param[out] state Battery state structure to fill
 * @return ESP_OK on success
 */
esp_err_t bq27220_get_battery_state(void *device_handle, bq27220_battery_state_t *state);

#ifdef __cplusplus
}
#endif  /* __cplusplus */
