/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include <string>
#include <vector>
#include <functional>
#include "esp_log.h"
#include "sensor_manager.hpp"
#include "home_control.hpp"
#include "ai_interaction.hpp"

namespace esp_brookesia::home_panel {

/**
 * @brief UI page types
 */
enum class UIPage {
    WATCH_FACE,     // Watch face with time
    HOME_CONTROL,   // Home control panel
    AI_CHAT,        // AI conversation
    DEVICE_LIST,    // Device list
    SCENE_LIST,     // Scene list
    STATUS,         // System status
    SETTINGS        // Settings
};

/**
 * @brief UI callbacks
 */
struct UICallbacks {
    std::function<void(UIPage)> on_page_changed;
    std::function<void(const std::string&)> on_device_selected;
    std::function<void(const std::string&)> on_scene_selected;
    std::function<void()> on_voice_button_pressed;
};

/**
 * @brief UI Manager - manages the display
 */
class UIManager {
public:
    static UIManager& get_instance() {
        static UIManager instance;
        return instance;
    }

    /**
     * @brief Initialize UI manager
     */
    bool init();

    /**
     * @brief Start UI updates
     */
    bool start();

    /**
     * @brief Stop UI updates
     */
    void stop();

    /**
     * @brief Switch to page
     */
    void switch_page(UIPage page);

    /**
     * @brief Get current page
     */
    UIPage get_current_page() const { return current_page_; }

    /**
     * @brief Update watch face
     */
    void update_watch_face(const SensorData& data);

    /**
     * @brief Update home control page
     */
    void update_home_control(const std::vector<SmartDevice>& devices);

    /**
     * @brief Update AI chat page
     */
    void update_ai_chat(const std::string& message, bool is_user);

    /**
     * @brief Show emotion
     */
    void show_emotion(Emotion emotion);

    /**
     * @brief Show notification
     */
    void show_notification(const std::string& text, uint32_t duration_ms = 3000);

    /**
     * @brief Set callbacks
     */
    void set_callbacks(const UICallbacks& callbacks) { callbacks_ = callbacks; }

    /**
     * @brief Handle touch event
     */
    void handle_touch(int x, int y);

    /**
     * @brief Handle swipe gesture
     */
    void handle_swipe(int direction);  // 0=up, 1=down, 2=left, 3=right

private:
    UIManager() = default;
    ~UIManager() = default;
    UIManager(const UIManager&) = delete;
    UIManager& operator=(const UIManager&) = delete;

    void draw_watch_face();
    void draw_home_control();
    void draw_ai_chat();
    void draw_device_list();
    void draw_scene_list();
    void draw_status();
    void draw_notification();

    UICallbacks callbacks_;
    UIPage current_page_ = UIPage::WATCH_FACE;
    UIPage previous_page_ = UIPage::WATCH_FACE;

    // Chat history
    struct ChatMessage {
        std::string text;
        bool is_user;
        Emotion emotion;
    };
    std::vector<ChatMessage> chat_history_;

    // Notification
    std::string notification_text_;
    uint32_t notification_end_time_ = 0;
    bool notification_visible_ = false;

    // Animation state
    int emotion_animation_frame_ = 0;
    bool screen_on_ = true;
};

} // namespace esp_brookesia::home_panel
