/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: CC0-1.0
 */
#include "esp_log.h"
#include "esp_lv_adapter.h"
#include "private/utils.hpp"
#include "modules/display/display.hpp"
#include "watch_face.hpp"

static const char *TAG = "ScreenWatchFace";

// Screen dimensions
#define SCREEN_WIDTH  360
#define SCREEN_HEIGHT 360

// Colors
#define COLOR_BG          lv_color_hex(0x000000)  // Black background
#define COLOR_TEXT         lv_color_hex(0xFFFFFF)  // White text
#define COLOR_TEXT_DIM     lv_color_hex(0x888888)  // Dim gray text
#define COLOR_ACCENT       lv_color_hex(0x00FF00)  // Green accent
#define COLOR_BATTERY_OK   lv_color_hex(0x00FF00)  // Green
#define COLOR_BATTERY_LOW  lv_color_hex(0xFF0000)  // Red

// Weekday names (Chinese)
static const char *weekday_names[] = {
    "周日", "周一", "周二", "周三", "周四", "周五", "周六"
};

ScreenWatchFace::ScreenWatchFace():
    StateBase(BROOKESIA_DESCRIBE_TO_STR(DisplayScreen::WatchFace))
{
    BROOKESIA_LOG_TRACE_GUARD_WITH_THIS();
}

ScreenWatchFace::~ScreenWatchFace()
{
    BROOKESIA_LOG_TRACE_GUARD_WITH_THIS();
}

bool ScreenWatchFace::on_enter(const std::string &from_state, const std::string &action)
{
    BROOKESIA_LOG_TRACE_GUARD_WITH_THIS();
    BROOKESIA_LOGI("Entering '%1%' from '%2%' with action '%3%'", get_name(), from_state, action);

    // Create UI if not already created
    if (!time_label_) {
        create_ui();
    }

    // Update displays with current data
    update_time_display();
    update_date_display();
    update_battery_display();
    update_steps_display();

    // 本屏是 LVGL 屏：必须关闭 dummy-draw（emote 屏会设为 true 以走 gfx blit）。否则 LVGL 不会
    // flush 到面板，表现为有背光但无显示——含开机初始的 watch_face，以及从 emote 返回之后。
    lv_display_t *lv_disp = lv_display_get_default();
    BROOKESIA_CHECK_NULL_RETURN(lv_disp, false, "Failed to get default display");
    auto ret = esp_lv_adapter_set_dummy_draw(lv_disp, false);
    BROOKESIA_CHECK_ESP_ERR_RETURN(ret, false, "Failed to set dummy draw");

    // 兜底：本屏直接画在 active screen 上（无 lv_screen_load），脏区可能在 dummy_draw 仍为 true 时
    // 被当 dummy 刷掉，切 false 后再无 invalidate → LVGL 不再 flush → 有背光无内容。这里在切到 false
    // 【之后】重新标脏整屏，让 on_enter 返回（释放 adapter lock）后由 LVGL task 正常异步 flush 一帧。
    // 注意：不能在此处 lv_refr_now 同步刷新——会在持 lock 时重入处理刚 create_ui 的 label 布局事件，
    // 触发 lv_label update_layout_completed_cb 空指针 panic（LoadProhibited）。
    lv_obj_invalidate(lv_screen_active());

    return true;
}

bool ScreenWatchFace::on_exit(const std::string &to_state, const std::string &action)
{
    BROOKESIA_LOG_TRACE_GUARD_WITH_THIS();
    BROOKESIA_LOGI("Exiting '%1%' to '%2%' with action '%3%'", get_name(), to_state, action);
    return true;
}

void ScreenWatchFace::create_ui()
{
    BROOKESIA_LOG_TRACE_GUARD_WITH_THIS();

    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, COLOR_BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    // Time label (large, centered)
    time_label_ = lv_label_create(scr);
    lv_obj_set_style_text_color(time_label_, COLOR_TEXT, 0);
    lv_obj_set_style_text_font(time_label_, &lv_font_montserrat_48, 0);
    lv_obj_set_style_text_align(time_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(time_label_, "00:00");
    lv_obj_align(time_label_, LV_ALIGN_CENTER, 0, -40);

    // Date label (below time)
    date_label_ = lv_label_create(scr);
    lv_obj_set_style_text_color(date_label_, COLOR_TEXT_DIM, 0);
    lv_obj_set_style_text_font(date_label_, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_align(date_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(date_label_, "2026-01-01");
    lv_obj_align(date_label_, LV_ALIGN_CENTER, 0, 20);

    // Weekday label (below date)
    weekday_label_ = lv_label_create(scr);
    lv_obj_set_style_text_color(weekday_label_, COLOR_ACCENT, 0);
    lv_obj_set_style_text_font(weekday_label_, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_align(weekday_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(weekday_label_, "周一");
    lv_obj_align(weekday_label_, LV_ALIGN_CENTER, 0, 50);

    // Battery section (top right)
    lv_obj_t *battery_cont = lv_obj_create(scr);
    lv_obj_remove_style_all(battery_cont);
    lv_obj_set_size(battery_cont, 100, 40);
    lv_obj_align(battery_cont, LV_ALIGN_TOP_RIGHT, -10, 10);
    lv_obj_set_flex_flow(battery_cont, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(battery_cont, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(battery_cont, 5, 0);

    battery_bar_ = lv_bar_create(battery_cont);
    lv_obj_set_size(battery_bar_, 60, 12);
    lv_bar_set_range(battery_bar_, 0, 100);
    lv_bar_set_value(battery_bar_, 100, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(battery_bar_, lv_color_hex(0x333333), 0);
    lv_obj_set_style_bg_opa(battery_bar_, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(battery_bar_, COLOR_BATTERY_OK, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(battery_bar_, LV_OPA_COVER, LV_PART_INDICATOR);

    battery_label_ = lv_label_create(battery_cont);
    lv_obj_set_style_text_color(battery_label_, COLOR_TEXT, 0);
    lv_obj_set_style_text_font(battery_label_, &lv_font_montserrat_14, 0);
    lv_label_set_text(battery_label_, "100%");

    // Steps section (bottom center)
    lv_obj_t *steps_cont = lv_obj_create(scr);
    lv_obj_remove_style_all(steps_cont);
    lv_obj_set_size(steps_cont, 150, 40);
    lv_obj_align(steps_cont, LV_ALIGN_BOTTOM_MID, 0, -20);
    lv_obj_set_flex_flow(steps_cont, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(steps_cont, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(steps_cont, 8, 0);

    // Steps icon (using text as placeholder)
    lv_obj_t *steps_icon = lv_label_create(steps_cont);
    lv_obj_set_style_text_color(steps_icon, COLOR_ACCENT, 0);
    lv_obj_set_style_text_font(steps_icon, &lv_font_montserrat_20, 0);
    lv_label_set_text(steps_icon, LV_SYMBOL_PLAY);

    steps_label_ = lv_label_create(steps_cont);
    lv_obj_set_style_text_color(steps_label_, COLOR_TEXT, 0);
    lv_obj_set_style_text_font(steps_label_, &lv_font_montserrat_20, 0);
    lv_label_set_text(steps_label_, "0");

    BROOKESIA_LOGI("Watch face UI created");
}

void ScreenWatchFace::update_data(uint8_t hours, uint8_t minutes, uint8_t seconds,
                                  uint8_t day, uint8_t month, uint16_t year, uint8_t weekday,
                                  uint8_t battery_percent, uint32_t steps)
{
    hours_ = hours;
    minutes_ = minutes;
    seconds_ = seconds;
    day_ = day;
    month_ = month;
    year_ = year;
    weekday_ = weekday;
    battery_percent_ = battery_percent;
    steps_ = steps;

    dirty_ = true;

    // Update UI if screen is active
    if (time_label_) {
        update_time_display();
        update_date_display();
        update_battery_display();
        update_steps_display();
        dirty_ = false;
    }
}

void ScreenWatchFace::update_time_display()
{
    if (!time_label_) return;

    char buf[16];
    snprintf(buf, sizeof(buf), "%02d:%02d", hours_, minutes_);
    lv_label_set_text(time_label_, buf);
}

void ScreenWatchFace::update_date_display()
{
    if (!date_label_) return;

    char buf[32];
    snprintf(buf, sizeof(buf), "%04d-%02d-%02d", year_, month_, day_);
    lv_label_set_text(date_label_, buf);
}

void ScreenWatchFace::update_battery_display()
{
    if (!battery_label_ || !battery_bar_) return;

    // Update bar
    lv_bar_set_value(battery_bar_, battery_percent_, LV_ANIM_OFF);

    // Update text
    char buf[16];
    snprintf(buf, sizeof(buf), "%d%%", battery_percent_);
    lv_label_set_text(battery_label_, buf);

    // Update color based on level
    lv_color_t color = (battery_percent_ > 20) ? COLOR_BATTERY_OK : COLOR_BATTERY_LOW;
    lv_obj_set_style_bg_color(battery_bar_, color, LV_PART_INDICATOR);
}

void ScreenWatchFace::update_steps_display()
{
    if (!steps_label_) return;

    char buf[32];
    snprintf(buf, sizeof(buf), "%lu", (unsigned long)steps_);
    lv_label_set_text(steps_label_, buf);
}