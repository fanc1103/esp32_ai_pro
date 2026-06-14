/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "sensor_manager.hpp"
#include <cmath>
#include "esp_board_manager.h"

static const char* TAG = "SensorMgr";

namespace esp_brookesia::home_panel {

bool SensorManager::init()
{
    ESP_LOGI(TAG, "Initializing sensor manager");

    // Get device handles
    esp_err_t ret;

    ret = esp_board_device_get_handle("bq27220_fuel_gauge", &battery_handle_);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Failed to get battery handle: %s", esp_err_to_name(ret));
    }

    ret = esp_board_device_get_handle("qmi8658_imu", &imu_handle_);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Failed to get IMU handle: %s", esp_err_to_name(ret));
    }

    ret = esp_board_device_get_handle("pcf85063_rtc", &rtc_handle_);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Failed to get RTC handle: %s", esp_err_to_name(ret));
    }

    return true;
}

bool SensorManager::start()
{
    if (running_) {
        ESP_LOGW(TAG, "Sensor manager already running");
        return true;
    }

    running_ = true;
    BaseType_t ret = xTaskCreatePinnedToCore(
        sensor_task,
        "sensor_task",
        4096,
        this,
        5,
        &task_handle_,
        1  // Core 1
    );

    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create sensor task");
        running_ = false;
        return false;
    }

    ESP_LOGI(TAG, "Sensor manager started");
    return true;
}

void SensorManager::stop()
{
    running_ = false;
    if (task_handle_) {
        vTaskDelete(task_handle_);
        task_handle_ = nullptr;
    }
}

SensorManager::~SensorManager()
{
    stop();
}

void SensorManager::sensor_task(void* arg)
{
    auto* manager = static_cast<SensorManager*>(arg);

    while (manager->running_) {
        manager->update_sensors();
        manager->detect_activity();

        if (manager->callbacks_.on_data_updated) {
            manager->callbacks_.on_data_updated(manager->data_);
        }

        vTaskDelay(pdMS_TO_TICKS(100));  // 10Hz update rate
    }

    vTaskDelete(nullptr);
}

void SensorManager::update_sensors()
{
    // Update battery
    if (battery_handle_) {
        bq27220_battery_state_t battery_state;
        if (bq27220_get_battery_state(battery_handle_, &battery_state) == ESP_OK) {
            data_.battery_valid = true;
            if (battery_state.has_percentage) {
                data_.battery_percentage = battery_state.percentage;
            }
            if (battery_state.has_voltage_mv) {
                data_.battery_voltage_mv = battery_state.voltage_mv;
            }
            if (battery_state.has_average_current_ma) {
                data_.battery_current_ma = battery_state.average_current_ma;
            }

            // Low battery warning
            if (data_.battery_percentage <= 10 && callbacks_.on_low_battery) {
                callbacks_.on_low_battery();
            }
        }
    }

    // Update IMU
    if (imu_handle_) {
        qmi8658_sensor_data_t imu_data;
        if (qmi8658_read_sensor_data(imu_handle_, &imu_data) == ESP_OK) {
            data_.imu_valid = true;
            if (imu_data.has_accel) {
                data_.accel_x = imu_data.accel_x;
                data_.accel_y = imu_data.accel_y;
                data_.accel_z = imu_data.accel_z;
            }
            if (imu_data.has_gyro) {
                data_.gyro_x = imu_data.gyro_x;
                data_.gyro_y = imu_data.gyro_y;
                data_.gyro_z = imu_data.gyro_z;
            }
            if (imu_data.has_temperature) {
                data_.temperature = imu_data.temperature;
            }
        }
    }

    // Update RTC
    if (rtc_handle_) {
        pcf85063_time_t time;
        if (pcf85063_get_time(rtc_handle_, &time) == ESP_OK) {
            data_.rtc_valid = true;
            data_.hours = time.hours;
            data_.minutes = time.minutes;
            data_.seconds = time.seconds;
            data_.days = time.days;
            data_.months = time.months;
            data_.years = 2000 + time.years;
            data_.weekdays = time.weekdays;
        }

        // Check alarm
        bool alarm_triggered = false;
        if (pcf85063_is_alarm_triggered(rtc_handle_, &alarm_triggered) == ESP_OK && alarm_triggered) {
            pcf85063_clear_alarm_flag(rtc_handle_);
            if (callbacks_.on_alarm_triggered) {
                callbacks_.on_alarm_triggered();
            }
        }
    }
}

void SensorManager::detect_activity()
{
    if (!data_.imu_valid) return;

    // Calculate acceleration magnitude
    float accel_mag = sqrtf(
        data_.accel_x * data_.accel_x +
        data_.accel_y * data_.accel_y +
        data_.accel_z * data_.accel_z
    );

    // Step detection (peak detection)
    uint32_t now = xTaskGetTickCount() * portTICK_PERIOD_MS;

    if (accel_mag > 1.3f && last_accel_magnitude_ <= 1.3f && !step_peak_detected_) {
        if (now - last_step_time_ > 300) {  // Min 300ms between steps
            step_peak_detected_ = true;
            data_.step_count++;
            if (callbacks_.on_step_detected) {
                callbacks_.on_step_detected();
            }
            last_step_time_ = now;
        }
    }

    if (accel_mag < 1.1f) {
        step_peak_detected_ = false;
    }

    last_accel_magnitude_ = accel_mag;

    // Movement detection
    data_.is_moving = (accel_mag > 1.15f || accel_mag < 0.85f);

    // Wrist raise detection
    // When watch is raised, Z-axis acceleration changes significantly
    bool currently_raising = (data_.accel_y > 0.5f && data_.accel_z < 0.7f);

    if (currently_raising && !wrist_raising_) {
        wrist_raise_start_ = now;
        wrist_raising_ = true;
    } else if (!currently_raising) {
        wrist_raising_ = false;
    }

    if (wrist_raising_ && (now - wrist_raise_start_ > 200)) {
        if (!data_.is_wrist_raised) {
            data_.is_wrist_raised = true;
            if (callbacks_.on_wrist_raised) {
                callbacks_.on_wrist_raised();
            }
        }
    } else {
        data_.is_wrist_raised = false;
    }
}

bool SensorManager::set_alarm(uint8_t hours, uint8_t minutes)
{
    if (!rtc_handle_) return false;

    pcf85063_alarm_t alarm = {
        .enable_seconds = false,
        .enable_minutes = true,
        .enable_hours = true,
        .enable_days = false,
        .enable_weekdays = false,
        .seconds = 0,
        .minutes = minutes,
        .hours = hours,
        .days = 1,
        .weekdays = 0
    };

    return pcf85063_set_alarm(rtc_handle_, &alarm) == ESP_OK;
}

bool SensorManager::clear_alarm()
{
    if (!rtc_handle_) return false;
    return pcf85063_clear_alarm_flag(rtc_handle_) == ESP_OK;
}

} // namespace esp_brookesia::home_panel
