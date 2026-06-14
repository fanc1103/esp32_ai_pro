/* SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD */
/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <string>
#include "esp_err.h"
#include "esp_http_server.h"

namespace esp_brookesia::home_panel {

struct WiFiCredentials {
    std::string ssid;
    std::string password;
};

class WiFiProvision {
public:
    static WiFiProvision& get_instance();

    // Load credentials from NVS. Returns true if found.
    bool load_credentials(WiFiCredentials& out);

    // Save credentials to NVS.
    bool save_credentials(const std::string& ssid, const std::string& password);

    // Clear saved credentials from NVS.
    bool clear_credentials();

    // Start SoftAP + HTTP server for provisioning.
    // Blocks until user submits WiFi credentials via web page.
    // Returns the credentials entered by the user.
    bool start_provisioning(WiFiCredentials& out);

    // Stop provisioning (stop HTTP server and SoftAP).
    void stop_provisioning();

private:
    WiFiProvision() = default;
    void start_softap();
    void stop_softap();
    void start_http_server();
    void stop_http_server();

    httpd_handle_t server_ = nullptr;
    bool running_ = false;
};

} // namespace esp_brookesia::home_panel
