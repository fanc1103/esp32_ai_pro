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

#include "private/utils.hpp"
#include "brookesia/lib_utils.hpp"
#include "brookesia/service_manager.hpp"
#include "brookesia/hal_interface.hpp"
#include "brookesia/hal_adaptor.hpp"

#include "modules/wifi_provisioning.hpp"
#include "modules/ai_agents.hpp"
#include "modules/general_services.hpp"
#include "modules/profiler.hpp"
#include "modules/display/display.hpp"

// Board-specific modules
#include "modules/sensor_manager.hpp"
#include "modules/button_manager.hpp"
#include "modules/tts_manager.hpp"
#include "modules/home_control.hpp"

using namespace esp_brookesia;
using namespace esp_brookesia::home_panel;

static const char *TAG = "Main";

// Forward declarations for board-specific callbacks
static void on_sensor_data_updated(const SensorData &data);
static void on_step_detected();
static void on_wrist_raised();
static void on_low_battery();
static void on_alarm_triggered();
static void on_device_changed(const SmartDevice &device);
static void on_scene_activated(const std::string &name);
static void on_notification(const std::string &text);

extern "C" void app_main(void)
{
    ESP_LOGI(TAG, "\n\n=== AI Companion Home Panel (Chatbot Architecture) ===\n");

    // Set log level to warning for some components to reduce log output
    esp_log_level_set("ESP_GMF_TASK", ESP_LOG_WARN);
    esp_log_level_set("ESP_GMF_FILE", ESP_LOG_WARN);
    esp_log_level_set("ESP_GMF_PORT", ESP_LOG_WARN);
    esp_log_level_set("ESP_GMF_POOL", ESP_LOG_WARN);
    esp_log_level_set("ESP_ES_PARSER", ESP_LOG_WARN);
    esp_log_level_set("GMF_AFE", ESP_LOG_WARN);
    esp_log_level_set("ESP_GMF_AENC", ESP_LOG_WARN);
    esp_log_level_set("AFE_MANAGER", ESP_LOG_WARN);
    esp_log_level_set("AUD_RENDER", ESP_LOG_WARN);
    esp_log_level_set("AUDIO_PROCESSOR", ESP_LOG_WARN);
    esp_log_level_set("AUD_SIMP_PLAYER", ESP_LOG_WARN);
    esp_log_level_set("AUD_SDEC", ESP_LOG_WARN);
    esp_log_level_set("AFE_CONFIG", ESP_LOG_WARN);
    esp_log_level_set("NEW_DATA_BUS", ESP_LOG_WARN);
    esp_log_level_set("ESP_XIAOZHI_MQTT", ESP_LOG_WARN);
    esp_log_level_set("ESP_XIAOZHI_CHAT", ESP_LOG_WARN);
    esp_log_level_set("AFE", ESP_LOG_ERROR);

    // Pre-assert touch RST (GPIO1) HIGH before display init
    // DisplayDevice::on_init() also initializes touch, so RST must be released early
    // This is specific to Waveshare ESP32-S3-Touch-LCD-1.85B board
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

    /* Initialize all devices from HAL adaptor */
#if CONFIG_SOC_CPU_CORES_NUM > 1
    {
        // For SPI LCDs, bus initialization and data transmission operations must be performed on the same core;
        // otherwise, a crash may occur.
        BROOKESIA_THREAD_CONFIG_GUARD({
            .core_id = 1,
        });
        std::thread([&]() {
            hal::init_device(hal::DisplayDevice::DEVICE_NAME);
        }).join();
    }
#endif
    hal::init_all_devices();

    /* Start ServiceManager */
    auto &service_manager = service::ServiceManager::get_instance();
    BROOKESIA_CHECK_FALSE_EXIT(service_manager.start(), "Failed to start ServiceManager");

    /* Create a task scheduler for backend usage */
    std::shared_ptr<lib_utils::TaskScheduler> backend_scheduler;
    BROOKESIA_CHECK_EXCEPTION_EXIT(
        backend_scheduler = std::make_shared<lib_utils::TaskScheduler>(), "Failed to create task scheduler"
    );
    auto start_result = backend_scheduler->start({
        .worker_configs = {
            {
                .name = "BackendWorker1",
                .core_id = 0,
                .priority = 1,
                .stack_size = 10 * 1024,
            },
            {
                .name = "BackendWorker2",
                .core_id = 1,
                .priority = 1,
                .stack_size = 10 * 1024,
            },
        }
    });
    BROOKESIA_CHECK_FALSE_EXIT(start_result, "Failed to start task scheduler");

    auto setup_task = [backend_scheduler]() {
        /* Initialize general services (NVS/SNTP/Audio/Device) */
        ESP_LOGI(TAG, "Initializing General Services...");
        GeneralServices::get_instance().init(backend_scheduler);
        GeneralServices::get_instance().start_nvs();
        GeneralServices::get_instance().start_sntp();
        GeneralServices::get_instance().start_device();
        GeneralServices::get_instance().init_audio();

        /* Initialize board-specific modules */
        ESP_LOGI(TAG, "Initializing Board-Specific Modules...");

        // Sensor Manager (RTC/IMU/Battery)
        auto &sensor_mgr = SensorManager::get_instance();
        sensor_mgr.set_callbacks({
            .on_data_updated = on_sensor_data_updated,
            .on_step_detected = on_step_detected,
            .on_wrist_raised = on_wrist_raised,
            .on_low_battery = on_low_battery,
            .on_alarm_triggered = on_alarm_triggered
        });
        if (!sensor_mgr.init()) {
            ESP_LOGE(TAG, "Failed to init Sensor Manager");
        } else {
            sensor_mgr.start();
        }

        // Home Control (Smart Home)
        auto &home_ctrl = HomeControl::get_instance();
        home_ctrl.set_callbacks({
            .on_device_changed = on_device_changed,
            .on_scene_activated = on_scene_activated,
            .on_notification = on_notification
        });
        if (!home_ctrl.init()) {
            ESP_LOGE(TAG, "Failed to init Home Control");
        }

        // TTS Manager (Offline TTS with pre-recorded WAV clips)
        ESP_LOGI(TAG, "Initializing TTS Manager...");
        auto &tts = TTSManager::get_instance();
        if (!tts.init("/sdcard/tts")) {
            ESP_LOGW(TAG, "TTS Manager init failed (audio hardware may not be available)");
        } else {
            tts.set_volume(70);
            ESP_LOGI(TAG, "TTS Manager ready");
        }

        // Button Manager (BOOT button + PWR button)
        ESP_LOGI(TAG, "Initializing Button Manager...");
        auto &btn_mgr = ButtonManager::get_instance();
        if (!btn_mgr.init()) {
            ESP_LOGE(TAG, "Failed to init Button Manager");
        } else {
            btn_mgr.start();
        }

        /* Initialize AI agents */
        ESP_LOGI(TAG, "Initializing AI Agents...");
        AI_Agents::get_instance().init({
            .task_scheduler = backend_scheduler,
        });
        AI_Agents::get_instance().init_coze();
        AI_Agents::get_instance().init_openai();
        AI_Agents::get_instance().init_xiaozhi();

        /* Start display UI */
        ESP_LOGI(TAG, "Starting Display...");
        Display::get_instance().start({
            .task_scheduler = backend_scheduler,
#if CONFIG_SOC_CPU_CORES_NUM > 1
            .lvgl_task_core = 1,
            .emote_task_core = 1,
#endif
        });

        /* Start WiFi provisioning module */
        ESP_LOGI(TAG, "Starting WiFi Provisioning...");
        WifiProvisioning::get_instance().init({
            .task_scheduler = backend_scheduler,
        });
        WifiProvisioning::get_instance().start();

        /* Start profiler */
        ESP_LOGI(TAG, "Starting Profiler...");
        Profiler::get_instance().init({
            .task_scheduler = backend_scheduler,
            .thread_idle_cpu_usage_threshold = 1,
            .thread_stack_usage_threshold = 128,
            .mem_internal_largest_free_threshold = 10 * 1024,
            .mem_internal_free_percent_threshold = 10,
            .mem_external_largest_free_threshold = 500 * 1024,
            .mem_external_free_percent_threshold = 20,
        });
        Profiler::get_instance().start_thread_profiler(false);
        Profiler::get_instance().start_memory_profiler(false);

        // Speak welcome message via TTS
        auto &tts_ref = TTSManager::get_instance();
        if (tts_ref.is_initialized()) {
            tts_ref.speak_notification(NotifyAudioClip::HELLO);
        }

        ESP_LOGI(TAG, "=========================================");
        ESP_LOGI(TAG, "System initialized successfully!");
        ESP_LOGI(TAG, "=========================================");
        ESP_LOGI(TAG, "Architecture: Chatbot (ServiceManager + TaskScheduler)");
        ESP_LOGI(TAG, "Board: Waveshare ESP32-S3-Touch-LCD-1.85B");
        ESP_LOGI(TAG, "Features:");
        ESP_LOGI(TAG, "  - NVS/SNTP/Audio unified management");
        ESP_LOGI(TAG, "  - Async task scheduling (2 workers)");
        ESP_LOGI(TAG, "  - WiFi auto-provisioning (SoftAP)");
        ESP_LOGI(TAG, "  - AI Agents (Coze/OpenAI/XiaoZhi)");
        ESP_LOGI(TAG, "  - LVGL + Emote display");
        ESP_LOGI(TAG, "  - Gesture detection");
        ESP_LOGI(TAG, "  - Performance profiling");
        ESP_LOGI(TAG, "  - Board-specific: SensorManager, ButtonManager, TTSManager");
        ESP_LOGI(TAG, "=========================================");
    };
    auto post_result = backend_scheduler->post(std::move(setup_task));
    BROOKESIA_CHECK_FALSE_EXIT(post_result, "Failed to post setup task");
}

// Board-specific callback implementations
static void on_sensor_data_updated(const SensorData &data)
{
    // Update watch face display with sensor data
    Display::update_watch_face(
        data.hours, data.minutes, data.seconds,
        data.days, data.months, data.years, data.weekdays,
        data.battery_percentage, data.step_count
    );
}

static void on_step_detected()
{
    ESP_LOGI(TAG, "Step detected");
}

static void on_wrist_raised()
{
    ESP_LOGI(TAG, "Wrist raised - wake up display");
}

static void on_low_battery()
{
    ESP_LOGW(TAG, "Low battery warning!");
    // Play TTS notification
    auto &tts = TTSManager::get_instance();
    if (tts.is_initialized()) {
        tts.speak_notification(NotifyAudioClip::BATTERY_LOW);
    }
}

static void on_alarm_triggered()
{
    ESP_LOGI(TAG, "Alarm triggered");
}

static void on_device_changed(const SmartDevice &device)
{
    ESP_LOGI(TAG, "Device changed: %s - %s", device.name.c_str(), device.state.power ? "ON" : "OFF");
}

static void on_scene_activated(const std::string &name)
{
    ESP_LOGI(TAG, "Scene activated: %s", name.c_str());
}

static void on_notification(const std::string &text)
{
    ESP_LOGI(TAG, "Notification: %s", text.c_str());
    // Show notification on display if available
    // This will be handled by the Display module's emote system
}
