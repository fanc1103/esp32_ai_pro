/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "tts_manager.hpp"
#include <cstring>
#include <algorithm>
#include <dirent.h>
#include "esp_log.h"
#include "esp_check.h"
#include "driver/i2s_std.h"
#include "driver/i2c_master.h"
#include "driver/gpio.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"

static const char* TAG = "TTSManager";

// Play queue depth
#define TTS_PLAY_QUEUE_DEPTH  4
// Task stack size
#define TTS_TASK_STACK_SIZE   8192
// Task priority
#define TTS_TASK_PRIORITY     4

namespace esp_brookesia::home_panel {

// ===== Navigation clip filename mapping =====
static const char* nav_clip_filenames[] = {
    "go_straight.wav",    // GO_STRAIGHT
    "turn_left.wav",      // TURN_LEFT
    "turn_right.wav",     // TURN_RIGHT
    "arrive.wav",         // ARRIVE
    "distance_100.wav",   // DISTANCE_100M
    "distance_200.wav",   // DISTANCE_200M
    "distance_500.wav",   // DISTANCE_500M
    "distance_1km.wav",   // DISTANCE_1KM
    "front.wav",          // FRONT
    "after.wav",          // AFTER
};

// ===== Notification clip filename mapping =====
static const char* notify_clip_filenames[] = {
    "hello.wav",             // HELLO
    "ok.wav",                // OK
    "sorry.wav",             // SORRY
    "battery_low.wav",       // BATTERY_LOW
    "charging.wav",          // CHARGING
    "wifi_connected.wav",    // WIFI_CONNECTED
    "wifi_disconnected.wav", // WIFI_DISCONNECTED
    "alarm.wav",             // ALARM
};

// ===== Text-to-clip keyword mapping =====
struct KeywordMapping {
    const char* keyword;
    const char* category;   // "navigation", "common", "ai_reply"
    const char* filename;
};

static const KeywordMapping keyword_mappings[] = {
    // Navigation keywords
    {"直行",    "navigation", "go_straight.wav"},
    {"左转",    "navigation", "turn_left.wav"},
    {"右转",    "navigation", "turn_right.wav"},
    {"到达",    "navigation", "arrive.wav"},
    {"目的地",  "navigation", "arrive.wav"},
    {"100米",   "navigation", "distance_100.wav"},
    {"200米",   "navigation", "distance_200.wav"},
    {"500米",   "navigation", "distance_500.wav"},
    {"1公里",   "navigation", "distance_1km.wav"},
    {"前方",    "navigation", "front.wav"},
    {"经过",    "navigation", "after.wav"},

    // Common notification keywords
    {"你好",    "common", "hello.wav"},
    {"好的",    "common", "ok.wav"},
    {"抱歉",    "common", "sorry.wav"},
    {"电量低",  "common", "battery_low.wav"},
    {"充电",    "common", "charging.wav"},
    {"WiFi已连接",  "common", "wifi_connected.wav"},
    {"WiFi已断开",  "common", "wifi_disconnected.wav"},
    {"闹钟",    "common", "alarm.wav"},

    // AI reply keywords
    {"让我想想",    "ai_reply", "thinking.wav"},
    {"完成了",      "ai_reply", "done.wav"},
    {"出错了",      "ai_reply", "error.wav"},
    {"没听清",      "ai_reply", "not_understand.wav"},
    {"请再说一遍",  "ai_reply", "please_repeat.wav"},
};

TTSManager::~TTSManager()
{
    stop();
    if (task_handle_) {
        vTaskDelete(task_handle_);
        task_handle_ = nullptr;
    }
    if (play_queue_) {
        vQueueDelete(play_queue_);
        play_queue_ = nullptr;
    }
    if (codec_dev_) {
        esp_codec_dev_close(codec_dev_);
        esp_codec_dev_delete(codec_dev_);
        codec_dev_ = nullptr;
    }
    if (tx_chan_) {
        i2s_channel_disable(tx_chan_);
        i2s_del_channel(tx_chan_);
        tx_chan_ = nullptr;
    }
    if (codec_mutex_) {
        vSemaphoreDelete(codec_mutex_);
        codec_mutex_ = nullptr;
    }
}

bool TTSManager::init(const std::string& audio_base_path)
{
    if (initialized_) {
        ESP_LOGW(TAG, "TTS Manager already initialized");
        return true;
    }

    ESP_LOGI(TAG, "Initializing TTS Manager");
    ESP_LOGI(TAG, "Audio base path: %s", audio_base_path.c_str());

    audio_base_path_ = audio_base_path;

    // Create mutex for codec access
    codec_mutex_ = xSemaphoreCreateMutex();
    if (!codec_mutex_) {
        ESP_LOGE(TAG, "Failed to create codec mutex");
        return false;
    }

    // Create play queue
    play_queue_ = xQueueCreate(TTS_PLAY_QUEUE_DEPTH, sizeof(PlayRequest*));
    if (!play_queue_) {
        ESP_LOGE(TAG, "Failed to create play queue");
        return false;
    }

    // Initialize audio codec (lazy init - will be done on first play)
    if (!init_audio_codec()) {
        ESP_LOGW(TAG, "Audio codec init failed, will retry on first play");
    }

    // Create playback task
    BaseType_t ret = xTaskCreatePinnedToCore(
        playback_task,
        "tts_playback",
        TTS_TASK_STACK_SIZE,
        this,
        TTS_TASK_PRIORITY,
        &task_handle_,
        1  // Core 1
    );

    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create playback task");
        return false;
    }

    initialized_ = true;
    ESP_LOGI(TAG, "TTS Manager initialized successfully");
    return true;
}

bool TTSManager::init_audio_codec()
{
    if (codec_dev_) {
        return true;  // Already initialized
    }

    ESP_LOGI(TAG, "Initializing audio codec (ES8311 + I2S)");

    // Step 1: Initialize I2S TX channel
    if (!init_i2s_tx()) {
        ESP_LOGE(TAG, "Failed to initialize I2S TX");
        return false;
    }

    // Step 2: Initialize I2C bus for codec control
    if (!init_i2c_bus()) {
        ESP_LOGE(TAG, "Failed to initialize I2C bus");
        return false;
    }

    // Step 3: Create codec control interface via I2C
    audio_codec_i2c_cfg_t i2c_cfg = {
        .port = 0,
        .addr = ES8311_ADDR,
        .bus_handle = i2c_bus_,
    };
    const audio_codec_ctrl_if_t* ctrl_if = audio_codec_new_i2c_ctrl(&i2c_cfg);
    if (!ctrl_if) {
        ESP_LOGE(TAG, "Failed to create I2C control interface");
        return false;
    }

    // Step 4: Create GPIO interface
    const audio_codec_gpio_if_t* gpio_if = audio_codec_new_gpio();
    if (!gpio_if) {
        ESP_LOGE(TAG, "Failed to create GPIO interface");
        return false;
    }

    // Step 5: Create ES8311 codec instance
    es8311_codec_cfg_t es_cfg = {
        .ctrl_if = ctrl_if,
        .gpio_if = gpio_if,
        .codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC,
        .pa_pin = PA_CTRL_PIN,
        .pa_reverted = false,
        .master_mode = false,
        .use_mclk = true,
        .hw_gain = {
            .pa_voltage = 5.0f,
            .codec_dac_voltage = 3.3f,
        },
    };
    const audio_codec_if_t* codec_if = es8311_codec_new(&es_cfg);
    if (!codec_if) {
        ESP_LOGE(TAG, "Failed to create ES8311 codec interface");
        return false;
    }

    // Step 6: Create I2S data interface
    audio_codec_i2s_cfg_t i2s_cfg = {
        .port = 0,
        .rx_handle = NULL,
        .tx_handle = tx_chan_,
    };
    const audio_codec_data_if_t* data_if = audio_codec_new_i2s_data(&i2s_cfg);
    if (!data_if) {
        ESP_LOGE(TAG, "Failed to create I2S data interface");
        return false;
    }

    // Step 7: Create codec device
    esp_codec_dev_cfg_t dev_cfg = {
        .dev_type = ESP_CODEC_DEV_TYPE_OUT,
        .codec_if = codec_if,
        .data_if = data_if,
    };
    codec_dev_ = esp_codec_dev_new(&dev_cfg);
    if (!codec_dev_) {
        ESP_LOGE(TAG, "Failed to create codec device");
        return false;
    }

    // Step 8: Open codec with audio format
    esp_codec_dev_sample_info_t fs = {
        .bits_per_sample = BITS_PER_SAMPLE,
        .channel = NUM_CHANNELS,
        .sample_rate = SAMPLE_RATE,
    };
    esp_err_t err = esp_codec_dev_open(codec_dev_, &fs);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to open codec device: %s", esp_err_to_name(err));
        return false;
    }

    // Step 9: Set initial volume
    esp_codec_dev_set_out_vol(codec_dev_, volume_);

    ESP_LOGI(TAG, "Audio codec initialized: %luHz, %d-bit, Mono, PA=GPIO%d",
             (unsigned long)SAMPLE_RATE, BITS_PER_SAMPLE, PA_CTRL_PIN);
    return true;
}

bool TTSManager::init_i2s_tx()
{
    if (tx_chan_) {
        return true;
    }

    // Create I2S channel
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan_cfg.auto_clear = true;  // Zero buffer on underrun

    esp_err_t err = i2s_new_channel(&chan_cfg, &tx_chan_, NULL);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2s_new_channel failed: %s", esp_err_to_name(err));
        return false;
    }

    // Configure I2S standard mode
    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
            I2S_DATA_BIT_WIDTH_16BIT,
            I2S_SLOT_MODE_MONO
        ),
        .gpio_cfg = {
            .mclk = static_cast<gpio_num_t>(I2S_MCLK_PIN),
            .bclk = static_cast<gpio_num_t>(I2S_BCLK_PIN),
            .ws   = static_cast<gpio_num_t>(I2S_LRCK_PIN),
            .dout = static_cast<gpio_num_t>(I2S_DOUT_PIN),
            .din  = I2S_GPIO_UNUSED,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv   = false,
            },
        },
    };
    std_cfg.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;

    err = i2s_channel_init_std_mode(tx_chan_, &std_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2s_channel_init_std_mode failed: %s", esp_err_to_name(err));
        return false;
    }

    err = i2s_channel_enable(tx_chan_);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2s_channel_enable failed: %s", esp_err_to_name(err));
        return false;
    }

    ESP_LOGI(TAG, "I2S TX initialized: MCLK=%d, BCLK=%d, LRCK=%d, DOUT=%d",
             I2S_MCLK_PIN, I2S_BCLK_PIN, I2S_LRCK_PIN, I2S_DOUT_PIN);
    return true;
}

bool TTSManager::init_i2c_bus()
{
    if (i2c_bus_) {
        return true;
    }

    i2c_master_bus_config_t bus_cfg = {
        .i2c_port = 0,
        .sda_io_num = static_cast<gpio_num_t>(I2C_SDA_PIN),
        .scl_io_num = static_cast<gpio_num_t>(I2C_SCL_PIN),
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags = {
            .enable_internal_pullup = true,
        },
    };

    esp_err_t err = i2c_new_master_bus(&bus_cfg, &i2c_bus_);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2c_new_master_bus failed: %s", esp_err_to_name(err));
        return false;
    }

    ESP_LOGI(TAG, "I2C bus initialized: SDA=%d, SCL=%d", I2C_SDA_PIN, I2C_SCL_PIN);
    return true;
}

void TTSManager::pa_enable(bool enable)
{
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << PA_CTRL_PIN),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&io_conf);
    gpio_set_level(static_cast<gpio_num_t>(PA_CTRL_PIN), enable ? 1 : 0);

    if (enable) {
        vTaskDelay(pdMS_TO_TICKS(10));  // Small delay for PA to stabilize
    }
}

bool TTSManager::validate_wav_header(const WavHeader& header)
{
    // Check RIFF/WAVE tags
    if (memcmp(header.riff_tag, "RIFF", 4) != 0 ||
        memcmp(header.wave_tag, "WAVE", 4) != 0) {
        ESP_LOGE(TAG, "Invalid WAV header: missing RIFF/WAVE tag");
        return false;
    }

    // Check fmt tag
    if (memcmp(header.fmt_tag, "fmt ", 4) != 0) {
        ESP_LOGE(TAG, "Invalid WAV header: missing fmt tag");
        return false;
    }

    // Check data tag
    if (memcmp(header.data_tag, "data", 4) != 0) {
        ESP_LOGE(TAG, "Invalid WAV header: missing data tag");
        return false;
    }

    // Check PCM format
    if (header.audio_format != 1) {
        ESP_LOGE(TAG, "Unsupported WAV format: %d (only PCM supported)", header.audio_format);
        return false;
    }

    // Check audio parameters
    if (header.sample_rate != SAMPLE_RATE) {
        ESP_LOGW(TAG, "WAV sample rate mismatch: got %lu, expected %lu",
                 (unsigned long)header.sample_rate, (unsigned long)SAMPLE_RATE);
        // Allow mismatch but warn
    }

    if (header.bits_per_sample != BITS_PER_SAMPLE) {
        ESP_LOGW(TAG, "WAV bit depth mismatch: got %d, expected %d",
                 header.bits_per_sample, BITS_PER_SAMPLE);
    }

    if (header.num_channels != NUM_CHANNELS) {
        ESP_LOGW(TAG, "WAV channel count mismatch: got %d, expected %d",
                 header.num_channels, NUM_CHANNELS);
    }

    return true;
}

bool TTSManager::read_wav_file(const std::string& path, std::vector<int16_t>& pcm_data,
                               uint32_t& sample_rate, uint16_t& channels,
                               uint16_t& bits_per_sample)
{
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) {
        ESP_LOGE(TAG, "Failed to open WAV file: %s", path.c_str());
        return false;
    }

    // Read header
    WavHeader header;
    size_t read_bytes = fread(&header, 1, sizeof(WavHeader), f);
    if (read_bytes != sizeof(WavHeader)) {
        ESP_LOGE(TAG, "Failed to read WAV header: %s", path.c_str());
        fclose(f);
        return false;
    }

    // Validate header
    if (!validate_wav_header(header)) {
        fclose(f);
        return false;
    }

    // Store format info
    sample_rate = header.sample_rate;
    channels = header.num_channels;
    bits_per_sample = header.bits_per_sample;

    // Calculate number of samples
    size_t data_bytes = header.data_size;
    size_t num_samples = data_bytes / sizeof(int16_t);

    // Read PCM data
    pcm_data.resize(num_samples);
    read_bytes = fread(pcm_data.data(), 1, data_bytes, f);
    fclose(f);

    if (read_bytes != data_bytes) {
        ESP_LOGW(TAG, "WAV data truncated: expected %lu, got %lu",
                 (unsigned long)data_bytes, (unsigned long)read_bytes);
        pcm_data.resize(read_bytes / sizeof(int16_t));
    }

    ESP_LOGD(TAG, "Read WAV: %s (%lu samples, %luHz, %d-bit, %d ch)",
             path.c_str(), (unsigned long)pcm_data.size(),
             (unsigned long)sample_rate, bits_per_sample, channels);
    return true;
}

bool TTSManager::play_pcm_data(const int16_t* data, size_t samples)
{
    if (!codec_dev_ || !data || samples == 0) {
        return false;
    }

    if (xSemaphoreTake(codec_mutex_, pdMS_TO_TICKS(5000)) != pdTRUE) {
        ESP_LOGE(TAG, "Failed to take codec mutex");
        return false;
    }

    esp_err_t err = esp_codec_dev_write(codec_dev_, (void*)data, samples * sizeof(int16_t));
    xSemaphoreGive(codec_mutex_);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_codec_dev_write failed: %s", esp_err_to_name(err));
        return false;
    }

    return true;
}

void TTSManager::play_silence(uint32_t duration_ms)
{
    if (!codec_dev_ || duration_ms == 0) {
        return;
    }

    size_t silence_samples = (SAMPLE_RATE * duration_ms) / 1000;
    static int16_t silence_buf[512];
    memset(silence_buf, 0, sizeof(silence_buf));

    while (silence_samples > 0 && !stop_requested_) {
        size_t n = std::min(silence_samples, (size_t)512);
        play_pcm_data(silence_buf, n);
        silence_samples -= n;
    }
}

std::string TTSManager::get_clip_path(const std::string& category, const std::string& filename)
{
    return audio_base_path_ + "/" + category + "/" + filename;
}

std::vector<std::string> TTSManager::parse_text_to_clips(const std::string& text)
{
    std::vector<std::string> clips;
    std::string remaining = text;

    // Try to match keywords from the text
    for (const auto& mapping : keyword_mappings) {
        size_t pos = remaining.find(mapping.keyword);
        if (pos != std::string::npos) {
            std::string path = get_clip_path(mapping.category, mapping.filename);

            // Check if file exists
            FILE* f = fopen(path.c_str(), "rb");
            if (f) {
                fclose(f);
                clips.push_back(path);
                ESP_LOGD(TAG, "Matched keyword '%s' -> %s", mapping.keyword, path.c_str());
            } else {
                ESP_LOGD(TAG, "Clip not found for keyword '%s': %s", mapping.keyword, path.c_str());
            }
        }
    }

    // If no keywords matched, try direct filename approach
    if (clips.empty()) {
        ESP_LOGD(TAG, "No keywords matched in text: %s", text.c_str());
    }

    return clips;
}

bool TTSManager::speak(const std::string& text)
{
    if (!initialized_) {
        ESP_LOGE(TAG, "TTS Manager not initialized");
        return false;
    }

    if (text.empty()) {
        ESP_LOGW(TAG, "Empty text to speak");
        return false;
    }

    ESP_LOGI(TAG, "Speaking: %s", text.c_str());

    // Parse text to audio clips
    auto clips = parse_text_to_clips(text);
    if (clips.empty()) {
        ESP_LOGW(TAG, "No audio clips found for text");
        return false;
    }

    return play_wav_files(clips);
}

bool TTSManager::speak_navigation(NavAudioClip clip)
{
    if (!initialized_ || clip >= NavAudioClip::MAX) {
        return false;
    }

    std::string path = get_clip_path("navigation", nav_clip_filenames[static_cast<int>(clip)]);
    return play_wav_file(path);
}

bool TTSManager::speak_navigation_prompt(uint16_t distance, uint8_t action)
{
    if (!initialized_) {
        return false;
    }

    std::vector<std::string> clips;

    // Add "front" clip
    clips.push_back(get_clip_path("navigation", "front.wav"));

    // Add distance clip
    if (distance >= 1000) {
        clips.push_back(get_clip_path("navigation", "distance_1km.wav"));
    } else if (distance >= 500) {
        clips.push_back(get_clip_path("navigation", "distance_500.wav"));
    } else if (distance >= 200) {
        clips.push_back(get_clip_path("navigation", "distance_200.wav"));
    } else if (distance >= 100) {
        clips.push_back(get_clip_path("navigation", "distance_100.wav"));
    }

    // Add action clip
    switch (action) {
    case 0: clips.push_back(get_clip_path("navigation", "go_straight.wav")); break;
    case 1: clips.push_back(get_clip_path("navigation", "turn_left.wav")); break;
    case 2: clips.push_back(get_clip_path("navigation", "turn_right.wav")); break;
    case 3: clips.push_back(get_clip_path("navigation", "arrive.wav")); break;
    default:
        ESP_LOGW(TAG, "Unknown navigation action: %d", action);
        break;
    }

    return play_wav_files(clips);
}

bool TTSManager::speak_notification(NotifyAudioClip clip)
{
    if (!initialized_ || clip >= NotifyAudioClip::MAX) {
        return false;
    }

    std::string path = get_clip_path("common", notify_clip_filenames[static_cast<int>(clip)]);
    return play_wav_file(path);
}

bool TTSManager::speak_notification(const std::string& type)
{
    if (!initialized_) {
        return false;
    }

    // Map type string to clip
    struct TypeMapping {
        const char* type;
        NotifyAudioClip clip;
    };

    static const TypeMapping type_mappings[] = {
        {"battery_low",      NotifyAudioClip::BATTERY_LOW},
        {"charging",         NotifyAudioClip::CHARGING},
        {"wifi_connected",   NotifyAudioClip::WIFI_CONNECTED},
        {"wifi_disconnected", NotifyAudioClip::WIFI_DISCONNECTED},
        {"alarm",            NotifyAudioClip::ALARM},
        {"hello",            NotifyAudioClip::HELLO},
        {"ok",               NotifyAudioClip::OK},
        {"sorry",            NotifyAudioClip::SORRY},
    };

    for (const auto& mapping : type_mappings) {
        if (type == mapping.type) {
            return speak_notification(mapping.clip);
        }
    }

    ESP_LOGW(TAG, "Unknown notification type: %s", type.c_str());
    return false;
}

bool TTSManager::speak_ai_reply(const std::string& reply)
{
    if (!initialized_) {
        return false;
    }

    ESP_LOGI(TAG, "AI reply: %s", reply.c_str());

    // Try to match common AI reply keywords
    auto clips = parse_text_to_clips(reply);
    if (clips.empty()) {
        // Fallback: play "thinking" sound
        std::string path = get_clip_path("ai_reply", "thinking.wav");
        FILE* f = fopen(path.c_str(), "rb");
        if (f) {
            fclose(f);
            clips.push_back(path);
        }
    }

    if (clips.empty()) {
        ESP_LOGW(TAG, "No AI reply clips found");
        return false;
    }

    return play_wav_files(clips);
}

bool TTSManager::play_wav_file(const std::string& path)
{
    if (!initialized_) {
        ESP_LOGE(TAG, "TTS Manager not initialized");
        return false;
    }

    // Lazy init audio codec
    if (!codec_dev_) {
        if (!init_audio_codec()) {
            ESP_LOGE(TAG, "Audio codec initialization failed");
            return false;
        }
    }

    ESP_LOGI(TAG, "Playing WAV file: %s", path.c_str());

    // Read WAV file
    std::vector<int16_t> pcm_data;
    uint32_t sample_rate;
    uint16_t channels, bits_per_sample;

    if (!read_wav_file(path, pcm_data, sample_rate, channels, bits_per_sample)) {
        ESP_LOGE(TAG, "Failed to read WAV file: %s", path.c_str());
        return false;
    }

    if (pcm_data.empty()) {
        ESP_LOGW(TAG, "WAV file is empty: %s", path.c_str());
        return false;
    }

    // Enable PA
    pa_enable(true);

    // Set state to playing
    set_state(TTSState::PLAYING);

    // Play PCM data
    bool success = play_pcm_data(pcm_data.data(), pcm_data.size());

    // Add small silence at the end to prevent DAC noise
    play_silence(50);

    // Disable PA
    pa_enable(false);

    // Set state back to idle
    set_state(TTSState::IDLE);

    if (callbacks_.on_play_complete) {
        callbacks_.on_play_complete();
    }

    return success;
}

bool TTSManager::play_wav_files(const std::vector<std::string>& paths, uint32_t gap_ms)
{
    if (!initialized_ || paths.empty()) {
        return false;
    }

    // Create a new play request
    PlayRequest* req = new PlayRequest;
    req->files = new std::vector<std::string>(paths);
    req->gap_ms = gap_ms;

    // Send to playback task
    if (xQueueSend(play_queue_, &req, pdMS_TO_TICKS(1000)) != pdTRUE) {
        ESP_LOGE(TAG, "Play queue full, dropping request");
        delete req->files;
        delete req;
        return false;
    }

    return true;
}

void TTSManager::stop()
{
    stop_requested_ = true;

    // Wait for playback to finish
    if (state_ == TTSState::PLAYING) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    stop_requested_ = false;
}

void TTSManager::set_volume(uint8_t volume)
{
    volume_ = std::min(volume, (uint8_t)100);
    ESP_LOGI(TAG, "Volume set to: %d%%", volume_);

    if (codec_dev_) {
        xSemaphoreTake(codec_mutex_, portMAX_DELAY);
        esp_codec_dev_set_out_vol(codec_dev_, volume_);
        xSemaphoreGive(codec_mutex_);
    }
}

void TTSManager::set_state(TTSState state)
{
    if (state_ != state) {
        state_ = state;
        const char* names[] = {"IDLE", "PLAYING"};
        ESP_LOGD(TAG, "State -> %s", names[static_cast<int>(state)]);

        if (callbacks_.on_state_changed) {
            callbacks_.on_state_changed(state);
        }
    }
}

void TTSManager::process_play_request(const std::vector<std::string>& files, uint32_t gap_ms)
{
    if (files.empty()) {
        return;
    }

    // Lazy init audio codec
    if (!codec_dev_) {
        if (!init_audio_codec()) {
            ESP_LOGE(TAG, "Audio codec initialization failed");
            return;
        }
    }

    // Enable PA
    pa_enable(true);
    set_state(TTSState::PLAYING);
    stop_requested_ = false;

    for (size_t i = 0; i < files.size(); i++) {
        if (stop_requested_) {
            ESP_LOGI(TAG, "Playback stopped by request");
            break;
        }

        const auto& path = files[i];
        ESP_LOGI(TAG, "Playing clip %d/%d: %s", (int)(i + 1), (int)files.size(), path.c_str());

        // Read WAV file
        std::vector<int16_t> pcm_data;
        uint32_t sample_rate;
        uint16_t channels, bits_per_sample;

        if (!read_wav_file(path, pcm_data, sample_rate, channels, bits_per_sample)) {
            ESP_LOGW(TAG, "Failed to read clip: %s, skipping", path.c_str());
            continue;
        }

        if (pcm_data.empty()) {
            ESP_LOGW(TAG, "Empty clip: %s, skipping", path.c_str());
            continue;
        }

        // Play PCM data
        play_pcm_data(pcm_data.data(), pcm_data.size());

        // Add gap between clips (except after last clip)
        if (i < files.size() - 1 && gap_ms > 0) {
            play_silence(gap_ms);
        }
    }

    // Add final silence
    play_silence(50);

    // Disable PA
    pa_enable(false);
    set_state(TTSState::IDLE);

    if (callbacks_.on_play_complete) {
        callbacks_.on_play_complete();
    }
}

void TTSManager::playback_task(void* arg)
{
    TTSManager* self = static_cast<TTSManager*>(arg);
    PlayRequest* req = nullptr;

    ESP_LOGI(TAG, "Playback task started");

    while (true) {
        if (xQueueReceive(self->play_queue_, &req, portMAX_DELAY) == pdTRUE) {
            if (req) {
                self->process_play_request(*req->files, req->gap_ms);
                delete req->files;
                delete req;
                req = nullptr;
            }
        }
    }
}

} // namespace esp_brookesia::home_panel
