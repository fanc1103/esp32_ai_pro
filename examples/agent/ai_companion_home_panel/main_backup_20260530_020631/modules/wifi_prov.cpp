/* SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD */
/* SPDX-License-Identifier: Apache-2.0 */
#include "wifi_prov.hpp"
#include <cstring>
#include "esp_log.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"

static const char* TAG = "WiFiProv";

static const char* NVS_NAMESPACE = "wifi_cred";
static const char* NVS_KEY_SSID  = "ssid";
static const char* NVS_KEY_PASS  = "password";

static EventGroupHandle_t s_prov_event_group;
static const int PROV_DONE_BIT = BIT0;

// Captive portal HTML page
static const char PROV_PAGE_HTML[] = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>WiFi 配置</title>
<style>
*{box-sizing:border-box;margin:0;padding:0}
body{font-family:-apple-system,sans-serif;background:#f0f2f5;display:flex;justify-content:center;align-items:center;min-height:100vh}
.card{background:#fff;border-radius:16px;box-shadow:0 4px 20px rgba(0,0,0,.1);padding:32px;width:90%;max-width:360px}
h1{text-align:center;font-size:1.5em;margin-bottom:8px;color:#333}
p.sub{text-align:center;color:#888;font-size:.85em;margin-bottom:24px}
label{display:block;font-size:.9em;color:#555;margin-bottom:4px;margin-top:16px}
input[type=text],input[type=password]{width:100%;padding:12px;border:1px solid #ddd;border-radius:8px;font-size:1em;outline:none;transition:border .2s}
input:focus{border-color:#4a90d9}
.btn{width:100%;padding:14px;background:#4a90d9;color:#fff;border:none;border-radius:8px;font-size:1.1em;cursor:pointer;margin-top:24px;transition:background .2s}
.btn:hover{background:#357abd}
.icon{text-align:center;font-size:2.5em;margin-bottom:12px}
.status{text-align:center;padding:16px;display:none}
.status.show{display:block}
.spinner{display:inline-block;width:24px;height:24px;border:3px solid #ddd;border-top-color:#4a90d9;border-radius:50%;animation:spin 1s linear infinite;margin-right:8px;vertical-align:middle}
@keyframes spin{to{transform:rotate(360deg)}}
</style>
</head>
<body>
<div class="card">
<div class="icon">📶</div>
<h1>WiFi 配置</h1>
<p class="sub">AI 伴侣智能家居面板</p>
<div id="form">
<label for="ssid">WiFi 名称</label>
<input type="text" id="ssid" placeholder="输入 WiFi 名称" autocomplete="off">
<label for="pass">WiFi 密码</label>
<input type="password" id="pass" placeholder="输入 WiFi 密码">
<button class="btn" onclick="submit()">连 接</button>
</div>
<div id="status" class="status">
<div class="spinner"></div>
<span id="msg">正在保存并重启...</span>
</div>
</div>
<script>
function submit(){
var s=document.getElementById('ssid').value;
var p=document.getElementById('pass').value;
if(!s){alert('请输入 WiFi 名称');return;}
document.getElementById('form').style.display='none';
document.getElementById('status').classList.add('show');
var xhr=new XMLHttpRequest();
xhr.open('POST','/prov',true);
xhr.setRequestHeader('Content-Type','application/x-www-form-urlencoded');
xhr.onreadystatechange=function(){
if(xhr.readyState==4){
document.getElementById('msg').textContent='已保存！设备正在重启...';
}
};
xhr.send('ssid='+encodeURIComponent(s)+'&pass='+encodeURIComponent(p));
}
</script>
</body>
</html>
)rawliteral";

namespace esp_brookesia::home_panel {

WiFiProvision& WiFiProvision::get_instance()
{
    static WiFiProvision instance;
    return instance;
}

bool WiFiProvision::load_credentials(WiFiCredentials& out)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        ESP_LOGI(TAG, "No saved WiFi credentials in NVS");
        return false;
    }

    char ssid[33] = {0};
    char pass[65] = {0};
    size_t ssid_len = sizeof(ssid);
    size_t pass_len = sizeof(pass);

    err = nvs_get_str(handle, NVS_KEY_SSID, ssid, &ssid_len);
    if (err != ESP_OK || strlen(ssid) == 0) {
        nvs_close(handle);
        return false;
    }

    nvs_get_str(handle, NVS_KEY_PASS, pass, &pass_len);
    nvs_close(handle);

    out.ssid = ssid;
    out.password = pass;
    ESP_LOGI(TAG, "Loaded WiFi credentials: SSID=%s", ssid);
    return true;
}

bool WiFiProvision::save_credentials(const std::string& ssid, const std::string& password)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to open NVS: %s", esp_err_to_name(err));
        return false;
    }

    nvs_set_str(handle, NVS_KEY_SSID, ssid.c_str());
    nvs_set_str(handle, NVS_KEY_PASS, password.c_str());
    nvs_commit(handle);
    nvs_close(handle);

    ESP_LOGI(TAG, "Saved WiFi credentials to NVS: SSID=%s", ssid.c_str());
    return true;
}

bool WiFiProvision::clear_credentials()
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) return false;

    nvs_erase_all(handle);
    nvs_commit(handle);
    nvs_close(handle);
    ESP_LOGI(TAG, "Cleared WiFi credentials from NVS");
    return true;
}

// HTTP handler: serve the provisioning page
static esp_err_t page_handler(httpd_req_t* req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_send(req, PROV_PAGE_HTML, sizeof(PROV_PAGE_HTML) - 1);
}

// HTTP handler: receive WiFi credentials
static esp_err_t prov_handler(httpd_req_t* req)
{
    char buf[256];
    int len = httpd_req_recv(req, buf, sizeof(buf) - 1);
    if (len <= 0) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Empty body");
        return ESP_FAIL;
    }
    buf[len] = '\0';

    // Parse form data: ssid=xxx&pass=xxx
    char ssid[33] = {0};
    char pass[65] = {0};

    char* ssid_start = strstr(buf, "ssid=");
    char* pass_start = strstr(buf, "&pass=");

    if (ssid_start) {
        ssid_start += 5;
        char* ssid_end = pass_start ? pass_start : buf + len;
        size_t ssid_len = ssid_end - ssid_start;
        if (ssid_len > 32) ssid_len = 32;

        // URL decode (simple: just handle %XX and +)
        size_t j = 0;
        for (size_t i = 0; i < ssid_len && j < 32; i++) {
            if (ssid_start[i] == '+') {
                ssid[j++] = ' ';
            } else if (ssid_start[i] == '%' && i + 2 < ssid_len) {
                char hex[3] = {ssid_start[i+1], ssid_start[i+2], 0};
                ssid[j++] = (char)strtol(hex, nullptr, 16);
                i += 2;
            } else {
                ssid[j++] = ssid_start[i];
            }
        }
        ssid[j] = '\0';
    }

    if (pass_start) {
        pass_start += 6;
        size_t pass_len = buf + len - pass_start;
        if (pass_len > 64) pass_len = 64;

        size_t j = 0;
        for (size_t i = 0; i < pass_len && j < 64; i++) {
            if (pass_start[i] == '+') {
                pass[j++] = ' ';
            } else if (pass_start[i] == '%' && i + 2 < pass_len) {
                char hex[3] = {pass_start[i+1], pass_start[i+2], 0};
                pass[j++] = (char)strtol(hex, nullptr, 16);
                i += 2;
            } else {
                pass[j++] = pass_start[i];
            }
        }
        pass[j] = '\0';
    }

    if (strlen(ssid) == 0) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Missing SSID");
        return ESP_FAIL;
    }

    // Save to NVS
    auto& prov = WiFiProvision::get_instance();
    prov.save_credentials(ssid, pass);

    // Send success response
    const char* resp = "{\"status\":\"ok\",\"message\":\"Saved! Rebooting...\"}";
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, resp, strlen(resp));

    ESP_LOGI(TAG, "Provisioning complete! SSID=%s. Rebooting in 2 seconds...", ssid);

    // Reboot after a short delay
    vTaskDelay(pdMS_TO_TICKS(2000));
    esp_restart();

    return ESP_OK;
}

// Catch-all handler for captive portal redirect
static esp_err_t catch_all_handler(httpd_req_t* req)
{
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "http://192.168.4.1/");
    return httpd_resp_send(req, NULL, 0);
}

void WiFiProvision::start_softap()
{
    ESP_LOGI(TAG, "Starting SoftAP: ESP-AI-Companion");

    esp_netif_create_default_wifi_ap();

    wifi_config_t ap_config = {};
    strcpy((char*)ap_config.ap.ssid, "ESP-AI-Companion");
    ap_config.ap.ssid_len = strlen("ESP-AI-Companion");
    strcpy((char*)ap_config.ap.password, "12345678");
    ap_config.ap.max_connection = 4;
    ap_config.ap.authmode = WIFI_AUTH_WPA_WPA2_PSK;
    ap_config.ap.channel = 6;

    esp_wifi_set_mode(WIFI_MODE_AP);
    esp_wifi_set_config(WIFI_IF_AP, &ap_config);
    esp_wifi_start();

    ESP_LOGI(TAG, "SoftAP started. Connect to 'ESP-AI-Companion' (password: 12345678)");
    ESP_LOGI(TAG, "Then open http://192.168.4.1/ in your browser");
}

void WiFiProvision::stop_softap()
{
    esp_wifi_stop();
}

void WiFiProvision::start_http_server()
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.max_uri_handlers = 8;
    config.stack_size = 8192;

    if (httpd_start(&server_, &config) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start HTTP server");
        return;
    }

    // Main page
    httpd_uri_t page_uri = {
        .uri      = "/",
        .method   = HTTP_GET,
    };
    page_uri.handler = page_handler;
    page_uri.user_ctx = NULL;
    httpd_register_uri_handler(server_, &page_uri);

    // Provision endpoint
    httpd_uri_t prov_uri = {
        .uri      = "/prov",
        .method   = HTTP_POST,
    };
    prov_uri.handler = prov_handler;
    prov_uri.user_ctx = NULL;
    httpd_register_uri_handler(server_, &prov_uri);

    // Catch-all for captive portal
    httpd_uri_t catch_uri = {
        .uri      = "/*",
        .method   = HTTP_GET,
    };
    catch_uri.handler = catch_all_handler;
    catch_uri.user_ctx = NULL;
    httpd_register_uri_handler(server_, &catch_uri);

    ESP_LOGI(TAG, "HTTP server started on port 80");
}

void WiFiProvision::stop_http_server()
{
    if (server_) {
        httpd_stop(server_);
        server_ = nullptr;
    }
}

bool WiFiProvision::start_provisioning(WiFiCredentials& out)
{
    ESP_LOGI(TAG, "=== WiFi Provisioning Mode ===");
    ESP_LOGI(TAG, "Starting SoftAP + HTTP server...");

    s_prov_event_group = xEventGroupCreate();

    // Initialize WiFi if not already done
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_err_t err = esp_wifi_init(&cfg);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "WiFi init failed: %s", esp_err_to_name(err));
        return false;
    }

    start_softap();
    start_http_server();

    running_ = true;
    ESP_LOGI(TAG, "Waiting for user to configure WiFi via web page...");
    ESP_LOGI(TAG, "SSID: ESP-AI-Companion  Password: 12345678");
    ESP_LOGI(TAG, "URL: http://192.168.4.1/");

    // Block until credentials are saved and device reboots
    // (the HTTP handler will save to NVS and call esp_restart)
    while (running_) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }

    // Should not reach here (device reboots after provisioning)
    return load_credentials(out);
}

void WiFiProvision::stop_provisioning()
{
    running_ = false;
    stop_http_server();
    stop_softap();
}

} // namespace esp_brookesia::home_panel
