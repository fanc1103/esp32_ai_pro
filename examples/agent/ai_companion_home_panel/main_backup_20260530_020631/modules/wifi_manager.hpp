/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include <string>
#include <functional>
#include "esp_log.h"
#include "esp_wifi.h"
#include "esp_event.h"

namespace esp_brookesia::home_panel {

/**
 * @brief WiFi connection state
 */
enum class WiFiState {
    DISCONNECTED,
    CONNECTING,
    CONNECTED,
    FAILED
};

/**
 * @brief WiFi callbacks
 */
struct WiFiCallbacks {
    std::function<void(WiFiState)> on_state_changed;
    std::function<void(const std::string&)> on_ip_obtained;
};

/**
 * @brief WiFi Manager
 */
class WiFiManager {
public:
    static WiFiManager& get_instance() {
        static WiFiManager instance;
        return instance;
    }

    /**
     * @brief Initialize WiFi
     */
    bool init();

    /**
     * @brief Connect to WiFi
     */
    bool connect(const std::string& ssid, const std::string& password);

    /**
     * @brief Disconnect
     */
    void disconnect();

    /**
     * @brief Get current state
     */
    WiFiState get_state() const { return state_; }

    /**
     * @brief Check if connected
     */
    bool is_connected() const { return state_ == WiFiState::CONNECTED; }

    /**
     * @brief Get IP address
     */
    std::string get_ip() const { return ip_address_; }

    /**
     * @brief Set callbacks
     */
    void set_callbacks(const WiFiCallbacks& callbacks) { callbacks_ = callbacks; }

private:
    WiFiManager() = default;
    ~WiFiManager() = default;
    WiFiManager(const WiFiManager&) = delete;
    WiFiManager& operator=(const WiFiManager&) = delete;

    static void wifi_event_handler(void* arg, esp_event_base_t event_base,
                                   int32_t event_id, void* event_data);
    static void ip_event_handler(void* arg, esp_event_base_t event_base,
                                 int32_t event_id, void* event_data);

    WiFiCallbacks callbacks_;
    WiFiState state_ = WiFiState::DISCONNECTED;
    std::string ip_address_;
    std::string ssid_;
    std::string password_;
};

} // namespace esp_brookesia::home_panel
