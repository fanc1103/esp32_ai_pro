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
#include "esp_log.h"

namespace esp_brookesia::home_panel {

/**
 * @brief Music playback state
 */
enum class MusicState {
    IDLE,
    PLAYING,
    PAUSED,
};

/**
 * @brief Music player callbacks
 */
struct MusicPlayerCallbacks {
    std::function<void(MusicState)> on_state_changed;
    std::function<void(const std::string&)> on_song_changed;
    std::function<void()> on_playlist_finished;
};

/**
 * @brief Music Player - wraps ESP-Brookesia Audio Service
 */
class MusicPlayer {
public:
    static MusicPlayer& get_instance() {
        static MusicPlayer instance;
        return instance;
    }

    /**
     * @brief Initialize music player (call after ServiceManager started)
     */
    bool init();

    /**
     * @brief Play a single file
     * @param path e.g. "file:/spiffs/music.mp3" or "file:/sdcard/song.mp3"
     * @param interrupt whether to interrupt current playback
     */
    bool play(const std::string& path, bool interrupt = true);

    /**
     * @brief Play a playlist (multiple files in sequence)
     * @param paths list of file paths
     * @param loop whether to loop the playlist infinitely
     */
    bool play_list(const std::vector<std::string>& paths, bool loop = false);

    /**
     * @brief Play SD card music files (auto-discover .mp3 files)
     * @param loop whether to loop
     */
    bool play_sdcard_music(bool loop = true);

    /**
     * @brief Pause playback
     */
    bool pause();

    /**
     * @brief Resume playback
     */
    bool resume();

    /**
     * @brief Stop playback
     */
    bool stop();

    /**
     * @brief Toggle pause/resume
     */
    bool toggle_pause();

    /**
     * @brief Set volume (0.0 ~ 1.0)
     */
    bool set_volume(float volume);

    /**
     * @brief Get current volume
     */
    float get_volume() const { return volume_; }

    /**
     * @brief Set mute
     */
    bool set_mute(bool mute);

    /**
     * @brief Get playback state
     */
    MusicState get_state() const { return state_; }

    /**
     * @brief Set callbacks
     */
    void set_callbacks(const MusicPlayerCallbacks& cbs) { callbacks_ = cbs; }

private:
    MusicPlayer() = default;
    ~MusicPlayer() = default;
    MusicPlayer(const MusicPlayer&) = delete;
    MusicPlayer& operator=(const MusicPlayer&) = delete;

    void set_state(MusicState state);

    MusicPlayerCallbacks callbacks_;
    MusicState state_ = MusicState::IDLE;
    float volume_ = 0.7f;
    bool muted_ = false;
    std::string current_song_;
    std::vector<std::string> current_playlist_;
    bool playlist_loop_ = false;
};

} // namespace esp_brookesia::home_panel
