/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "brookesia/hal_custom/macro_configs.h"
#if !BROOKESIA_HAL_CUSTOM_ENABLE_DEBUG_LOG
#   define BROOKESIA_LOG_DISABLE_DEBUG_TRACE 1
#endif
#include "private/utils.hpp"
#include "brookesia/hal_adaptor.hpp"
#include "esp_board_manager.h"

using namespace esp_brookesia;

constexpr const char *BQ27220_FUEL_GAUGE_DEVICE_NAME = "bq27220_fuel_gauge";
constexpr const char *QMI8658_IMU_DEVICE_NAME = "qmi8658_imu";
constexpr const char *PCF85063_RTC_DEVICE_NAME = "pcf85063_rtc";

ESP_BROOKESIA_HAL_DEVICE_REGISTER_PRE_INIT_CALLBACKS(
    BROOKESIA_HAL_CUSTOM_PRE_INIT_CALLBACKS_SYMBOL,
    {
        hal::AudioDevice::get_instance().get_name(),
        []() {
            BROOKESIA_LOG_TRACE_GUARD();
            esp_err_t ret = ESP_OK;
            ret = esp_board_manager_init_device_by_name(BQ27220_FUEL_GAUGE_DEVICE_NAME);
            BROOKESIA_CHECK_ESP_ERR_RETURN(ret, false, "Failed to init BQ27220 fuel gauge");
            ret = esp_board_manager_init_device_by_name(QMI8658_IMU_DEVICE_NAME);
            BROOKESIA_CHECK_ESP_ERR_RETURN(ret, false, "Failed to init QMI8658 IMU");
            ret = esp_board_manager_init_device_by_name(PCF85063_RTC_DEVICE_NAME);
            BROOKESIA_CHECK_ESP_ERR_RETURN(ret, false, "Failed to init PCF85063 RTC");
            return true;
        }
    },
    {
        hal::DisplayDevice::get_instance().get_name(),
        []() {
            BROOKESIA_LOG_TRACE_GUARD();
            BROOKESIA_LOGI("Initializing BQ27220 fuel gauge, QMI8658 IMU, PCF85063 RTC");
            esp_err_t ret = ESP_OK;
            ret = esp_board_manager_init_device_by_name(BQ27220_FUEL_GAUGE_DEVICE_NAME);
            BROOKESIA_CHECK_ESP_ERR_RETURN(ret, false, "Failed to init BQ27220 fuel gauge");
            ret = esp_board_manager_init_device_by_name(QMI8658_IMU_DEVICE_NAME);
            BROOKESIA_CHECK_ESP_ERR_RETURN(ret, false, "Failed to init QMI8658 IMU");
            ret = esp_board_manager_init_device_by_name(PCF85063_RTC_DEVICE_NAME);
            BROOKESIA_CHECK_ESP_ERR_RETURN(ret, false, "Failed to init PCF85063 RTC");
            return true;
        }
    }
)

ESP_BROOKESIA_HAL_DEVICE_REGISTER_ALL_PRE_INIT_CALLBACK(
    BROOKESIA_HAL_CUSTOM_ALL_PRE_INIT_CALLBACKS_SYMBOL,
    []() {
        BROOKESIA_LOG_TRACE_GUARD();
        esp_err_t ret = ESP_OK;
        ret = esp_board_manager_init_device_by_name(BQ27220_FUEL_GAUGE_DEVICE_NAME);
        BROOKESIA_CHECK_ESP_ERR_RETURN(ret, false, "Failed to init BQ27220 fuel gauge");
        ret = esp_board_manager_init_device_by_name(QMI8658_IMU_DEVICE_NAME);
        BROOKESIA_CHECK_ESP_ERR_RETURN(ret, false, "Failed to init QMI8658 IMU");
        ret = esp_board_manager_init_device_by_name(PCF85063_RTC_DEVICE_NAME);
        BROOKESIA_CHECK_ESP_ERR_RETURN(ret, false, "Failed to init PCF85063 RTC");
        return true;
    }
)

ESP_BROOKESIA_HAL_DEVICE_REGISTER_ALL_POST_DEINIT_CALLBACK(
    BROOKESIA_HAL_CUSTOM_ALL_POST_DEINIT_CALLBACKS_SYMBOL,
    []() {
        BROOKESIA_LOG_TRACE_GUARD();
        esp_err_t ret = ESP_OK;
        ret = esp_board_manager_deinit_device_by_name(PCF85063_RTC_DEVICE_NAME);
        BROOKESIA_CHECK_ESP_ERR_RETURN(ret, false, "Failed to deinit PCF85063 RTC");
        ret = esp_board_manager_deinit_device_by_name(QMI8658_IMU_DEVICE_NAME);
        BROOKESIA_CHECK_ESP_ERR_RETURN(ret, false, "Failed to deinit QMI8658 IMU");
        ret = esp_board_manager_deinit_device_by_name(BQ27220_FUEL_GAUGE_DEVICE_NAME);
        BROOKESIA_CHECK_ESP_ERR_RETURN(ret, false, "Failed to deinit BQ27220 fuel gauge");
        return true;
    }
)
