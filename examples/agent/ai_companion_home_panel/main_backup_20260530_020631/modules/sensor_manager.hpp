/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include <functional>
#include <memory>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

// Forward declarations for sensor handles
extern "C" {
// BQ27220 fuel gauge
typedef struct {
    bool is_present;
    bool has_voltage_mv; uint32_t voltage_mv;
    bool has_percentage; uint8_t percentage;
    bool has_average_current_ma; int16_t average_current_ma;
    bool has_temperature_k; uint16_t temperature_k;
    bool has_remaining_capacity_mah; uint16_t remaining_capacity_mah;
    bool has_full_charge_capacity_mah; uint16_t full_charge_capacity_mah;
    bool has_state_of_health; uint8_t state_of_health;
} bq27220_battery_state_t;
extern int bq27220_get_battery_state(void *handle, bq27220_battery_state_t *state);

// QMI8658 IMU
typedef struct {
    bool has_accel; float accel_x, accel_y, accel_z;
    bool has_gyro; float gyro_x, gyro_y, gyro_z;
    bool has_temperature; float temperature;
} qmi8658_sensor_data_t;
extern int qmi8658_read_sensor_data(void *handle, qmi8658_sensor_data_t *data);

// PCF85063 RTC
typedef struct {
    uint8_t seconds, minutes, hours, days, weekdays, months;
    uint16_t years;
} pcf85063_time_t;
typedef struct {
    bool enable_seconds, enable_minutes, enable_hours, enable_days, enable_weekdays;
    uint8_t seconds, minutes, hours, days, weekdays;
} pcf85063_alarm_t;
extern int pcf85063_get_time(void *handle, pcf85063_time_t *time);
extern int pcf85063_set_alarm(void *handle, const pcf85063_alarm_t *alarm);
extern int pcf85063_is_alarm_triggered(void *handle, bool *triggered);
extern int pcf85063_clear_alarm_flag(void *handle);
}

namespace esp_brookesia::home_panel {

/**
 * @brief Sensor data structure
 */
struct SensorData {
    /* Battery */
    bool battery_valid = false;
    uint8_t battery_percentage = 0;
    uint32_t battery_voltage_mv = 0;
    int16_t battery_current_ma = 0;

    /* IMU */
    bool imu_valid = false;
    float accel_x = 0, accel_y = 0, accel_z = 0;
    float gyro_x = 0, gyro_y = 0, gyro_z = 0;
    float temperature = 0;

    /* RTC */
    bool rtc_valid = false;
    uint8_t hours = 0, minutes = 0, seconds = 0;
    uint8_t days = 0, months = 0;
    uint16_t years = 0;
    uint8_t weekdays = 0;

    /* Activity */
    uint32_t step_count = 0;
    bool is_moving = false;
    bool is_wrist_raised = false;
};

/**
 * @brief Sensor event callbacks
 */
struct SensorCallbacks {
    std::function<void(const SensorData&)> on_data_updated;
    std::function<void()> on_step_detected;
    std::function<void()> on_wrist_raised;
    std::function<void()> on_low_battery;
    std::function<void()> on_alarm_triggered;
};

/**
 * @brief Sensor Manager - manages all sensors
 */
class SensorManager {
public:
    static SensorManager& get_instance() {
        static SensorManager instance;
        return instance;
    }

    /**
     * @brief Initialize sensor manager
     */
    bool init();

    /**
     * @brief Start sensor data collection
     */
    bool start();

    /**
     * @brief Stop sensor data collection
     */
    void stop();

    /**
     * @brief Get latest sensor data
     */
    const SensorData& get_data() const { return data_; }

    /**
     * @brief Set callbacks
     */
    void set_callbacks(const SensorCallbacks& callbacks) { callbacks_ = callbacks; }

    /**
     * @brief Set alarm
     */
    bool set_alarm(uint8_t hours, uint8_t minutes);

    /**
     * @brief Clear alarm
     */
    bool clear_alarm();

private:
    SensorManager() = default;
    ~SensorManager();
    SensorManager(const SensorManager&) = delete;
    SensorManager& operator=(const SensorManager&) = delete;

    static void sensor_task(void* arg);
    void update_sensors();
    void detect_activity();

    SensorCallbacks callbacks_;
    SensorData data_;
    TaskHandle_t task_handle_ = nullptr;
    bool running_ = false;

    // Device handles
    void* battery_handle_ = nullptr;
    void* imu_handle_ = nullptr;
    void* rtc_handle_ = nullptr;

    // Step detection
    uint32_t last_step_time_ = 0;
    float last_accel_magnitude_ = 0;
    bool step_peak_detected_ = false;

    // Wrist detection
    uint32_t wrist_raise_start_ = 0;
    bool wrist_raising_ = false;
};

} // namespace esp_brookesia::home_panel
