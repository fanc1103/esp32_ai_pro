/* SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD */
/* SPDX-License-Identifier: Apache-2.0 */
#include "ui_manager.hpp"
#include <ctime>

#include "esp_board_manager_includes.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_st77916.h"
#include "esp_lcd_touch.h"
#include "expression_emote.h"
#include "hal/ledc_types.h"
#include "driver/ledc.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"

static const char* TAG = "UIMgr";

// Screen dimensions
#define SCREEN_WIDTH  360
#define SCREEN_HEIGHT 360

// Touch threshold for swipe detection
#define SWIPE_THRESHOLD  50
#define TOUCH_POLL_MS    20

// LCD handles - initialized by our custom init, not board manager
static esp_lcd_panel_handle_t s_panel_handle = nullptr;
static esp_lcd_panel_io_handle_t s_io_handle = nullptr;
static emote_handle_t s_emote_handle = nullptr;
static esp_lcd_touch_handle_t s_touch_handle = nullptr;
static TaskHandle_t s_touch_task_handle = nullptr;

// Emote flush callback - sends pixel data to LCD
static volatile int s_flush_count = 0;
static void ui_flush_callback(int x_start, int y_start, int x_end, int y_end,
                              const void *data, emote_handle_t handle)
{
    s_flush_count++;
    if (s_flush_count <= 3 || s_flush_count % 100 == 0) {
        ESP_LOGI("UIMgr", "FLUSH #%d: (%d,%d)->(%d,%d), data=%p, panel=%p",
                 s_flush_count, x_start, y_start, x_end, y_end, data, s_panel_handle);
    }
    if (s_panel_handle && data) {
        esp_lcd_panel_draw_bitmap(s_panel_handle, x_start, y_start, x_end, y_end, data);
    }
}

// LCD IO callback - notifies emote that SPI transfer is complete
static bool ui_flush_io_ready_callback(esp_lcd_panel_io_handle_t panel_io,
                                       esp_lcd_panel_io_event_data_t *edata,
                                       void *user_ctx)
{
    emote_handle_t handle = (emote_handle_t)user_ctx;
    if (handle) {
        emote_notify_flush_finished(handle);
    }
    return true;
}

// ST77916 vendor init sequence (from mimiclaw s_vendor_init_v2)
static const st77916_lcd_init_cmd_t s_vendor_init[] = {
    {0xF0, (uint8_t []){0x28}, 1, 0},
    {0xF2, (uint8_t []){0x28}, 1, 0},
    {0x73, (uint8_t []){0xF0}, 1, 0},
    {0x7C, (uint8_t []){0xD1}, 1, 0},
    {0x83, (uint8_t []){0xE0}, 1, 0},
    {0x84, (uint8_t []){0x61}, 1, 0},
    {0xF2, (uint8_t []){0x82}, 1, 0},
    {0xF0, (uint8_t []){0x00}, 1, 0},
    {0xF0, (uint8_t []){0x01}, 1, 0},
    {0xF1, (uint8_t []){0x01}, 1, 0},
    {0xB0, (uint8_t []){0x56}, 1, 0},
    {0xB1, (uint8_t []){0x4D}, 1, 0},
    {0xB2, (uint8_t []){0x24}, 1, 0},
    {0xB4, (uint8_t []){0x87}, 1, 0},
    {0xB5, (uint8_t []){0x44}, 1, 0},
    {0xB6, (uint8_t []){0x8B}, 1, 0},
    {0xB7, (uint8_t []){0x40}, 1, 0},
    {0xB8, (uint8_t []){0x86}, 1, 0},
    {0xBA, (uint8_t []){0x00}, 1, 0},
    {0xBB, (uint8_t []){0x08}, 1, 0},
    {0xBC, (uint8_t []){0x08}, 1, 0},
    {0xBD, (uint8_t []){0x00}, 1, 0},
    {0xC0, (uint8_t []){0x80}, 1, 0},
    {0xC1, (uint8_t []){0x10}, 1, 0},
    {0xC2, (uint8_t []){0x37}, 1, 0},
    {0xC3, (uint8_t []){0x80}, 1, 0},
    {0xC4, (uint8_t []){0x10}, 1, 0},
    {0xC5, (uint8_t []){0x37}, 1, 0},
    {0xC6, (uint8_t []){0xA9}, 1, 0},
    {0xC7, (uint8_t []){0x41}, 1, 0},
    {0xC8, (uint8_t []){0x01}, 1, 0},
    {0xC9, (uint8_t []){0xA9}, 1, 0},
    {0xCA, (uint8_t []){0x41}, 1, 0},
    {0xCB, (uint8_t []){0x01}, 1, 0},
    {0xD0, (uint8_t []){0x91}, 1, 0},
    {0xD1, (uint8_t []){0x68}, 1, 0},
    {0xD2, (uint8_t []){0x68}, 1, 0},
    {0xF5, (uint8_t []){0x00, 0xA5}, 2, 0},
    {0xDD, (uint8_t []){0x4F}, 1, 0},
    {0xDE, (uint8_t []){0x4F}, 1, 0},
    {0xF1, (uint8_t []){0x10}, 1, 0},
    {0xF0, (uint8_t []){0x00}, 1, 0},
    {0xF0, (uint8_t []){0x02}, 1, 0},
    {0xE0, (uint8_t []){0xF0, 0x0A, 0x10, 0x09, 0x09, 0x36, 0x35, 0x33, 0x4A, 0x29, 0x15, 0x15, 0x2E, 0x34}, 14, 0},
    {0xE1, (uint8_t []){0xF0, 0x0A, 0x0F, 0x08, 0x08, 0x05, 0x34, 0x33, 0x4A, 0x39, 0x15, 0x15, 0x2D, 0x33}, 14, 0},
    {0xF0, (uint8_t []){0x10}, 1, 0},
    {0xF3, (uint8_t []){0x10}, 1, 0},
    {0xE0, (uint8_t []){0x07}, 1, 0},
    {0xE1, (uint8_t []){0x00}, 1, 0},
    {0xE2, (uint8_t []){0x00}, 1, 0},
    {0xE3, (uint8_t []){0x00}, 1, 0},
    {0xE4, (uint8_t []){0xE0}, 1, 0},
    {0xE5, (uint8_t []){0x06}, 1, 0},
    {0xE6, (uint8_t []){0x21}, 1, 0},
    {0xE7, (uint8_t []){0x01}, 1, 0},
    {0xE8, (uint8_t []){0x05}, 1, 0},
    {0xE9, (uint8_t []){0x02}, 1, 0},
    {0xEA, (uint8_t []){0xDA}, 1, 0},
    {0xEB, (uint8_t []){0x00}, 1, 0},
    {0xEC, (uint8_t []){0x00}, 1, 0},
    {0xED, (uint8_t []){0x0F}, 1, 0},
    {0xEE, (uint8_t []){0x00}, 1, 0},
    {0xEF, (uint8_t []){0x00}, 1, 0},
    {0xF8, (uint8_t []){0x00}, 1, 0},
    {0xF9, (uint8_t []){0x00}, 1, 0},
    {0xFA, (uint8_t []){0x00}, 1, 0},
    {0xFB, (uint8_t []){0x00}, 1, 0},
    {0xFC, (uint8_t []){0x00}, 1, 0},
    {0xFD, (uint8_t []){0x00}, 1, 0},
    {0xFE, (uint8_t []){0x00}, 1, 0},
    {0xFF, (uint8_t []){0x00}, 1, 0},
    {0x60, (uint8_t []){0x40}, 1, 0},
    {0x61, (uint8_t []){0x04}, 1, 0},
    {0x62, (uint8_t []){0x00}, 1, 0},
    {0x63, (uint8_t []){0x42}, 1, 0},
    {0x64, (uint8_t []){0xD9}, 1, 0},
    {0x65, (uint8_t []){0x00}, 1, 0},
    {0x66, (uint8_t []){0x00}, 1, 0},
    {0x67, (uint8_t []){0x00}, 1, 0},
    {0x68, (uint8_t []){0x00}, 1, 0},
    {0x69, (uint8_t []){0x00}, 1, 0},
    {0x6A, (uint8_t []){0x00}, 1, 0},
    {0x6B, (uint8_t []){0x00}, 1, 0},
    {0x70, (uint8_t []){0x40}, 1, 0},
    {0x71, (uint8_t []){0x03}, 1, 0},
    {0x72, (uint8_t []){0x00}, 1, 0},
    {0x73, (uint8_t []){0x42}, 1, 0},
    {0x74, (uint8_t []){0xD8}, 1, 0},
    {0x75, (uint8_t []){0x00}, 1, 0},
    {0x76, (uint8_t []){0x00}, 1, 0},
    {0x77, (uint8_t []){0x00}, 1, 0},
    {0x78, (uint8_t []){0x00}, 1, 0},
    {0x79, (uint8_t []){0x00}, 1, 0},
    {0x7A, (uint8_t []){0x00}, 1, 0},
    {0x7B, (uint8_t []){0x00}, 1, 0},
    {0x80, (uint8_t []){0x48}, 1, 0},
    {0x81, (uint8_t []){0x00}, 1, 0},
    {0x82, (uint8_t []){0x06}, 1, 0},
    {0x83, (uint8_t []){0x02}, 1, 0},
    {0x84, (uint8_t []){0xD6}, 1, 0},
    {0x85, (uint8_t []){0x04}, 1, 0},
    {0x86, (uint8_t []){0x00}, 1, 0},
    {0x87, (uint8_t []){0x00}, 1, 0},
    {0x88, (uint8_t []){0x48}, 1, 0},
    {0x89, (uint8_t []){0x00}, 1, 0},
    {0x8A, (uint8_t []){0x08}, 1, 0},
    {0x8B, (uint8_t []){0x02}, 1, 0},
    {0x8C, (uint8_t []){0xD8}, 1, 0},
    {0x8D, (uint8_t []){0x04}, 1, 0},
    {0x8E, (uint8_t []){0x00}, 1, 0},
    {0x8F, (uint8_t []){0x00}, 1, 0},
    {0x90, (uint8_t []){0x48}, 1, 0},
    {0x91, (uint8_t []){0x00}, 1, 0},
    {0x92, (uint8_t []){0x0A}, 1, 0},
    {0x93, (uint8_t []){0x02}, 1, 0},
    {0x94, (uint8_t []){0xDA}, 1, 0},
    {0x95, (uint8_t []){0x04}, 1, 0},
    {0x96, (uint8_t []){0x00}, 1, 0},
    {0x97, (uint8_t []){0x00}, 1, 0},
    {0x98, (uint8_t []){0x48}, 1, 0},
    {0x99, (uint8_t []){0x00}, 1, 0},
    {0x9A, (uint8_t []){0x0C}, 1, 0},
    {0x9B, (uint8_t []){0x02}, 1, 0},
    {0x9C, (uint8_t []){0xDC}, 1, 0},
    {0x9D, (uint8_t []){0x04}, 1, 0},
    {0x9E, (uint8_t []){0x00}, 1, 0},
    {0x9F, (uint8_t []){0x00}, 1, 0},
    {0xA0, (uint8_t []){0x48}, 1, 0},
    {0xA1, (uint8_t []){0x00}, 1, 0},
    {0xA2, (uint8_t []){0x05}, 1, 0},
    {0xA3, (uint8_t []){0x02}, 1, 0},
    {0xA4, (uint8_t []){0xD5}, 1, 0},
    {0xA5, (uint8_t []){0x04}, 1, 0},
    {0xA6, (uint8_t []){0x00}, 1, 0},
    {0xA7, (uint8_t []){0x00}, 1, 0},
    {0xA8, (uint8_t []){0x48}, 1, 0},
    {0xA9, (uint8_t []){0x00}, 1, 0},
    {0xAA, (uint8_t []){0x07}, 1, 0},
    {0xAB, (uint8_t []){0x02}, 1, 0},
    {0xAC, (uint8_t []){0xD7}, 1, 0},
    {0xAD, (uint8_t []){0x04}, 1, 0},
    {0xAE, (uint8_t []){0x00}, 1, 0},
    {0xAF, (uint8_t []){0x00}, 1, 0},
    {0xB0, (uint8_t []){0x48}, 1, 0},
    {0xB1, (uint8_t []){0x00}, 1, 0},
    {0xB2, (uint8_t []){0x09}, 1, 0},
    {0xB3, (uint8_t []){0x02}, 1, 0},
    {0xB4, (uint8_t []){0xD9}, 1, 0},
    {0xB5, (uint8_t []){0x04}, 1, 0},
    {0xB6, (uint8_t []){0x00}, 1, 0},
    {0xB7, (uint8_t []){0x00}, 1, 0},
    {0xB8, (uint8_t []){0x48}, 1, 0},
    {0xB9, (uint8_t []){0x00}, 1, 0},
    {0xBA, (uint8_t []){0x0B}, 1, 0},
    {0xBB, (uint8_t []){0x02}, 1, 0},
    {0xBC, (uint8_t []){0xDB}, 1, 0},
    {0xBD, (uint8_t []){0x04}, 1, 0},
    {0xBE, (uint8_t []){0x00}, 1, 0},
    {0xBF, (uint8_t []){0x00}, 1, 0},
    {0xC0, (uint8_t []){0x10}, 1, 0},
    {0xC1, (uint8_t []){0x47}, 1, 0},
    {0xC2, (uint8_t []){0x56}, 1, 0},
    {0xC3, (uint8_t []){0x65}, 1, 0},
    {0xC4, (uint8_t []){0x74}, 1, 0},
    {0xC5, (uint8_t []){0x88}, 1, 0},
    {0xC6, (uint8_t []){0x99}, 1, 0},
    {0xC7, (uint8_t []){0x01}, 1, 0},
    {0xC8, (uint8_t []){0xBB}, 1, 0},
    {0xC9, (uint8_t []){0xAA}, 1, 0},
    {0xD0, (uint8_t []){0x10}, 1, 0},
    {0xD1, (uint8_t []){0x47}, 1, 0},
    {0xD2, (uint8_t []){0x56}, 1, 0},
    {0xD3, (uint8_t []){0x65}, 1, 0},
    {0xD4, (uint8_t []){0x74}, 1, 0},
    {0xD5, (uint8_t []){0x88}, 1, 0},
    {0xD6, (uint8_t []){0x99}, 1, 0},
    {0xD7, (uint8_t []){0x01}, 1, 0},
    {0xD8, (uint8_t []){0xBB}, 1, 0},
    {0xD9, (uint8_t []){0xAA}, 1, 0},
    {0xF3, (uint8_t []){0x01}, 1, 0},
    {0xF0, (uint8_t []){0x00}, 1, 0},
    {0x35, (uint8_t []){0x00}, 1, 0},  // Tearing Effect Line On
    {0x21, (uint8_t []){0x00}, 1, 0},  // Display Inversion On
    {0x11, (uint8_t []){0x00}, 0, 120}, // Sleep Out + 120ms
    {0x29, (uint8_t []){0x00}, 0, 0},  // Display ON
};

// Forward declaration for touch task callback
static void (*s_touch_callback)(int x, int y) = nullptr;
static void (*s_swipe_callback)(int direction) = nullptr;

// Touch polling task
static void touch_task(void *arg)
{
    uint16_t x = 0, y = 0;
    uint16_t strength = 0;
    uint8_t point_num = 0;
    bool was_touched = false;
    int touch_start_x = -1, touch_start_y = -1;
    int err_count = 0;

    while (true) {
        if (s_touch_handle) {
            esp_err_t ret = esp_lcd_touch_read_data(s_touch_handle);
            if (ret != ESP_OK) {
                err_count++;
                if (err_count % 100 == 1) {  // Print only every 100th error
                    ESP_LOGW("Touch", "I2C read failed (%d errors)", err_count);
                }
                vTaskDelay(pdMS_TO_TICKS(TOUCH_POLL_MS));
                continue;
            }
            err_count = 0;  // Reset on success
            bool touched = esp_lcd_touch_get_coordinates(s_touch_handle, &x, &y, &strength, &point_num, 1);

            if (touched && !was_touched) {
                // Touch started
                touch_start_x = x;
                touch_start_y = y;
                was_touched = true;
            } else if (touched && was_touched) {
                // Touch continuing - check for swipe
                int dx = (int)x - touch_start_x;
                int dy = (int)y - touch_start_y;
                if (abs(dx) > SWIPE_THRESHOLD || abs(dy) > SWIPE_THRESHOLD) {
                    int direction;
                    if (abs(dx) > abs(dy)) {
                        direction = (dx > 0) ? 3 : 2;  // right : left
                    } else {
                        direction = (dy > 0) ? 1 : 0;  // down : up
                    }
                    if (s_swipe_callback) {
                        s_swipe_callback(direction);
                    }
                    was_touched = false;  // Reset after swipe
                }
            } else if (!touched && was_touched) {
                // Touch ended - it was a tap
                if (s_touch_callback) {
                    s_touch_callback(touch_start_x, touch_start_y);
                }
                was_touched = false;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(TOUCH_POLL_MS));
    }
}

namespace esp_brookesia::home_panel {

// Initialize LCD like mimiclaw: GPIO3 reset → 3MHz read ID → 40MHz → vendor init → reset/init/disp_on
static bool init_lcd_like_mimiclaw(esp_lcd_panel_handle_t *out_panel, esp_lcd_panel_io_handle_t *out_io)
{
    // 0. GPIO3 hardware reset before SPI init
    gpio_config_t rst_io = {
        .pin_bit_mask = 1ULL << 3,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&rst_io);
    gpio_set_level(GPIO_NUM_3, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(GPIO_NUM_3, 1);
    vTaskDelay(pdMS_TO_TICKS(10));

    // 1. Panel IO at 3 MHz for ID read
    esp_lcd_panel_io_handle_t io_handle = NULL;
    esp_lcd_panel_io_spi_config_t io_cfg = {
        .cs_gpio_num = 21,
        .dc_gpio_num = -1,
        .spi_mode = 0,
        .pclk_hz = 3 * 1000 * 1000,
        .trans_queue_depth = 10,
        .lcd_cmd_bits = 32,
        .lcd_param_bits = 8,
        .flags = {
            .quad_mode = 1,
            .lsb_first = 0,
        },
    };

    esp_err_t err = esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST, &io_cfg, &io_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Panel IO init failed: %s", esp_err_to_name(err));
        return false;
    }

    // 2. Read LCD ID at 3 MHz
    uint8_t id_data[4] = {0};
    uint32_t read_cmd = 0x04;
    read_cmd <<= 8;
    read_cmd |= 0x0BULL << 24;
    err = esp_lcd_panel_io_rx_param(io_handle, read_cmd, id_data, sizeof(id_data));
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "LCD ID: %02X %02X %02X %02X", id_data[0], id_data[1], id_data[2], id_data[3]);
    } else {
        ESP_LOGW(TAG, "LCD ID read failed: %s", esp_err_to_name(err));
    }

    // 3. Re-create panel IO at 40 MHz
    esp_lcd_panel_io_del(io_handle);
    io_cfg.pclk_hz = 40 * 1000 * 1000;
    err = esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST, &io_cfg, &io_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Panel IO re-init at 40MHz failed: %s", esp_err_to_name(err));
        return false;
    }

    // 4. ST77916 driver with vendor init
    esp_lcd_panel_handle_t panel_handle = NULL;
    st77916_vendor_config_t vendor_cfg = {
        .init_cmds = s_vendor_init,
        .init_cmds_size = sizeof(s_vendor_init) / sizeof(s_vendor_init[0]),
        .flags = { .use_qspi_interface = 1 },
    };
    esp_lcd_panel_dev_config_t panel_cfg = {
        .reset_gpio_num = 3,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
        .vendor_config = &vendor_cfg,
    };

    err = esp_lcd_new_panel_st77916(io_handle, &panel_cfg, &panel_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "ST77916 driver init failed: %s", esp_err_to_name(err));
        return false;
    }

    // 5. Reset + init + display on
    esp_lcd_panel_reset(panel_handle);
    esp_lcd_panel_init(panel_handle);
    esp_lcd_panel_disp_on_off(panel_handle, true);

    ESP_LOGI(TAG, "ST77916 LCD initialized (mimiclaw style)");

    *out_panel = panel_handle;
    *out_io = io_handle;
    return true;
}

bool UIManager::init()
{
    ESP_LOGI(TAG, "Initializing UI manager");

    // Delete board manager's LCD panel and IO (we'll create our own)
    void *handles = nullptr;
    auto ret = esp_board_manager_get_device_handle(ESP_BOARD_DEVICE_NAME_DISPLAY_LCD, &handles);
    if (ret == ESP_OK && handles != nullptr) {
        auto *lcd_handles = reinterpret_cast<dev_display_lcd_handles_t *>(handles);
        if (lcd_handles->panel_handle) {
            esp_lcd_panel_del(lcd_handles->panel_handle);
            lcd_handles->panel_handle = nullptr;
        }
        if (lcd_handles->io_handle) {
            esp_lcd_panel_io_del(lcd_handles->io_handle);
            lcd_handles->io_handle = nullptr;
        }
        ESP_LOGI(TAG, "Deleted board manager's LCD handles");
    }

    // Initialize LCD like mimiclaw (bypasses board manager's LCD init)
    if (!init_lcd_like_mimiclaw(&s_panel_handle, &s_io_handle)) {
        ESP_LOGE(TAG, "Failed to init LCD");
        return false;
    }

    // Set LCD backlight to 100% (LEDC channel 0, GPIO 5, already init by board manager)
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 8191);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
    ESP_LOGI(TAG, "LCD backlight set to 100%%");

    // Get touch handle from board manager
    void *touch_handles = nullptr;
    auto touch_ret = esp_board_manager_get_device_handle("lcd_touch", &touch_handles);
    if (touch_ret == ESP_OK && touch_handles != nullptr) {
        auto *lcd_touch = reinterpret_cast<dev_lcd_touch_i2c_handles_t *>(touch_handles);
        s_touch_handle = lcd_touch->touch_handle;
        ESP_LOGI(TAG, "Touch handle: %p", s_touch_handle);

        // Register touch callbacks
        s_touch_callback = [](int x, int y) {
            UIManager::get_instance().handle_touch(x, y);
        };
        s_swipe_callback = [](int direction) {
            UIManager::get_instance().handle_swipe(direction);
        };

        // Start touch polling task
        xTaskCreate(touch_task, "touch", 4096, nullptr, 3, &s_touch_task_handle);
        ESP_LOGI(TAG, "Touch task started");
    } else {
        ESP_LOGW(TAG, "Touch handle not found, touch disabled");
    }

    // Configure emote
    emote_config_t config = {
        .flags = {
            .swap = true,
            .double_buffer = true,
            .buff_dma = true,
        },
        .gfx_emote = {
            .h_res = SCREEN_WIDTH,
            .v_res = SCREEN_HEIGHT,
            .fps = 30,
        },
        .buffers = {
            .buf_pixels = SCREEN_WIDTH * 16,
        },
        .task = {
            .task_priority = 5,
            .task_stack = 6 * 1024,
            .task_affinity = -1,
            .task_stack_in_ext = false,
        },
        .flush_cb = ui_flush_callback,
        .update_cb = nullptr,
    };

    s_emote_handle = emote_init(&config);
    if (!s_emote_handle) {
        ESP_LOGE(TAG, "Failed to init emote");
        return false;
    }

    // Register IO callback for SPI transfer completion
    if (s_io_handle) {
        const esp_lcd_panel_io_callbacks_t cbs = {
            .on_color_trans_done = ui_flush_io_ready_callback,
        };
        esp_lcd_panel_io_register_event_callbacks(s_io_handle, &cbs, s_emote_handle);
    }

    // Load emote assets from spiffs_data partition (mmap format)
    emote_data_t assets = {
        .type = EMOTE_SOURCE_PARTITION,
        .source = { .partition_label = "spiffs_data" },
        .flags = { .mmap_enable = true },
    };
    auto load_ret = emote_mount_and_load_assets(s_emote_handle, &assets);
    if (load_ret != ESP_OK) {
        ESP_LOGW(TAG, "Failed to load emote assets: %s", esp_err_to_name(load_ret));
    } else {
        ESP_LOGI(TAG, "Emote assets loaded from spiffs_data");
    }

    // Show default happy emoji
    emote_set_anim_emoji(s_emote_handle, "happy");

    // Test all emoji names to see which ones exist
    const char* test_emojis[] = {
        "neutral", "happy", "sad", "surprised", "thinking",
        "sleeping", "excited", "worried", "love",
        "blink", "wink", "angry", "confused", "cool",
        "cry", "laugh", "shock", "smile", "tired", "vomit"
    };
    int test_count = sizeof(test_emojis) / sizeof(test_emojis[0]);
    ESP_LOGI(TAG, "=== Testing %d emoji names ===", test_count);
    for (int i = 0; i < test_count; i++) {
        esp_err_t ret = emote_set_anim_emoji(s_emote_handle, test_emojis[i]);
        if (ret == ESP_OK) {
            ESP_LOGI(TAG, "  [%d] '%s' -> OK", i, test_emojis[i]);
        } else {
            ESP_LOGW(TAG, "  [%d] '%s' -> FAIL (%s)", i, test_emojis[i], esp_err_to_name(ret));
        }
    }
    ESP_LOGI(TAG, "=== Emoji test complete ===");

    // Restore happy
    emote_set_anim_emoji(s_emote_handle, "happy");

    // Force initial refresh
    emote_notify_all_refresh(s_emote_handle);

    ESP_LOGI(TAG, "UI manager initialized with emote display");
    return true;
}

bool UIManager::start()
{
    ESP_LOGI(TAG, "Starting UI manager");
    switch_page(UIPage::WATCH_FACE);
    return true;
}

void UIManager::stop() { ESP_LOGI(TAG, "Stopping UI manager"); }

void UIManager::switch_page(UIPage page)
{
    if (current_page_ != page) {
        previous_page_ = current_page_;
        current_page_ = page;
        ESP_LOGI(TAG, "Switching to page: %d", static_cast<int>(page));
        if (callbacks_.on_page_changed) {
            callbacks_.on_page_changed(page);
        }
    }
}

void UIManager::update_watch_face(const SensorData& data) {}
void UIManager::update_home_control(const std::vector<SmartDevice>& devices) {}
void UIManager::update_ai_chat(const std::string& message, bool is_user) {}
void UIManager::show_emotion(Emotion emotion)
{
    // Map Emotion enum to actual emoji names in asset
    static const char* emotion_names[] = {
        "neutral",      // NEUTRAL
        "happy",        // HAPPY
        "sad",          // SAD
        "surprised",    // SURPRISED
        "thinking",     // THINKING
        "sleepy",       // SLEEPING (was "sleeping", actual name is "sleepy")
        "laughing",     // EXCITED (was "excited", actual name is "laughing")
        "confused",     // WORRIED (was "worried", actual name is "confused")
        "loving"        // LOVE (was "love", actual name is "loving")
    };
    int idx = static_cast<int>(emotion);
    if (idx >= 0 && idx < 9 && s_emote_handle) {
        ESP_LOGI(TAG, "Showing emotion: %s", emotion_names[idx]);
        esp_err_t ret = emote_set_anim_emoji(s_emote_handle, emotion_names[idx]);
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "emote_set_anim_emoji('%s') failed: %s", emotion_names[idx], esp_err_to_name(ret));
        }
    }
}

void UIManager::show_notification(const std::string& text, uint32_t duration_ms)
{
    ESP_LOGI(TAG, "Notification: %s", text.c_str());
    if (s_emote_handle) {
        emote_set_event_msg(s_emote_handle, EMOTE_MGR_EVT_SYS, text.c_str());
    }
}

void UIManager::handle_touch(int x, int y)
{
    ESP_LOGI(TAG, "Touch at (%d, %d)", x, y);

    // Tap action depends on current page
    switch (current_page_) {
        case UIPage::WATCH_FACE:
            show_notification("Tapped!", 2000);
            break;
        case UIPage::HOME_CONTROL:
            show_notification("Toggle device", 2000);
            break;
        case UIPage::AI_CHAT:
            show_notification("Listening...", 2000);
            break;
        default:
            break;
    }

    // TODO: Cycle through emotions for testing (remove later)
    // static int emotion_idx = 0;
    // static const Emotion emotions[] = {
    //     Emotion::NEUTRAL, Emotion::HAPPY, Emotion::SAD, Emotion::SURPRISED,
    //     Emotion::THINKING, Emotion::SLEEPING, Emotion::EXCITED, Emotion::WORRIED, Emotion::LOVE
    // };
    // static const int emotion_count = 9;
    // show_emotion(emotions[emotion_idx]);
    // emotion_idx = (emotion_idx + 1) % emotion_count;
}

void UIManager::handle_swipe(int direction)
{
    const char* dir_names[] = {"UP", "DOWN", "LEFT", "RIGHT"};
    ESP_LOGI(TAG, "Swipe %s (current page: %d)", dir_names[direction], static_cast<int>(current_page_));

    // Left/Right swipe → page navigation
    if (direction == 2) {  // LEFT → next page
        switch (current_page_) {
            case UIPage::WATCH_FACE:
                switch_page(UIPage::HOME_CONTROL);
                show_emotion(Emotion::HAPPY);
                show_notification("Home Control", 2000);
                break;
            case UIPage::HOME_CONTROL:
                switch_page(UIPage::AI_CHAT);
                show_emotion(Emotion::THINKING);
                show_notification("AI Chat", 2000);
                break;
            case UIPage::AI_CHAT:
                switch_page(UIPage::SETTINGS);
                show_notification("Settings", 2000);
                break;
            default:
                break;
        }
    } else if (direction == 3) {  // RIGHT → previous page
        switch (current_page_) {
            case UIPage::HOME_CONTROL:
                switch_page(UIPage::WATCH_FACE);
                show_emotion(Emotion::NEUTRAL);
                show_notification("Watch Face", 2000);
                break;
            case UIPage::AI_CHAT:
                switch_page(UIPage::HOME_CONTROL);
                show_emotion(Emotion::HAPPY);
                show_notification("Home Control", 2000);
                break;
            case UIPage::SETTINGS:
                switch_page(UIPage::AI_CHAT);
                show_emotion(Emotion::THINKING);
                show_notification("AI Chat", 2000);
                break;
            default:
                break;
        }
    }
}

void UIManager::draw_watch_face() {}
void UIManager::draw_home_control() {}
void UIManager::draw_ai_chat() {}
void UIManager::draw_device_list() {}
void UIManager::draw_scene_list() {}
void UIManager::draw_status() {}
void UIManager::draw_notification() {}

} // namespace esp_brookesia::home_panel
