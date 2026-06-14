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
#include "sensors/qmi8658_imu.h"

static const char *TAG = "QMI8658_IMU";

/* QMI8658 I2C address (7-bit) */
#define QMI8658_I2C_ADDR  0x6B

/* QMI8658 Register Addresses */
#define QMI8658_REG_WHO_AM_I        0x00
#define QMI8658_REG_REVISION        0x01
#define QMI8658_REG_CTRL1           0x02
#define QMI8658_REG_CTRL2           0x03
#define QMI8658_REG_CTRL3           0x04
#define QMI8658_REG_CTRL4           0x05
#define QMI8658_REG_CTRL5           0x06
#define QMI8658_REG_CTRL6           0x07
#define QMI8658_REG_CTRL7           0x08
#define QMI8658_REG_FIFO_CTRL      0x09
#define QMI8658_REG_FIFO_SMPL_CNT  0x0A
#define QMI8658_REG_FIFO_STATUS    0x0B
#define QMI8658_REG_FIFO_DATA      0x0C
#define QMI8658_REG_STATUSINT      0x2D
#define QMI8658_REG_STATUS0        0x2E
#define QMI8658_REG_STATUS1        0x2F
#define QMI8658_REG_TIMESTAMP_L    0x30
#define QMI8658_REG_TIMESTAMP_M    0x31
#define QMI8658_REG_TIMESTAMP_H    0x32
#define QMI8658_REG_AX_L           0x33
#define QMI8658_REG_AX_H           0x34
#define QMI8658_REG_AY_L           0x35
#define QMI8658_REG_AY_H           0x36
#define QMI8658_REG_AZ_L           0x37
#define QMI8658_REG_AZ_H           0x38
#define QMI8658_REG_GX_L           0x39
#define QMI8658_REG_GX_H           0x3A
#define QMI8658_REG_GY_L           0x3B
#define QMI8658_REG_GY_H           0x3C
#define QMI8658_REG_GZ_L           0x3D
#define QMI8658_REG_GZ_H           0x3E
#define QMI8658_REG_TMOUT           0x3F
#define QMI8658_REG_TEMP_L          0x40
#define QMI8658_REG_TEMP_H          0x41

/* CTRL1 bits */
#define QMI8658_CTRL1_ACC_RANGE_SHIFT    4
#define QMI8658_CTRL1_GYR_RANGE_SHIFT    0

/* CTRL2 bits */
#define QMI8658_CTRL2_ACC_ODR_SHIFT      0
#define QMI8658_CTRL2_GYR_ODR_SHIFT      4

/* CTRL7 bits */
#define QMI8658_CTRL7_ACC_EN             (1 << 0)
#define QMI8658_CTRL7_GYR_EN             (1 << 1)
#define QMI8658_CTRL7_MAG_EN             (1 << 2)

/* STATUS0 bits */
#define QMI8658_STATUS0_ACC_AVAIL        (1 << 0)
#define QMI8658_STATUS0_GYR_AVAIL        (1 << 1)

/* Device ID */
#define QMI8658_DEVICE_ID                0x05

typedef struct {
    i2c_master_dev_handle_t i2c_handle;
    uint8_t i2c_addr;
    qmi8658_config_t config;
    float accel_scale;
    float gyro_scale;
} qmi8658_handle_t;

static esp_err_t qmi8658_read_reg(qmi8658_handle_t *handle, uint8_t reg, uint8_t *value)
{
    return i2c_master_transmit_receive(handle->i2c_handle, &reg, 1, value, 1, 1000);
}

static esp_err_t qmi8658_write_reg(qmi8658_handle_t *handle, uint8_t reg, uint8_t value)
{
    uint8_t data[2] = {reg, value};
    return i2c_master_transmit(handle->i2c_handle, data, 2, 1000);
}

static esp_err_t qmi8658_read_regs(qmi8658_handle_t *handle, uint8_t reg, uint8_t *buf, size_t len)
{
    return i2c_master_transmit_receive(handle->i2c_handle, &reg, 1, buf, len, 1000);
}

static void calculate_scales(qmi8658_handle_t *handle)
{
    /* Accelerometer scale in g/LSB */
    switch (handle->config.accel_range) {
    case QMI8658_ACCEL_RANGE_2G:
        handle->accel_scale = 2.0f / 32768.0f;
        break;
    case QMI8658_ACCEL_RANGE_4G:
        handle->accel_scale = 4.0f / 32768.0f;
        break;
    case QMI8658_ACCEL_RANGE_8G:
        handle->accel_scale = 8.0f / 32768.0f;
        break;
    case QMI8658_ACCEL_RANGE_16G:
        handle->accel_scale = 16.0f / 32768.0f;
        break;
    }

    /* Gyroscope scale in dps/LSB */
    switch (handle->config.gyro_range) {
    case QMI8658_GYRO_RANGE_16DPS:
        handle->gyro_scale = 16.0f / 32768.0f;
        break;
    case QMI8658_GYRO_RANGE_32DPS:
        handle->gyro_scale = 32.0f / 32768.0f;
        break;
    case QMI8658_GYRO_RANGE_64DPS:
        handle->gyro_scale = 64.0f / 32768.0f;
        break;
    case QMI8658_GYRO_RANGE_128DPS:
        handle->gyro_scale = 128.0f / 32768.0f;
        break;
    case QMI8658_GYRO_RANGE_256DPS:
        handle->gyro_scale = 256.0f / 32768.0f;
        break;
    case QMI8658_GYRO_RANGE_512DPS:
        handle->gyro_scale = 512.0f / 32768.0f;
        break;
    case QMI8658_GYRO_RANGE_1024DPS:
        handle->gyro_scale = 1024.0f / 32768.0f;
        break;
    case QMI8658_GYRO_RANGE_2048DPS:
        handle->gyro_scale = 2048.0f / 32768.0f;
        break;
    }
}

esp_err_t qmi8658_get_device_id(void *device_handle, uint8_t *device_id)
{
    ESP_RETURN_ON_FALSE(device_handle != NULL && device_id != NULL, ESP_ERR_INVALID_ARG, TAG, "Invalid arguments");

    qmi8658_handle_t *handle = (qmi8658_handle_t *)device_handle;
    return qmi8658_read_reg(handle, QMI8658_REG_WHO_AM_I, device_id);
}

esp_err_t qmi8658_read_sensor_data(void *device_handle, qmi8658_sensor_data_t *data)
{
    ESP_RETURN_ON_FALSE(device_handle != NULL && data != NULL, ESP_ERR_INVALID_ARG, TAG, "Invalid arguments");

    qmi8658_handle_t *handle = (qmi8658_handle_t *)device_handle;
    esp_err_t ret;

    memset(data, 0, sizeof(qmi8658_sensor_data_t));

    /* Read status register */
    uint8_t status0 = 0;
    ret = qmi8658_read_reg(handle, QMI8658_REG_STATUS0, &status0);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read status");
        return ret;
    }

    /* Read timestamp */
    uint8_t timestamp_buf[3];
    ret = qmi8658_read_regs(handle, QMI8658_REG_TIMESTAMP_L, timestamp_buf, 3);
    if (ret == ESP_OK) {
        data->timestamp_us = ((uint64_t)timestamp_buf[2] << 16) |
                             ((uint64_t)timestamp_buf[1] << 8) |
                             (uint64_t)timestamp_buf[0];
    }

    /* Read accelerometer data */
    if (handle->config.enable_accel && (status0 & QMI8658_STATUS0_ACC_AVAIL)) {
        uint8_t accel_buf[6];
        ret = qmi8658_read_regs(handle, QMI8658_REG_AX_L, accel_buf, 6);
        if (ret == ESP_OK) {
            int16_t raw_x = (int16_t)((accel_buf[1] << 8) | accel_buf[0]);
            int16_t raw_y = (int16_t)((accel_buf[3] << 8) | accel_buf[2]);
            int16_t raw_z = (int16_t)((accel_buf[5] << 8) | accel_buf[4]);

            data->has_accel = true;
            data->accel_x = raw_x * handle->accel_scale;
            data->accel_y = raw_y * handle->accel_scale;
            data->accel_z = raw_z * handle->accel_scale;
        }
    }

    /* Read gyroscope data */
    if (handle->config.enable_gyro && (status0 & QMI8658_STATUS0_GYR_AVAIL)) {
        uint8_t gyro_buf[6];
        ret = qmi8658_read_regs(handle, QMI8658_REG_GX_L, gyro_buf, 6);
        if (ret == ESP_OK) {
            int16_t raw_x = (int16_t)((gyro_buf[1] << 8) | gyro_buf[0]);
            int16_t raw_y = (int16_t)((gyro_buf[3] << 8) | gyro_buf[2]);
            int16_t raw_z = (int16_t)((gyro_buf[5] << 8) | gyro_buf[4]);

            data->has_gyro = true;
            data->gyro_x = raw_x * handle->gyro_scale;
            data->gyro_y = raw_y * handle->gyro_scale;
            data->gyro_z = raw_z * handle->gyro_scale;
        }
    }

    /* Read temperature */
    if (handle->config.enable_temperature) {
        uint8_t temp_buf[2];
        ret = qmi8658_read_regs(handle, QMI8658_REG_TEMP_L, temp_buf, 2);
        if (ret == ESP_OK) {
            int16_t raw_temp = (int16_t)((temp_buf[1] << 8) | temp_buf[0]);
            data->has_temperature = true;
            data->temperature = raw_temp / 256.0f;
        }
    }

    return ESP_OK;
}

int qmi8658_imu_init(void *config, int cfg_size, void **device_handle)
{
    ESP_LOGI(TAG, "Initializing QMI8658 IMU sensor");
    dev_custom_qmi8658_imu_config_t *imu_cfg = (dev_custom_qmi8658_imu_config_t *)config;

    if (strcmp(imu_cfg->chip, "qmi8658") != 0) {
        ESP_LOGE(TAG, "Unsupported IMU chip: %s", imu_cfg->chip);
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = ESP_OK;

    err = esp_board_periph_init(imu_cfg->peripheral_name);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to init IMU peripheral");
        return err;
    }

    i2c_master_bus_handle_t i2c_master_handle = NULL;
    err = esp_board_periph_get_handle(imu_cfg->peripheral_name, (void **)&i2c_master_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get i2c handle");
        return err;
    }

    qmi8658_handle_t *handle = calloc(1, sizeof(qmi8658_handle_t));
    if (handle == NULL) {
        ESP_LOGE(TAG, "Failed to allocate IMU handle");
        return ESP_ERR_NO_MEM;
    }

    handle->i2c_addr = imu_cfg->i2c_addr;

    /* Default configuration */
    handle->config.accel_range = QMI8658_ACCEL_RANGE_8G;
    handle->config.gyro_range = QMI8658_GYRO_RANGE_2048DPS;
    handle->config.accel_odr = QMI8658_ODR_480HZ;
    handle->config.gyro_odr = QMI8658_ODR_480HZ;
    handle->config.enable_accel = true;
    handle->config.enable_gyro = true;
    handle->config.enable_temperature = true;

    calculate_scales(handle);

    const i2c_device_config_t qmi8658_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = handle->i2c_addr,
        .scl_speed_hz = imu_cfg->frequency,
    };
    err = i2c_master_bus_add_device(i2c_master_handle, &qmi8658_config, &handle->i2c_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to add QMI8658 device to I2C bus");
        free(handle);
        return err;
    }

    /* Verify device ID */
    uint8_t device_id = 0;
    err = qmi8658_read_reg(handle, QMI8658_REG_WHO_AM_I, &device_id);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read device ID");
        goto cleanup;
    }

    if (device_id != QMI8658_DEVICE_ID) {
        ESP_LOGE(TAG, "Invalid device ID: 0x%02X (expected 0x%02X)", device_id, QMI8658_DEVICE_ID);
        err = ESP_ERR_INVALID_RESPONSE;
        goto cleanup;
    }

    ESP_LOGI(TAG, "QMI8658 device ID: 0x%02X", device_id);

    /* Reset sensor */
    err = qmi8658_write_reg(handle, QMI8658_REG_CTRL1, 0x01);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Failed to reset sensor");
    }
    vTaskDelay(pdMS_TO_TICKS(50));

    /* Configure accelerometer range */
    uint8_t ctrl1 = ((handle->config.accel_range << QMI8658_CTRL1_ACC_RANGE_SHIFT) |
                     (handle->config.gyro_range << QMI8658_CTRL1_GYR_RANGE_SHIFT));
    err = qmi8658_write_reg(handle, QMI8658_REG_CTRL1, ctrl1);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to configure CTRL1");
        goto cleanup;
    }

    /* Configure ODR */
    uint8_t ctrl2 = ((handle->config.accel_odr << QMI8658_CTRL2_ACC_ODR_SHIFT) |
                     (handle->config.gyro_odr << QMI8658_CTRL2_GYR_ODR_SHIFT));
    err = qmi8658_write_reg(handle, QMI8658_REG_CTRL2, ctrl2);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to configure CTRL2");
        goto cleanup;
    }

    /* Enable sensors */
    uint8_t ctrl7 = 0;
    if (handle->config.enable_accel) {
        ctrl7 |= QMI8658_CTRL7_ACC_EN;
    }
    if (handle->config.enable_gyro) {
        ctrl7 |= QMI8658_CTRL7_GYR_EN;
    }
    err = qmi8658_write_reg(handle, QMI8658_REG_CTRL7, ctrl7);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to enable sensors");
        goto cleanup;
    }

    *device_handle = handle;
    ESP_LOGI(TAG, "QMI8658 IMU sensor initialized successfully");

    return ESP_OK;

cleanup:
    i2c_master_bus_rm_device(handle->i2c_handle);
    free(handle);
    return err;
}

int qmi8658_imu_deinit(void *device_handle)
{
    if (device_handle == NULL) {
        ESP_LOGW(TAG, "IMU device handle is NULL");
        return ESP_ERR_INVALID_ARG;
    }

    qmi8658_handle_t *handle = (qmi8658_handle_t *)device_handle;

    /* Disable sensors */
    qmi8658_write_reg(handle, QMI8658_REG_CTRL7, 0x00);

    esp_err_t err = i2c_master_bus_rm_device(handle->i2c_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to remove QMI8658 device from I2C bus");
    }
    free(handle);
    return ESP_OK;
}

CUSTOM_DEVICE_IMPLEMENT(qmi8658_imu, qmi8658_imu_init, qmi8658_imu_deinit);
