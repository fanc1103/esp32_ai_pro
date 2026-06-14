/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: CC0-1.0
 */
#pragma once

#include "lvgl.h"
#include "brookesia/lib_utils/state_base.hpp"
#include "common.hpp"

class ScreenWatchFace : public esp_brookesia::lib_utils::StateBase {
public:
    ScreenWatchFace();
    ~ScreenWatchFace();

    bool on_enter(const std::string &from_state, const std::string &action) override;
    bool on_exit(const std::string &to_state, const std::string &action) override;

    /**
     * @brief Update watch face with sensor data
     * @param hours Hours (0-23)
     * @param minutes Minutes (0-59)
     * @param seconds Seconds (0-59)
     * @param day Day of month (1-31)
     * @param month Month (1-12)
     * @param year Year (e.g., 2026)
     * @param weekday Weekday (0=Sunday, 6=Saturday)
     * @param battery_percent Battery percentage (0-100)
     * @param steps Step count
     */
    void update_data(uint8_t hours, uint8_t minutes, uint8_t seconds,
                     uint8_t day, uint8_t month, uint16_t year, uint8_t weekday,
                     uint8_t battery_percent, uint32_t steps);

private:
    void create_ui();
    void update_time_display();
    void update_date_display();
    void update_battery_display();
    void update_steps_display();

    // LVGL objects
    lv_obj_t *time_label_ = nullptr;
    lv_obj_t *date_label_ = nullptr;
    lv_obj_t *weekday_label_ = nullptr;
    lv_obj_t *battery_label_ = nullptr;
    lv_obj_t *battery_bar_ = nullptr;
    lv_obj_t *steps_label_ = nullptr;

    // Data
    uint8_t hours_ = 0;
    uint8_t minutes_ = 0;
    uint8_t seconds_ = 0;
    uint8_t day_ = 0;
    uint8_t month_ = 0;
    uint16_t year_ = 0;
    uint8_t weekday_ = 0;
    uint8_t battery_percent_ = 0;
    uint32_t steps_ = 0;

    // Update flags
    bool dirty_ = false;
};