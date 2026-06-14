/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "button_manager.hpp"
#include "esp_log.h"
#include "driver/gpio.h"

static const char* TAG = "ButtonMgr";

namespace esp_brookesia::home_panel {

// ===== Task wrapper =====
static void button_task(void* arg)
{
    auto* mgr = static_cast<ButtonManager*>(arg);
    while (true) {
        mgr->process();
        vTaskDelay(pdMS_TO_TICKS(ButtonManager::POLL_INTERVAL_MS));
    }
}

// ===== Lifecycle =====

bool ButtonManager::init()
{
    ESP_LOGI(TAG, "Initializing ButtonManager (GPIO%d)", BOOT_BUTTON_GPIO);

    // Configure BOOT button GPIO as input with pull-up (active low)
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << BOOT_BUTTON_GPIO),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    esp_err_t err = gpio_config(&io_conf);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to configure GPIO%d: %s", BOOT_BUTTON_GPIO, esp_err_to_name(err));
        return false;
    }

    reset_state();
    ESP_LOGI(TAG, "ButtonManager initialized");
    return true;
}

bool ButtonManager::start()
{
    if (running_) {
        ESP_LOGW(TAG, "Already running");
        return true;
    }
    running_ = true;
    BaseType_t ret = xTaskCreatePinnedToCore(
        button_task,
        "btn_task",
        4096,
        this,
        5,  // priority
        &task_handle_,
        0   // core 0
    );
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create button task");
        running_ = false;
        return false;
    }
    ESP_LOGI(TAG, "ButtonManager started");
    return true;
}

void ButtonManager::stop()
{
    running_ = false;
    if (task_handle_) {
        vTaskDelete(task_handle_);
        task_handle_ = nullptr;
    }
    ESP_LOGI(TAG, "ButtonManager stopped");
}

ButtonManager::~ButtonManager()
{
    stop();
}

// ===== Mode =====

void ButtonManager::set_mode(ButtonMode mode)
{
    if (mode_ != mode) {
        ESP_LOGI(TAG, "Button mode: %d -> %d", static_cast<int>(mode_), static_cast<int>(mode));
        mode_ = mode;
        if (callbacks_.on_mode_changed) {
            callbacks_.on_mode_changed(mode);
        }
    }
}

// ===== GPIO reading =====

bool ButtonManager::is_button_pressed() const
{
    int level = gpio_get_level(BOOT_BUTTON_GPIO);
    return BUTTON_ACTIVE_LOW ? (level == 0) : (level == 1);
}

uint32_t ButtonManager::get_tick_ms() const
{
    return xTaskGetTickCount() * portTICK_PERIOD_MS;
}

// ===== State machine =====

void ButtonManager::process()
{
    if (!running_) return;

    switch (state_) {
    case ButtonState::IDLE:
        handle_idle();
        break;
    case ButtonState::PRESSED:
        handle_pressed();
        break;
    case ButtonState::WAIT_MULTI_CLICK:
        handle_wait_multi_click();
        break;
    case ButtonState::HELD:
        handle_held();
        break;
    }
}

void ButtonManager::handle_idle()
{
    if (is_button_pressed()) {
        uint32_t now = get_tick_ms();
        // Debounce: ignore re-press within debounce window
        if (now - last_release_time_ < DEBOUNCE_MS) {
            return;
        }
        press_start_time_ = now;
        state_ = ButtonState::PRESSED;
        ESP_LOGD(TAG, "Button pressed");
    }
}

void ButtonManager::handle_pressed()
{
    uint32_t now = get_tick_ms();
    uint32_t held_duration = now - press_start_time_;

    if (!is_button_pressed()) {
        // Button released
        last_release_time_ = now;
        click_count_++;
        ESP_LOGD(TAG, "Button released after %lu ms, click_count=%d", held_duration, click_count_);

        if (held_duration >= MEDIUM_PRESS_MIN_MS && held_duration <= MEDIUM_PRESS_MAX_MS) {
            // Medium press (1-2s) - emit immediately
            emit_event(ButtonEvent::MEDIUM_PRESS);
            reset_state();
        } else if (held_duration < MEDIUM_PRESS_MIN_MS) {
            // Short press - could be part of multi-click
            // Determine timeout based on current click count
            if (click_count_ >= 3) {
                // Triple click detected
                emit_event(ButtonEvent::TRIPLE_CLICK);
                reset_state();
            } else if (click_count_ >= 2) {
                // Wait for possible third click - absolute deadline from first click
                multi_click_timeout_ = first_click_time_ + TRIPLE_CLICK_TIMEOUT_MS;
                state_ = ButtonState::WAIT_MULTI_CLICK;
            } else {
                // First click - record time and wait for double click
                first_click_time_ = now;
                multi_click_timeout_ = now + DOUBLE_CLICK_TIMEOUT_MS;
                state_ = ButtonState::WAIT_MULTI_CLICK;
            }
        } else {
            // Was held but released - shouldn't normally happen here
            // because held state handles long durations
            if (click_count_ == 1) {
                emit_event(ButtonEvent::SINGLE_CLICK);
            }
            reset_state();
        }
    } else {
        // Still pressed - transition to HELD once past LONG_PRESS_MIN_MS
        if (held_duration >= LONG_PRESS_MIN_MS) {
            state_ = ButtonState::HELD;
        }
    }
}

void ButtonManager::handle_wait_multi_click()
{
    uint32_t now = get_tick_ms();

    if (is_button_pressed()) {
        // New press started - go back to PRESSED state
        press_start_time_ = now;
        state_ = ButtonState::PRESSED;
        ESP_LOGD(TAG, "Multi-click: new press detected");
        return;
    }

    // Check timeout
    if (now >= multi_click_timeout_) {
        // Timeout expired - emit the accumulated click event
        switch (click_count_) {
        case 1:
            emit_event(ButtonEvent::SINGLE_CLICK);
            break;
        case 2:
            emit_event(ButtonEvent::DOUBLE_CLICK);
            break;
        default:
            // Should have been caught earlier
            emit_event(ButtonEvent::SINGLE_CLICK);
            break;
        }
        reset_state();
    }
}

void ButtonManager::handle_held()
{
    uint32_t now = get_tick_ms();
    uint32_t held_duration = now - press_start_time_;

    // HELD state is entered when held_duration >= LONG_PRESS_MIN_MS
    // Check for extra long press first (highest priority while held)
    if (held_duration >= EXTRA_LONG_PRESS_MS) {
        emit_event(ButtonEvent::EXTRA_LONG_PRESS);
        // Wait for release
        while (is_button_pressed()) {
            vTaskDelay(pdMS_TO_TICKS(POLL_INTERVAL_MS));
        }
        last_release_time_ = get_tick_ms();
        reset_state();
        return;
    }

    if (!is_button_pressed()) {
        // Released during held state
        last_release_time_ = now;

        if (held_duration >= LONG_PRESS_MIN_MS && held_duration <= LONG_PRESS_MAX_MS) {
            emit_event(ButtonEvent::LONG_PRESS);
        } else if (held_duration >= MEDIUM_PRESS_MIN_MS && held_duration <= MEDIUM_PRESS_MAX_MS) {
            emit_event(ButtonEvent::MEDIUM_PRESS);
        }
        reset_state();
    }
}

// ===== Event dispatch =====

void ButtonManager::emit_event(ButtonEvent event)
{
    const char* names[] = {
        "SINGLE_CLICK", "DOUBLE_CLICK", "TRIPLE_CLICK",
        "MEDIUM_PRESS", "LONG_PRESS", "EXTRA_LONG_PRESS"
    };
    ESP_LOGI(TAG, "Button event: %s (mode=%d)",
             names[static_cast<int>(event)], static_cast<int>(mode_));

    if (callbacks_.on_boot_button_event) {
        callbacks_.on_boot_button_event(event);
    }
}

void ButtonManager::reset_state()
{
    state_ = ButtonState::IDLE;
    click_count_ = 0;
    press_start_time_ = 0;
    multi_click_timeout_ = 0;
    first_click_time_ = 0;
}

} // namespace esp_brookesia::home_panel
