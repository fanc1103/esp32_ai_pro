# ESP32-S3-Touch-LCD-1.85B

## Overview

The ESP32-S3-Touch-LCD-1.85B is a high-performance, highly integrated microcontroller development board designed by Waveshare. It features an ESP32-S3R8 dual-core LX7 processor (240MHz), supports 2.4GHz Wi-Fi and Bluetooth 5 (LE), with built-in 512KB SRAM, stacked 8MB PSRAM, and external 16MB Flash.

## Hardware Specifications

- **MCU**: ESP32-S3R8 (240MHz, 8MB PSRAM, 16MB Flash)
- **Display**: 1.85" LCD (360×360, ST77916, QSPI)
- **Touch**: CST816S capacitive touch (I2C 0x15)
- **Audio**: ES8311 codec + ES7210 echo cancellation (I2C 0x30/0x80)
- **Battery**: BQ27220 fuel gauge (I2C 0x55)
- **IMU**: QMI8658 6-axis sensor (I2C 0x6B)
- **RTC**: PCF85063 (I2C 0x51)
- **Storage**: Micro SD (SDMMC 4-bit)

## GPIO Pin Mapping

| Function | GPIO |
|----------|------|
| LCD_CS | 21 |
| LCD_PCLK | 40 |
| LCD_DATA0 | 46 |
| LCD_DATA1 | 45 |
| LCD_DATA2 | 42 |
| LCD_DATA3 | 41 |
| LCD_RST | 3 |
| LCD_BL | 5 |
| TP_SCL | 10 |
| TP_SDA | 11 |
| TP_RST | 1 |
| TP_INT | 4 |
| I2S_MCLK | 2 |
| I2S_BCLK | 48 |
| I2S_LRCK | 38 |
| I2S_DOUT | 47 |
| I2S_DIN | 39 |
| PA_CTRL | 9 |
| SD_CLK | 15 |
| SD_CMD | 14 |
| SD_D0 | 16 |
| SD_D1 | 17 |
| SD_D2 | 12 |
| SD_D3 | 13 |

## BQ27220 Fuel Gauge

The BQ27220 is a battery fuel gauge that provides:
- Battery voltage (mV)
- State of Charge (percentage)
- Remaining capacity (mAh)
- Full charge capacity (mAh)
- Average current (mA)
- Temperature (0.1K units)
- State of Health (%)

### I2C Configuration
- **Address**: 0x55 (7-bit)
- **Frequency**: 400kHz
- **SCL**: GPIO10
- **SDA**: GPIO11

## QMI8658 IMU (6-axis sensor)

The QMI8658 is a 6-axis inertial measurement unit containing:
- **Accelerometer**: ±2g/±4g/±8g/±16g range
- **Gyroscope**: ±16 to ±2048 dps range
- **Temperature**: Built-in temperature sensor

### Features
- Configurable output data rate (7.5Hz to 1920Hz)
- Hardware FIFO support
- Motion detection and wake-up
- Low power consumption

### I2C Configuration
- **Address**: 0x6B (7-bit)
- **Frequency**: 400kHz
- **SCL**: GPIO10
- **SDA**: GPIO11

### Usage Example
```c
#include "sensors/qmi8658_imu.h"

// Get device handle
void *imu_handle;
esp_board_device_get_handle("qmi8658_imu", &imu_handle);

// Read sensor data
qmi8658_sensor_data_t data;
qmi8658_read_sensor_data(imu_handle, &data);

if (data.has_accel) {
    printf("Accel: X=%.2fg, Y=%.2fg, Z=%.2fg\n", 
           data.accel_x, data.accel_y, data.accel_z);
}

if (data.has_gyro) {
    printf("Gyro: X=%.2fdps, Y=%.2fdps, Z=%.2fdps\n", 
           data.gyro_x, data.gyro_y, data.gyro_z);
}

if (data.has_temperature) {
    printf("Temperature: %.1f°C\n", data.temperature);
}
```

## PCF85063 Real-Time Clock

The PCF85063 is a CMOS real-time clock with:
- Full calendar function (seconds to years)
- Programmable alarm
- Timer function
- Clock output
- I2C interface

### Features
- Automatic leap year correction
- Battery backup support
- Programmable interrupt output
- RAM byte for user data

### I2C Configuration
- **Address**: 0x51 (7-bit)
- **Frequency**: 400kHz
- **SCL**: GPIO10
- **SDA**: GPIO11
- **INT**: GPIO6 (interrupt output)

### Usage Example
```c
#include "rtc/pcf85063_rtc.h"

// Get device handle
void *rtc_handle;
esp_board_device_get_handle("pcf85063_rtc", &rtc_handle);

// Set time (2026-05-28 14:30:00)
pcf85063_time_t time = {
    .seconds = 0,
    .minutes = 30,
    .hours = 14,
    .days = 28,
    .months = 5,
    .years = 26,  // Offset from 2000
    .weekdays = 4  // Thursday
};
pcf85063_set_time(rtc_handle, &time);

// Read current time
pcf85063_time_t current_time;
pcf85063_get_time(rtc_handle, &current_time);
printf("Time: %04d-%02d-%02d %02d:%02d:%02d\n",
       2000 + current_time.years, current_time.months, current_time.days,
       current_time.hours, current_time.minutes, current_time.seconds);

// Set alarm for 7:00 AM daily
pcf85063_alarm_t alarm = {
    .enable_seconds = false,
    .enable_minutes = true,
    .enable_hours = true,
    .enable_days = false,
    .enable_weekdays = false,
    .seconds = 0,
    .minutes = 0,
    .hours = 7,
    .days = 1,
    .weekdays = 0
};
pcf85063_set_alarm(rtc_handle, &alarm);

// Check if alarm triggered
bool triggered;
pcf85063_is_alarm_triggered(rtc_handle, &triggered);
if (triggered) {
    printf("Alarm triggered!\n");
    pcf85063_clear_alarm_flag(rtc_handle);
}
```

## Building

```bash
idf.py set-target esp32s3
idf.py build
```

## Notes

- The BQ27220 is a fuel gauge only (no charger control). Charging is handled by external circuitry.
- Battery percentage is calculated by the BQ27220's internal algorithm.
- For accurate readings, the BQ27220 requires proper battery configuration (design capacity, etc.).
- The QMI8658 IMU supports motion detection and can be used for step counting, gesture recognition, etc.
- The PCF85063 RTC has battery backup capability for timekeeping during power loss.
- All I2C devices share the same bus (GPIO10/11) and have unique addresses.
