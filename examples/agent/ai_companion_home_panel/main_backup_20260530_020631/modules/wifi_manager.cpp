/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "wifi_manager.hpp"
#include <cstring>
#include "esp_netif.h"
#include "esp_event_loop.h"
#include "nvs_flash.h"

static const char* TAG = "WiFiMgr";

namespace esp_brookesia::home_panel {

bool WiFiManager::init()
{
    ESP_LOGI(TAG, "Initializing WiFi manager");

    // Initialize NVS
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    // Initialize network interface
    esp_err_t net_ret = esp_netif_init();
    if (net_ret != ESP_OK && net_ret != ESP_ERR_INVALID_STATE) {
        ESP_ERROR_CHECK(net_ret);
    }

    // Create event loop (may already exist from board_manager/services)
    esp_err_t evt_ret = esp_event_loop_create_default();
    if (evt_ret != ESP_OK && evt_ret != ESP_ERR_INVALID_STATE) {
        ESP_ERROR_CHECK(evt_ret);
    }
    esp_netif_create_default_wifi_sta();

    // Initialize WiFi
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    // Register event handlers
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, this, nullptr));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        IP_EVENT, IP_EVENT_STA_GOT_IP, &ip_event_handler, this, nullptr));

    ESP_LOGI(TAG, "WiFi manager initialized");
    return true;
}

bool WiFiManager::connect(const std::string& ssid, const std::string& password)
{
    if (ssid.empty()) {
        ESP_LOGE(TAG, "SSID is empty");
        return false;
    }

    ssid_ = ssid;
    password_ = password;
    state_ = WiFiState::CONNECTING;

    ESP_LOGI(TAG, "Connecting to WiFi: %s", ssid.c_str());

    wifi_config_t wifi_config = {};
    strncpy((char*)wifi_config.sta.ssid, ssid.c_str(), sizeof(wifi_config.sta.ssid) - 1);
    strncpy((char*)wifi_config.sta.password, password.c_str(), sizeof(wifi_config.sta.password) - 1);

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    if (callbacks_.on_state_changed) {
        callbacks_.on_state_changed(WiFiState::CONNECTING);
    }

    return true;
}

void WiFiManager::disconnect()
{
    esp_wifi_disconnect();
    esp_wifi_stop();
    state_ = WiFiState::DISCONNECTED;
    ip_address_.clear();

    if (callbacks_.on_state_changed) {
        callbacks_.on_state_changed(WiFiState::DISCONNECTED);
    }
}

void WiFiManager::wifi_event_handler(void* arg, esp_event_base_t event_base,
                                      int32_t event_id, void* event_data)
{
    auto* manager = static_cast<WiFiManager*>(arg);

    switch (event_id) {
    case WIFI_EVENT_STA_START:
        ESP_LOGI(TAG, "WiFi started, connecting...");
        esp_wifi_connect();
        break;

    case WIFI_EVENT_STA_CONNECTED:
        ESP_LOGI(TAG, "Connected to AP");
        break;

    case WIFI_EVENT_STA_DISCONNECTED:
        ESP_LOGW(TAG, "Disconnected from AP");
        manager->state_ = WiFiState::DISCONNECTED;
        manager->ip_address_.clear();

        if (manager->callbacks_.on_state_changed) {
            manager->callbacks_.on_state_changed(WiFiState::DISCONNECTED);
        }

        // Auto reconnect
        ESP_LOGI(TAG, "Reconnecting...");
        esp_wifi_connect();
        break;

    default:
        break;
    }
}

void WiFiManager::ip_event_handler(void* arg, esp_event_base_t event_base,
                                    int32_t event_id, void* event_data)
{
    auto* manager = static_cast<WiFiManager*>(arg);

    if (event_id == IP_EVENT_STA_GOT_IP) {
        auto* event = static_cast<ip_event_got_ip_t*>(event_data);
        char ip_str[16];
        snprintf(ip_str, sizeof(ip_str), IPSTR, IP2STR(&event->ip_info.ip));

        manager->ip_address_ = ip_str;
        manager->state_ = WiFiState::CONNECTED;

        ESP_LOGI(TAG, "Got IP: %s", ip_str);

        if (manager->callbacks_.on_state_changed) {
            manager->callbacks_.on_state_changed(WiFiState::CONNECTED);
        }

        if (manager->callbacks_.on_ip_obtained) {
            manager->callbacks_.on_ip_obtained(manager->ip_address_);
        }
    }
}

} // namespace esp_brookesia::home_panel
