/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "esp_log.h"
#include "esp_err.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "brookesia/lib_utils.hpp"
#include "brookesia/service_manager.hpp"
#include "brookesia/hal_interface.hpp"
#include "brookesia/hal_adaptor.hpp"

#include "config.hpp"
#include "modules/sensor_manager.hpp"
#include "modules/home_control.hpp"
#include "modules/ai_interaction.hpp"
#include "modules/ui_manager.hpp"
#include "modules/wifi_manager.hpp"
#include "modules/wifi_prov.hpp"
#include "modules/music_player.hpp"
#include "modules/tts_manager.hpp"
#include "modules/button_manager.hpp"

using namespace esp_brookesia;
using namespace esp_brookesia::home_panel;

static const char* TAG = "Main";

// Forward declarations
static void on_sensor_data_updated(const SensorData& data);
static void on_step_detected();
static void on_wrist_raised();
static void on_low_battery();
static void on_alarm_triggered();
static void on_device_changed(const SmartDevice& device);
static void on_scene_activated(const std::string& name);
static void on_notification(const std::string& text);
static void on_ai_response(const std::string& response);
static void on_emotion_changed(Emotion emotion);
static void on_action(const std::string& action);
static void on_listening_changed(bool listening);
static void on_page_changed(UIPage page);
static void on_wifi_state_changed(WiFiState state);
static void on_wifi_ip_obtained(const std::string& ip);

static void main_task(void* arg)
{
    ESP_LOGI(TAG, "=== AI Companion + Home Panel ===");
    ESP_LOGI(TAG, "Version: 1.0.0");

    // Pre-assert touch RST (GPIO1) HIGH before display init
    // DisplayDevice::on_init() also initializes touch, so RST must be released early
    {
        gpio_config_t io_conf = {
            .pin_bit_mask = (1ULL << 1),
            .mode = GPIO_MODE_OUTPUT,
            .pull_up_en = GPIO_PULLUP_DISABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type = GPIO_INTR_DISABLE,
        };
        gpio_config(&io_conf);
        gpio_set_level(static_cast<gpio_num_t>(1), 0);
        vTaskDelay(pdMS_TO_TICKS(20));
        gpio_set_level(static_cast<gpio_num_t>(1), 1);
        ESP_LOGI(TAG, "Touch RST (GPIO1) released HIGH");
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    // Initialize HAL devices
    ESP_LOGI(TAG, "Initializing HAL devices...");
#if CONFIG_SOC_CPU_CORES_NUM > 1
    {
        // For SPI LCDs, bus initialization must be on the same core
        BROOKESIA_THREAD_CONFIG_GUARD({
            .core_id = 1,
        });
        std::thread([&]() {
            hal::init_device(hal::DisplayDevice::DEVICE_NAME);
        }).join();
    }
#endif

    hal::init_all_devices();

    // Start Service Manager
    ESP_LOGI(TAG, "Starting Service Manager...");
    auto& service_manager = service::ServiceManager::get_instance();
    if (!service_manager.start()) {
        ESP_LOGE(TAG, "Failed to start Service Manager");
        return;
    }

    // Check WiFi credentials BEFORE WiFi Manager init
    // If no credentials, enter provisioning mode (SoftAP + HTTP) and reboot
    auto& prov = WiFiProvision::get_instance();
    WiFiCredentials cred;
    std::string wifi_ssid;
    std::string wifi_pass;

    if (prov.load_credentials(cred)) {
        ESP_LOGI(TAG, "Using saved WiFi credentials from NVS");
        wifi_ssid = cred.ssid;
        wifi_pass = cred.password;
    } else {
        // Fallback to Kconfig values
        wifi_ssid = WIFI_SSID;
        wifi_pass = WIFI_PASSWORD;

        // If Kconfig values are still defaults, enter provisioning mode
        if (wifi_ssid == "your_wifi_ssid" || wifi_ssid.empty()) {
            ESP_LOGW(TAG, "No WiFi configured! Entering provisioning mode...");
            ESP_LOGI(TAG, "Connect to WiFi 'ESP-AI-Companion' (password: 12345678)");
            ESP_LOGI(TAG, "Then open http://192.168.4.1/ in your browser");

            // Start provisioning directly (no WiFi Manager interference)
            // This blocks until user submits credentials, then reboots
            prov.start_provisioning(cred);
            // Should not reach here (device reboots after provisioning)
            return;
        }
    }

    // Initialize WiFi Manager (only when we have credentials)
    ESP_LOGI(TAG, "Initializing WiFi Manager...");
    auto& wifi = WiFiManager::get_instance();
    wifi.set_callbacks({
        .on_state_changed = on_wifi_state_changed,
        .on_ip_obtained = on_wifi_ip_obtained
    });

    if (!wifi.init()) {
        ESP_LOGE(TAG, "Failed to init WiFi Manager");
        return;
    }

    // Connect to WiFi
    ESP_LOGI(TAG, "Connecting to WiFi: %s", wifi_ssid.c_str());
    if (!wifi.connect(wifi_ssid, wifi_pass)) {
        ESP_LOGE(TAG, "Failed to connect to WiFi");
        // Credentials might be wrong, clear them and reboot into provisioning
        ESP_LOGW(TAG, "Clearing saved credentials and rebooting into provisioning...");
        prov.clear_credentials();
        vTaskDelay(pdMS_TO_TICKS(1000));
        esp_restart();
    }

    // Wait for WiFi connection (timeout 15 seconds)
    ESP_LOGI(TAG, "Waiting for WiFi connection...");
    int wifi_retry = 0;
    while (!wifi.is_connected() && wifi_retry < 30) {
        vTaskDelay(pdMS_TO_TICKS(500));
        wifi_retry++;
    }

    if (wifi.is_connected()) {
        ESP_LOGI(TAG, "WiFi connected! IP: %s", wifi.get_ip().c_str());
    } else {
        ESP_LOGW(TAG, "WiFi connection timeout, continuing without network...");
    }

    // Initialize Sensor Manager
    ESP_LOGI(TAG, "Initializing Sensor Manager...");
    auto& sensor_mgr = SensorManager::get_instance();
    sensor_mgr.set_callbacks({
        .on_data_updated = on_sensor_data_updated,
        .on_step_detected = on_step_detected,
        .on_wrist_raised = on_wrist_raised,
        .on_low_battery = on_low_battery,
        .on_alarm_triggered = on_alarm_triggered
    });

    if (!sensor_mgr.init()) {
        ESP_LOGE(TAG, "Failed to init Sensor Manager");
        return;
    }

    // Initialize Home Control
    ESP_LOGI(TAG, "Initializing Home Control...");
    auto& home_ctrl = HomeControl::get_instance();
    home_ctrl.set_callbacks({
        .on_device_changed = on_device_changed,
        .on_scene_activated = on_scene_activated,
        .on_notification = on_notification
    });

    if (!home_ctrl.init()) {
        ESP_LOGE(TAG, "Failed to init Home Control");
        return;
    }

    // Initialize AI Interaction
    ESP_LOGI(TAG, "Initializing AI Interaction...");
    auto& ai = AIInteraction::get_instance();
    ai.set_callbacks({
        .on_response = on_ai_response,
        .on_emotion_changed = on_emotion_changed,
        .on_action = on_action,
        .on_listening_changed = on_listening_changed
    });

    // Configure AI personality
    AIPersonality personality;
    personality.name = AI_NAME;
    personality.greeting = AI_GREETING;
    personality.proactive = true;

    if (!ai.init(personality)) {
        ESP_LOGE(TAG, "Failed to init AI Interaction");
        return;
    }

    // Configure AI provider
    AIConfig ai_config;
    ai_config.max_tokens = AI_MAX_TOKENS;
    ai_config.temperature = AI_TEMPERATURE;
#if EXAMPLE_AI_PROVIDER == 1  // OPENAI
    ai_config.provider = AIProvider::OPENAI;
    ai_config.api_key = OPENAI_API_KEY;
    ai_config.model = OPENAI_MODEL;
    ai_config.api_url = OPENAI_API_URL;
    ESP_LOGI(TAG, "AI Provider: OpenAI");
    ESP_LOGI(TAG, "Model: %s", ai_config.model.c_str());
    ESP_LOGI(TAG, "API URL: %s", ai_config.api_url.c_str());
#elif EXAMPLE_AI_PROVIDER == 2  // ANTHROPIC
    ai_config.provider = AIProvider::ANTHROPIC;
    ai_config.api_key = ANTHROPIC_API_KEY;
    ai_config.model = ANTHROPIC_MODEL;
    ai_config.api_url = ANTHROPIC_API_URL;
    ESP_LOGI(TAG, "AI Provider: Anthropic (Claude)");
    ESP_LOGI(TAG, "Model: %s", ai_config.model.c_str());
    ESP_LOGI(TAG, "API URL: %s", ai_config.api_url.c_str());
#elif EXAMPLE_AI_PROVIDER == 3  // COZE
    ai_config.provider = AIProvider::COZE;
    ai_config.api_key = COZE_API_KEY;
    ai_config.api_url = COZE_API_URL;
    ESP_LOGI(TAG, "AI Provider: Coze");
#elif EXAMPLE_AI_PROVIDER == 4  // XIAOZHI
    ai_config.provider = AIProvider::XIAOZHI;
    ai_config.api_key = XIAOZHI_API_KEY;
    ai_config.api_url = XIAOZHI_API_URL;
    ESP_LOGI(TAG, "AI Provider: XiaoZhi");
#else  // LOCAL
    ai_config.provider = AIProvider::LOCAL;
    ESP_LOGI(TAG, "AI Provider: Local (simple responses)");
#endif
    ESP_LOGI(TAG, "Max tokens: %d, Temperature: %.1f", ai_config.max_tokens, ai_config.temperature);

    if (!ai.configure(ai_config)) {
        ESP_LOGW(TAG, "Failed to configure AI, using local mode");
    }

    // Initialize UI Manager
    ESP_LOGI(TAG, "Initializing UI Manager...");
    auto& ui = UIManager::get_instance();
    ui.set_callbacks({
        .on_page_changed = on_page_changed,
        .on_device_selected = [](const std::string& id) {
            HomeControl::get_instance().toggle_device(id);
        },
        .on_scene_selected = [](const std::string& id) {
            HomeControl::get_instance().activate_scene(id);
        },
        .on_voice_button_pressed = []() {
            ESP_LOGI(TAG, "Voice button pressed");
        }
    });

    if (!ui.init()) {
        ESP_LOGE(TAG, "Failed to init UI Manager");
        return;
    }

    // Initialize Music Player
    ESP_LOGI(TAG, "Initializing Music Player...");
    auto& music = MusicPlayer::get_instance();
    music.set_callbacks({
        .on_state_changed = [](MusicState state) {
            const char* names[] = {"IDLE", "PLAYING", "PAUSED"};
            ESP_LOGI(TAG, "Music state: %s", names[static_cast<int>(state)]);
        },
        .on_song_changed = [](const std::string& song) {
            ESP_LOGI(TAG, "Now playing: %s", song.c_str());
            UIManager::get_instance().show_notification("♪ " + song, 3000);
        },
    });
    if (!music.init()) {
        ESP_LOGW(TAG, "Music player init failed (audio service may not be available)");
    } else {
        music.set_volume(0.7f);
    }

    // Initialize TTS Manager (offline TTS with pre-recorded WAV clips)
    ESP_LOGI(TAG, "Initializing TTS Manager...");
    auto& tts = TTSManager::get_instance();
    tts.set_callbacks({
        .on_state_changed = [](TTSState state) {
            const char* names[] = {"IDLE", "PLAYING"};
            ESP_LOGI(TAG, "TTS state: %s", names[static_cast<int>(state)]);
        },
        .on_play_complete = []() {
            ESP_LOGI(TAG, "TTS playback complete");
        },
    });
    if (!tts.init("/sdcard/tts")) {
        ESP_LOGW(TAG, "TTS Manager init failed (audio hardware may not be available)");
    } else {
        tts.set_volume(70);
        ESP_LOGI(TAG, "TTS Manager ready");
    }

    // Initialize Button Manager
    ESP_LOGI(TAG, "Initializing Button Manager...");
    auto& btn_mgr = ButtonManager::get_instance();
    btn_mgr.set_callbacks({
        .on_boot_button_event = [](ButtonEvent event) {
            auto& ui = UIManager::get_instance();
            auto& btn = ButtonManager::get_instance();
            auto& music = MusicPlayer::get_instance();

            switch (btn.get_mode()) {
            case ButtonMode::AI_CHAT:
                switch (event) {
                case ButtonEvent::SINGLE_CLICK:
                    ESP_LOGI(TAG, "[AI_CHAT] Toggle voice conversation");
                    AIInteraction::get_instance().toggle_listening();
                    break;
                case ButtonEvent::DOUBLE_CLICK:
                    ESP_LOGI(TAG, "[AI_CHAT] Stop current playback");
                    music.stop();
                    break;
                case ButtonEvent::MEDIUM_PRESS:
                    ui.switch_page(UIPage::WATCH_FACE);
                    break;
                case ButtonEvent::LONG_PRESS:
                    ui.show_notification("快捷菜单", 3000);
                    break;
                default: break;
                }
                break;

            case ButtonMode::MUSIC_PLAYER:
                switch (event) {
                case ButtonEvent::SINGLE_CLICK:
                    ESP_LOGI(TAG, "[MUSIC] Toggle pause/resume");
                    music.toggle_pause();
                    break;
                case ButtonEvent::DOUBLE_CLICK:
                    ESP_LOGI(TAG, "[MUSIC] Next track");
                    // TODO: music.next()
                    ui.show_notification("下一曲", 2000);
                    break;
                case ButtonEvent::TRIPLE_CLICK:
                    ESP_LOGI(TAG, "[MUSIC] Previous track");
                    // TODO: music.prev()
                    ui.show_notification("上一曲", 2000);
                    break;
                case ButtonEvent::MEDIUM_PRESS:
                    ui.switch_page(UIPage::WATCH_FACE);
                    break;
                default: break;
                }
                break;

            case ButtonMode::NAVIGATION:
                switch (event) {
                case ButtonEvent::SINGLE_CLICK:
                    ESP_LOGI(TAG, "[NAV] Repeat navigation announcement");
                    ui.show_notification("重复导航提示", 2000);
                    break;
                case ButtonEvent::DOUBLE_CLICK:
                    ESP_LOGI(TAG, "[NAV] End navigation");
                    ui.switch_page(UIPage::WATCH_FACE);
                    break;
                case ButtonEvent::MEDIUM_PRESS:
                    ui.switch_page(UIPage::WATCH_FACE);
                    break;
                case ButtonEvent::LONG_PRESS:
                    ui.show_notification("快捷菜单", 3000);
                    break;
                default: break;
                }
                break;

            case ButtonMode::DEFAULT:
            default:
                switch (event) {
                case ButtonEvent::SINGLE_CLICK:
                    ESP_LOGI(TAG, "[DEFAULT] Confirm/Enter");
                    break;
                case ButtonEvent::MEDIUM_PRESS:
                    ui.switch_page(UIPage::WATCH_FACE);
                    break;
                case ButtonEvent::LONG_PRESS:
                    ui.show_notification("快捷菜单", 3000);
                    break;
                case ButtonEvent::EXTRA_LONG_PRESS:
                    ESP_LOGW(TAG, "[DEFAULT] Extra long press - power menu");
                    ui.show_notification("长按关机/重启", 3000);
                    break;
                default: break;
                }
                break;
            }
        },
        .on_pwr_button_event = [](PWRButtonEvent event) {
            ESP_LOGI(TAG, "PWR button event: %d", static_cast<int>(event));
            // PWR button is hardware-controlled, events dispatched here for future use
        },
        .on_mode_changed = [](ButtonMode mode) {
            const char* names[] = {"DEFAULT", "AI_CHAT", "NAVIGATION", "MUSIC_PLAYER"};
            ESP_LOGI(TAG, "Button mode changed: %s", names[static_cast<int>(mode)]);
        },
    });

    if (!btn_mgr.init()) {
        ESP_LOGE(TAG, "Failed to init Button Manager");
        return;
    }
    btn_mgr.start();

    // Start all managers
    ESP_LOGI(TAG, "Starting all managers...");
    sensor_mgr.start();
    ai.start();
    ui.start();

    // Show welcome message
    ui.show_notification("欢迎使用 AI 伴侣智能家居面板！", 5000);

    // Speak welcome message via TTS
    auto& tts_ref = TTSManager::get_instance();
    if (tts_ref.is_initialized()) {
        tts_ref.speak_notification(NotifyAudioClip::HELLO);
    }

    // Log system info
    ESP_LOGI(TAG, "=========================================");
    ESP_LOGI(TAG, "System initialized successfully!");
    ESP_LOGI(TAG, "=========================================");
    ESP_LOGI(TAG, "AI Name: %s", AI_NAME);
    ESP_LOGI(TAG, "WiFi SSID: %s", WIFI_SSID);
    ESP_LOGI(TAG, "WiFi Status: %s", wifi.is_connected() ? "Connected" : "Disconnected");
    if (wifi.is_connected()) {
        ESP_LOGI(TAG, "IP Address: %s", wifi.get_ip().c_str());
    }
    ESP_LOGI(TAG, "=========================================");
    ESP_LOGI(TAG, "Features:");
    ESP_LOGI(TAG, "  - Time display with RTC");
    ESP_LOGI(TAG, "  - IMU 6-axis sensor");
    ESP_LOGI(TAG, "  - Battery monitoring (BQ27220)");
    ESP_LOGI(TAG, "  - Smart home control");
    ESP_LOGI(TAG, "  - AI companion chat");
    ESP_LOGI(TAG, "  - Emotion expressions");
    ESP_LOGI(TAG, "=========================================");

    // Main loop - handle proactive AI interactions
    while (true) {
        const auto& sensor_data = sensor_mgr.get_data();

        // Update AI context
        ai.update_context(
            sensor_data.battery_percentage,
            sensor_data.is_moving,
            sensor_data.hours
        );

        // Check for proactive messages
        if (ai.should_initiate()) {
            std::string message = ai.generate_contextual_message();
            if (!message.empty()) {
                ai.process_input(message);
            }
        }

        // Update UI based on sensor data
        if (ui.get_current_page() == UIPage::WATCH_FACE) {
            ui.update_watch_face(sensor_data);
        }

        // Check notification timeout
        uint32_t now = xTaskGetTickCount() * portTICK_PERIOD_MS;
        static uint32_t last_notification_check = 0;
        if (now - last_notification_check > 1000) {
            // Update UI periodically
            if (ui.get_current_page() == UIPage::HOME_CONTROL) {
                ui.update_home_control(home_ctrl.get_devices());
            }
            last_notification_check = now;
        }

        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

extern "C" void app_main(void)
{
    // Set log levels
    esp_log_level_set("ESP_GMF_TASK", ESP_LOG_WARN);
    esp_log_level_set("ESP_GMF_FILE", ESP_LOG_WARN);
    esp_log_level_set("ESP_GMF_PORT", ESP_LOG_WARN);
    esp_log_level_set("ESP_GMF_POOL", ESP_LOG_WARN);
    esp_log_level_set("GMF_AFE", ESP_LOG_WARN);
    esp_log_level_set("AFE_MANAGER", ESP_LOG_WARN);
    esp_log_level_set("AUD_RENDER", ESP_LOG_WARN);
    esp_log_level_set("AUDIO_PROCESSOR", ESP_LOG_WARN);

    // Create main task on core 1
    xTaskCreatePinnedToCore(
        main_task,
        "main_task",
        8192,
        nullptr,
        5,
        nullptr,
        1
    );
}

// ===== Callback Implementations =====

static void on_sensor_data_updated(const SensorData& data)
{
    auto& ui = UIManager::get_instance();
    if (ui.get_current_page() == UIPage::WATCH_FACE) {
        ui.update_watch_face(data);
    }

    // Log periodically
    static uint32_t last_log = 0;
    uint32_t now = xTaskGetTickCount() * portTICK_PERIOD_MS;
    if (now - last_log > 10000) {
        ESP_LOGI(TAG, "Sensor: Battery=%d%%, Steps=%lu, Moving=%d",
                 data.battery_percentage, data.step_count, data.is_moving);
        last_log = now;
    }
}

static void on_step_detected()
{
    static uint32_t steps = 0;
    steps++;
    ESP_LOGD(TAG, "Step detected! Total: %lu", steps);
}

static void on_wrist_raised()
{
    ESP_LOGI(TAG, "Wrist raised - waking screen");
    auto& ui = UIManager::get_instance();
    if (ui.get_current_page() != UIPage::WATCH_FACE) {
        ui.switch_page(UIPage::WATCH_FACE);
    }
}

static void on_low_battery()
{
    ESP_LOGW(TAG, "Low battery warning!");
    auto& ui = UIManager::get_instance();
    ui.show_notification("⚠️ 电量低，请及时充电！", 5000);

    // Speak battery low warning via TTS
    auto& tts = TTSManager::get_instance();
    if (tts.is_initialized()) {
        tts.speak_notification(NotifyAudioClip::BATTERY_LOW);
    }

    auto& ai = AIInteraction::get_instance();
    ai.set_emotion(Emotion::WORRIED);
}

static void on_alarm_triggered()
{
    ESP_LOGI(TAG, "Alarm triggered!");
    auto& ui = UIManager::get_instance();
    ui.show_notification("⏰ 闹钟响了！", 10000);

    // Speak alarm notification via TTS
    auto& tts = TTSManager::get_instance();
    if (tts.is_initialized()) {
        tts.speak_notification(NotifyAudioClip::ALARM);
    }

    auto& ai = AIInteraction::get_instance();
    ai.set_emotion(Emotion::EXCITED);
}

static void on_device_changed(const SmartDevice& device)
{
    ESP_LOGI(TAG, "Device changed: %s -> %s",
             device.name.c_str(),
             device.state.power ? "ON" : "OFF");

    auto& ui = UIManager::get_instance();
    ui.update_home_control(HomeControl::get_instance().get_devices());
}

static void on_scene_activated(const std::string& name)
{
    ESP_LOGI(TAG, "Scene activated: %s", name.c_str());
    auto& ui = UIManager::get_instance();
    ui.show_notification("已启动: " + name, 3000);

    // Speak scene activation via TTS
    auto& tts = TTSManager::get_instance();
    if (tts.is_initialized()) {
        tts.speak_notification(NotifyAudioClip::OK);
    }
}

static void on_notification(const std::string& text)
{
    auto& ui = UIManager::get_instance();
    ui.show_notification(text);
}

static void on_ai_response(const std::string& response)
{
    ESP_LOGI(TAG, "AI Response: %s", response.c_str());

    auto& ui = UIManager::get_instance();
    ui.update_ai_chat(response, false);

    // Speak AI reply via TTS
    auto& tts = TTSManager::get_instance();
    if (tts.is_initialized()) {
        tts.speak_ai_reply(response);
    }

    if (ui.get_current_page() == UIPage::WATCH_FACE) {
        size_t newline = response.find('\n');
        std::string brief = (newline != std::string::npos) ?
                           response.substr(0, newline) : response;
        if (brief.length() > 20) {
            brief = brief.substr(0, 20) + "...";
        }
        ui.show_notification(brief, 3000);
    }
}

static void on_emotion_changed(Emotion emotion)
{
    auto& ui = UIManager::get_instance();
    ui.show_emotion(emotion);
}

static void on_action(const std::string& action)
{
    ESP_LOGI(TAG, "Action: %s", action.c_str());
    auto& ui = UIManager::get_instance();
    ui.show_notification(action, 3000);
}

static void on_listening_changed(bool listening)
{
    ESP_LOGD(TAG, "Listening: %s", listening ? "YES" : "NO");
}

static void on_page_changed(UIPage page)
{
    ESP_LOGI(TAG, "Page changed to: %d", static_cast<int>(page));

    auto& ui = UIManager::get_instance();
    auto& sensor_mgr = SensorManager::get_instance();
    auto& home_ctrl = HomeControl::get_instance();
    auto& btn_mgr = ButtonManager::get_instance();

    // Update button mode based on page
    switch (page) {
    case UIPage::AI_CHAT:
        btn_mgr.set_mode(ButtonMode::AI_CHAT);
        break;
    case UIPage::HOME_CONTROL:
    case UIPage::DEVICE_LIST:
    case UIPage::SCENE_LIST:
        btn_mgr.set_mode(ButtonMode::NAVIGATION);
        break;
    default:
        btn_mgr.set_mode(ButtonMode::DEFAULT);
        break;
    }

    switch (page) {
    case UIPage::WATCH_FACE:
        ui.update_watch_face(sensor_mgr.get_data());
        break;
    case UIPage::HOME_CONTROL:
        ui.update_home_control(home_ctrl.get_devices());
        break;
    default:
        break;
    }
}

static void on_wifi_state_changed(WiFiState state)
{
    switch (state) {
    case WiFiState::CONNECTING:
        ESP_LOGI(TAG, "WiFi: Connecting...");
        break;
    case WiFiState::CONNECTED:
        ESP_LOGI(TAG, "WiFi: Connected");
        break;
    case WiFiState::DISCONNECTED:
        ESP_LOGW(TAG, "WiFi: Disconnected");
        break;
    case WiFiState::FAILED:
        ESP_LOGE(TAG, "WiFi: Failed");
        break;
    }
}

static void on_wifi_ip_obtained(const std::string& ip)
{
    ESP_LOGI(TAG, "WiFi IP: %s", ip.c_str());
    auto& ui = UIManager::get_instance();
    ui.show_notification("WiFi已连接: " + ip, 3000);

    // Speak WiFi connected notification via TTS
    auto& tts = TTSManager::get_instance();
    if (tts.is_initialized()) {
        tts.speak_notification(NotifyAudioClip::WIFI_CONNECTED);
    }
}
