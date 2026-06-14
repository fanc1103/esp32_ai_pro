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
 * @brief QMI8658 IMU sensor data
 */
typedef struct {
    /* Accelerometer data */
    bool has_accel;
    float accel_x;              /* X-axis acceleration in g */
    float accel_y;              /* Y-axis acceleration in g */
    float accel_z;              /* Z-axis acceleration in g */

    /* Gyroscope data */
    bool has_gyro;
    float gyro_x;               /* X-axis angular velocity in dps */
    float gyro_y;               /* Y-axis angular velocity in dps */
    float gyro_z;               /* Z-axis angular velocity in dps */

    /* Temperature */
    bool has_temperature;
    float temperature;          /* Temperature in Celsius */

    /* Timestamp */
    uint64_t timestamp_us;      /* Timestamp in microseconds */
} qmi8658_sensor_data_t;

/**
 * @brief QMI8658 accelerometer full-scale range
 */
typedef enum {
    QMI8658_ACCEL_RANGE_2G  = 0x00,
    QMI8658_ACCEL_RANGE_4G  = 0x01,
    QMI8658_ACCEL_RANGE_8G  = 0x02,
    QMI8658_ACCEL_RANGE_16G = 0x03,
} qmi8658_accel_range_t;

/**
 * @brief QMI8658 gyroscope full-scale range
 */
typedef enum {
    QMI8658_GYRO_RANGE_16DPS   = 0x00,
    QMI8658_GYRO_RANGE_32DPS   = 0x01,
    QMI8658_GYRO_RANGE_64DPS   = 0x02,
    QMI8658_GYRO_RANGE_128DPS  = 0x03,
    QMI8658_GYRO_RANGE_256DPS  = 0x04,
    QMI8658_GYRO_RANGE_512DPS  = 0x05,
    QMI8658_GYRO_RANGE_1024DPS = 0x06,
    QMI8658_GYRO_RANGE_2048DPS = 0x07,
} qmi8658_gyro_range_t;

/**
 * @brief QMI8658 output data rate
 */
typedef enum {
    QMI8658_ODR_7_5HZ   = 0x00,
    QMI8658_ODR_15HZ    = 0x01,
    QMI8658_ODR_30HZ    = 0x02,
    QMI8658_ODR_60HZ    = 0x03,
    QMI8658_ODR_120HZ   = 0x04,
    QMI8658_ODR_240HZ   = 0x05,
    QMI8658_ODR_480HZ   = 0x06,
    QMI8658_ODR_960HZ   = 0x07,
    QMI8658_ODR_1920HZ  = 0x08,
} qmi8658_odr_t;

/**
 * @brief QMI8658 configuration
 */
typedef struct {
    qmi8658_accel_range_t accel_range;
    qmi8658_gyro_range_t gyro_range;
    qmi8658_odr_t accel_odr;
    qmi8658_odr_t gyro_odr;
    bool enable_accel;
    bool enable_gyro;
    bool enable_temperature;
} qmi8658_config_t;

/**
 * @brief Initialize QMI8658 IMU sensor
 *
 * @param[in] config Pointer to device config (dev_custom_qmi8658_imu_config_t)
 * @param[in] cfg_size Size of config structure
 * @param[out] device_handle Pointer to store device handle
 * @return 0 on success, negative on error
 */
int qmi8658_imu_init(void *config, int cfg_size, void **device_handle);

/**
 * @brief Deinitialize QMI8658 IMU sensor
 *
 * @param[in] device_handle Device handle from init
 * @return 0 on success, negative on error
 */
int qmi8658_imu_deinit(void *device_handle);

/**
 * @brief Read sensor data from QMI8658
 *
 * @param[in] device_handle Device handle from init
 * @param[out] data Sensor data structure to fill
 * @return ESP_OK on success
 */
esp_err_t qmi8658_read_sensor_data(void *device_handle, qmi8658_sensor_data_t *data);

/**
 * @brief Get device ID
 *
 * @param[in] device_handle Device handle from init
 * @param[out] device_id Pointer to store device ID
 * @return ESP_OK on success
 */
esp_err_t qmi8658_get_device_id(void *device_handle, uint8_t *device_id);

#ifdef __cplusplus
}
#endif  /* __cplusplus */
