/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include <string>
#include <vector>
#include <functional>
#include <mutex>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_log.h"
#include "esp_codec_dev.h"
#include "driver/i2s_types.h"
#include "driver/i2c_master.h"

namespace esp_brookesia::home_panel {

/**
 * @brief Navigation audio clip identifiers
 */
enum class NavAudioClip : uint8_t {
    GO_STRAIGHT = 0,
    TURN_LEFT,
    TURN_RIGHT,
    ARRIVE,
    DISTANCE_100M,
    DISTANCE_200M,
    DISTANCE_500M,
    DISTANCE_1KM,
    FRONT,
    AFTER,
    MAX,
};

/**
 * @brief Notification audio clip identifiers
 */
enum class NotifyAudioClip : uint8_t {
    HELLO = 0,
    OK,
    SORRY,
    BATTERY_LOW,
    CHARGING,
    WIFI_CONNECTED,
    WIFI_DISCONNECTED,
    ALARM,
    MAX,
};

/**
 * @brief TTS playback state
 */
enum class TTSState {
    IDLE,
    PLAYING,
};

/**
 * @brief TTS callback types
 */
using TTSCallback = std::function<void()>;

/**
 * @brief TTS callbacks structure
 */
struct TTSCallbacks {
    std::function<void(TTSState)> on_state_changed;
    std::function<void()> on_play_complete;
};

/**
 * @brief WAV file header structure (44 bytes)
 */
struct __attribute__((packed)) WavHeader {
    char     riff_tag[4];       // "RIFF"
    uint32_t file_size;         // File size - 8
    char     wave_tag[4];       // "WAVE"
    char     fmt_tag[4];        // "fmt "
    uint32_t fmt_size;          // 16 for PCM
    uint16_t audio_format;      // 1 = PCM
    uint16_t num_channels;      // 1 = Mono
    uint32_t sample_rate;       // e.g. 16000
    uint32_t byte_rate;         // sample_rate * num_channels * bits_per_sample / 8
    uint16_t block_align;       // num_channels * bits_per_sample / 8
    uint16_t bits_per_sample;   // 16
    char     data_tag[4];       // "data"
    uint32_t data_size;         // Data size in bytes
};

/**
 * @brief TTS Manager - handles offline TTS with pre-recorded WAV clips
 *
 * Uses ES8311 DAC via I2S (16kHz, 16-bit, Mono) with PA control on GPIO9.
 * Audio clips are stored on SD card or SPIFFS in WAV format.
 */
class TTSManager {
public:
    static TTSManager& get_instance() {
        static TTSManager instance;
        return instance;
    }

    /**
     * @brief Initialize TTS manager
     * @param audio_base_path Base path for audio files (e.g. "/sdcard/tts")
     * @return true on success
     */
    bool init(const std::string& audio_base_path = "/sdcard/tts");

    /**
     * @brief Speak text by parsing keywords and playing matching audio clips
     * @param text Input text to parse and speak
     * @return true if audio was found and played
     */
    bool speak(const std::string& text);

    /**
     * @brief Play a specific navigation audio clip
     * @param clip Navigation clip identifier
     * @return true on success
     */
    bool speak_navigation(NavAudioClip clip);

    /**
     * @brief Speak navigation prompt with distance and action
     * @param distance Distance in meters
     * @param action 0=straight, 1=left, 2=right, 3=arrive
     * @return true on success
     */
    bool speak_navigation_prompt(uint16_t distance, uint8_t action);

    /**
     * @brief Play a specific notification audio clip
     * @param clip Notification clip identifier
     * @return true on success
     */
    bool speak_notification(NotifyAudioClip clip);

    /**
     * @brief Speak a notification by type string
     * @param type Notification type (e.g. "battery_low", "wifi_connected")
     * @return true on success
     */
    bool speak_notification(const std::string& type);

    /**
     * @brief Speak AI reply text (simplified - plays common phrases)
     * @param reply AI reply text
     * @return true on success
     */
    bool speak_ai_reply(const std::string& reply);

    /**
     * @brief Play a single WAV file
     * @param path Full path to WAV file
     * @return true on success
     */
    bool play_wav_file(const std::string& path);

    /**
     * @brief Play multiple WAV files in sequence with gaps
     * @param paths List of WAV file paths
     * @param gap_ms Gap between files in milliseconds (default 50ms)
     * @return true on success
     */
    bool play_wav_files(const std::vector<std::string>& paths, uint32_t gap_ms = 50);

    /**
     * @brief Stop current playback
     */
    void stop();

    /**
     * @brief Set volume (0-100)
     * @param volume Volume level
     */
    void set_volume(uint8_t volume);

    /**
     * @brief Get current volume
     */
    uint8_t get_volume() const { return volume_; }

    /**
     * @brief Check if currently playing
     */
    bool is_playing() const { return state_ == TTSState::PLAYING; }

    /**
     * @brief Get current state
     */
    TTSState get_state() const { return state_; }

    /**
     * @brief Set callbacks
     */
    void set_callbacks(const TTSCallbacks& cbs) { callbacks_ = cbs; }

    /**
     * @brief Check if TTS is initialized
     */
    bool is_initialized() const { return initialized_; }

private:
    TTSManager() = default;
    ~TTSManager();
    TTSManager(const TTSManager&) = delete;
    TTSManager& operator=(const TTSManager&) = delete;

    // Audio codec initialization
    bool init_audio_codec();
    bool init_i2s_tx();
    bool init_i2c_bus();

    // PA control
    void pa_enable(bool enable);

    // WAV file operations
    bool read_wav_file(const std::string& path, std::vector<int16_t>& pcm_data,
                       uint32_t& sample_rate, uint16_t& channels, uint16_t& bits_per_sample);
    bool validate_wav_header(const WavHeader& header);

    // Audio playback
    bool play_pcm_data(const int16_t* data, size_t samples);
    void play_silence(uint32_t duration_ms);

    // Text parsing
    std::vector<std::string> parse_text_to_clips(const std::string& text);
    std::string get_clip_path(const std::string& category, const std::string& filename);

    // Playback task
    static void playback_task(void* arg);
    void process_play_request(const std::vector<std::string>& files, uint32_t gap_ms);

    // State management
    void set_state(TTSState state);

    // Members
    TTSCallbacks callbacks_;
    TTSState state_ = TTSState::IDLE;
    uint8_t volume_ = 70;
    bool initialized_ = false;
    std::string audio_base_path_;

    // Audio handles
    esp_codec_dev_handle_t codec_dev_ = nullptr;
    i2s_chan_handle_t tx_chan_ = nullptr;
    i2c_master_bus_handle_t i2c_bus_ = nullptr;
    SemaphoreHandle_t codec_mutex_ = nullptr;

    // Playback task
    TaskHandle_t task_handle_ = nullptr;
    QueueHandle_t play_queue_ = nullptr;

    // Playback control
    volatile bool stop_requested_ = false;

    // Play request structure
    struct PlayRequest {
        std::vector<std::string>* files;
        uint32_t gap_ms;
    };

    // Audio format constants
    static constexpr uint32_t SAMPLE_RATE = 16000;
    static constexpr uint16_t BITS_PER_SAMPLE = 16;
    static constexpr uint16_t NUM_CHANNELS = 1;

    // Hardware pin definitions
    static constexpr int I2S_MCLK_PIN = 2;
    static constexpr int I2S_BCLK_PIN = 48;
    static constexpr int I2S_LRCK_PIN = 38;
    static constexpr int I2S_DOUT_PIN = 47;
    static constexpr int PA_CTRL_PIN = 9;
    static constexpr int I2C_SDA_PIN = 11;
    static constexpr int I2C_SCL_PIN = 10;
    static constexpr uint8_t ES8311_ADDR = 0x18;  // 7-bit address (0x30 8-bit)
};

} // namespace esp_brookesia::home_panel
