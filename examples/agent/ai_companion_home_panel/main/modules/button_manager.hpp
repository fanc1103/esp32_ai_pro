/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include <functional>
#include <cstdint>
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/timers.h"

namespace esp_brookesia::home_panel {

/**
 * @brief BOOT button events (GPIO0)
 */
enum class ButtonEvent {
    SINGLE_CLICK,       // Single click
    DOUBLE_CLICK,       // Double click within 300ms
    TRIPLE_CLICK,       // Triple click within 500ms
    MEDIUM_PRESS,       // Held 1-2 seconds
    LONG_PRESS,         // Held 3-5 seconds
    EXTRA_LONG_PRESS,   // Held >5 seconds
};

/**
 * @brief PWR button events (hardware-controlled)
 */
enum class PWRButtonEvent {
    SHORT_PRESS,        // Short press - screen on/off
    LONG_PRESS_3S,      // Long press 3s - quick menu
    LONG_PRESS_5S,      // Long press 5s - force power off
};

/**
 * @brief Button mode - determines behavior per UI page
 */
enum class ButtonMode {
    DEFAULT,            // Default mode
    AI_CHAT,            // AI conversation mode
    NAVIGATION,         // Navigation mode
    MUSIC_PLAYER,       // Music player mode
};

/**
 * @brief Button state machine states
 */
enum class ButtonState {
    IDLE,
    PRESSED,
    WAIT_MULTI_CLICK,   // Waiting for double/triple click timeout
    HELD,               // Button held, checking duration
};

/**
 * @brief Button manager callbacks
 */
struct ButtonCallbacks {
    std::function<void(ButtonEvent)> on_boot_button_event;
    std::function<void(PWRButtonEvent)> on_pwr_button_event;
    std::function<void(ButtonMode)> on_mode_changed;
};

/**
 * @brief Button Manager - handles GPIO0 BOOT button and PWR button events
 */
class ButtonManager {
public:
    static ButtonManager& get_instance() {
        static ButtonManager instance;
        return instance;
    }

    /**
     * @brief Initialize button GPIO and timer
     */
    bool init();

    /**
     * @brief Start button monitoring task
     */
    bool start();

    /**
     * @brief Stop button monitoring
     */
    void stop();

    /**
     * @brief Set button mode based on current UI page
     */
    void set_mode(ButtonMode mode);

    /**
     * @brief Get current button mode
     */
    ButtonMode get_mode() const { return mode_; }

    /**
     * @brief Get current button state (for debugging)
     */
    ButtonState get_state() const { return state_; }

    /**
     * @brief Set callbacks
     */
    void set_callbacks(const ButtonCallbacks& cbs) { callbacks_ = cbs; }

    /**
     * @brief Check if button is currently pressed (for external polling)
     */
    bool is_button_pressed() const;

    /**
     * @brief Process button state machine (call from polling task)
     *        Public so the task function can access it
     */
    void process();

    // Polling interval for the button task. Public for the same reason as process():
    // the free-function task wrapper in button_manager.cpp reads it.
    static constexpr uint32_t POLL_INTERVAL_MS = 10;

private:
    ButtonManager() = default;
    ~ButtonManager();
    ButtonManager(const ButtonManager&) = delete;
    ButtonManager& operator=(const ButtonManager&) = delete;

    // State machine handlers
    void handle_idle();
    void handle_pressed();
    void handle_wait_multi_click();
    void handle_held();

    // Event dispatch
    void emit_event(ButtonEvent event);
    void reset_state();

    // Time helpers
    uint32_t get_tick_ms() const;

    // GPIO
    static constexpr gpio_num_t BOOT_BUTTON_GPIO = GPIO_NUM_0;
    static constexpr bool BUTTON_ACTIVE_LOW = true;

    // Time thresholds (ms)
    static constexpr uint32_t DEBOUNCE_MS = 50;
    static constexpr uint32_t DOUBLE_CLICK_TIMEOUT_MS = 300;
    static constexpr uint32_t TRIPLE_CLICK_TIMEOUT_MS = 500;
    static constexpr uint32_t MEDIUM_PRESS_MIN_MS = 1000;
    static constexpr uint32_t MEDIUM_PRESS_MAX_MS = 2000;
    static constexpr uint32_t LONG_PRESS_MIN_MS = 3000;
    static constexpr uint32_t LONG_PRESS_MAX_MS = 5000;
    static constexpr uint32_t EXTRA_LONG_PRESS_MS = 5000;

    // State
    ButtonState state_ = ButtonState::IDLE;
    ButtonMode mode_ = ButtonMode::DEFAULT;
    ButtonCallbacks callbacks_;

    // Timing
    uint32_t press_start_time_ = 0;
    uint32_t last_release_time_ = 0;
    uint32_t multi_click_timeout_ = 0;
    uint32_t first_click_time_ = 0;  // Absolute time of first click release
    int click_count_ = 0;

    // Task
    TaskHandle_t task_handle_ = nullptr;
    bool running_ = false;
};

} // namespace esp_brookesia::home_panel
