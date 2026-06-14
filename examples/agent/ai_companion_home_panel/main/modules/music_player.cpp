/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "music_player.hpp"
#include <algorithm>
#include <dirent.h>
#include "esp_log.h"
#include "brookesia/service_helper.hpp"
#include "brookesia/hal_interface.hpp"

static const char* TAG = "MusicPlayer";

using AudioHelper = esp_brookesia::service::helper::Audio;
using namespace esp_brookesia;

namespace esp_brookesia::home_panel {

bool MusicPlayer::init()
{
    ESP_LOGI(TAG, "Initializing music player");

    if (!AudioHelper::is_available()) {
        ESP_LOGW(TAG, "Audio service is not available");
        return false;
    }

    // Subscribe to play state changes
    auto on_play_state_changed = [this](const std::string& event_name, const std::string& play_state) {
        ESP_LOGI(TAG, "Play state: %s", play_state.c_str());

        if (play_state.find("Playing") != std::string::npos) {
            set_state(MusicState::PLAYING);
        } else if (play_state.find("Paused") != std::string::npos) {
            set_state(MusicState::PAUSED);
        } else if (play_state.find("Idle") != std::string::npos) {
            set_state(MusicState::IDLE);
            if (callbacks_.on_playlist_finished) {
                callbacks_.on_playlist_finished();
            }
        }
    };
    auto connection = AudioHelper::subscribe_event(AudioHelper::EventId::PlayStateChanged, on_play_state_changed);
    if (!connection.connected()) {
        ESP_LOGW(TAG, "Failed to subscribe play state event");
    }

    // Set initial volume
    auto vol_result = AudioHelper::call_function_sync(AudioHelper::FunctionId::SetVolume, (double)volume_);
    if (!vol_result) {
        ESP_LOGW(TAG, "Failed to set initial volume: %s", vol_result.error().c_str());
        return false;
    }

    ESP_LOGI(TAG, "Music player initialized");
    return true;
}

bool MusicPlayer::play(const std::string& path, bool interrupt)
{
    ESP_LOGI(TAG, "Play: %s (interrupt=%d)", path.c_str(), interrupt);

    current_song_ = path;
    if (callbacks_.on_song_changed) {
        callbacks_.on_song_changed(path);
    }

    AudioHelper::PlayUrlConfig config{
        .interrupt = interrupt,
    };
    auto result = AudioHelper::call_function_sync(
        AudioHelper::FunctionId::PlayUrl,
        path,
        BROOKESIA_DESCRIBE_TO_JSON(config).as_object()
    );

    if (!result) {
        ESP_LOGE(TAG, "Failed to play: %s", result.error().c_str());
        return false;
    }

    set_state(MusicState::PLAYING);
    return true;
}

bool MusicPlayer::play_list(const std::vector<std::string>& paths, bool loop)
{
    if (paths.empty()) {
        ESP_LOGW(TAG, "Playlist is empty");
        return false;
    }

    ESP_LOGI(TAG, "Play list: %d songs, loop=%d", (int)paths.size(), loop);
    for (const auto& p : paths) {
        ESP_LOGI(TAG, "  - %s", p.c_str());
    }

    current_playlist_ = paths;
    playlist_loop_ = loop;

    current_song_ = paths[0];
    if (callbacks_.on_song_changed) {
        callbacks_.on_song_changed(current_song_);
    }

    AudioHelper::PlayUrlConfig config{
        .interrupt = true,
        .loop_count = loop ? UINT32_MAX : 0,
    };
    auto result = AudioHelper::call_function_sync(
        AudioHelper::FunctionId::PlayUrls,
        BROOKESIA_DESCRIBE_TO_JSON(paths).as_array(),
        BROOKESIA_DESCRIBE_TO_JSON(config).as_object()
    );

    if (!result) {
        ESP_LOGE(TAG, "Failed to play list: %s", result.error().c_str());
        return false;
    }

    set_state(MusicState::PLAYING);
    return true;
}

bool MusicPlayer::play_sdcard_music(bool loop)
{
    ESP_LOGI(TAG, "Searching SD card for music files...");

    // Find SD card mount point
    auto [name, fs_iface] = hal::get_first_interface<hal::StorageFsIface>();
    if (!fs_iface) {
        ESP_LOGE(TAG, "No storage interface available");
        return false;
    }

    std::string sd_path;
    auto infos = fs_iface->get_all_info();
    for (const auto& info : infos) {
        if (info.fs_type == hal::StorageFsIface::FileSystemType::FATFS) {
            sd_path = info.mount_point;
            break;
        }
    }

    if (sd_path.empty()) {
        ESP_LOGE(TAG, "No SD card found");
        return false;
    }

    ESP_LOGI(TAG, "SD card mount: %s", sd_path.c_str());

    // Scan for .mp3 files
    std::vector<std::string> mp3_files;
    DIR* dir = opendir(sd_path.c_str());
    if (dir) {
        struct dirent* entry;
        while ((entry = readdir(dir)) != nullptr) {
            std::string filename(entry->d_name);
            // Check for .mp3 extension (case insensitive)
            if (filename.length() > 4) {
                std::string ext = filename.substr(filename.length() - 4);
                std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
                if (ext == ".mp3") {
                    mp3_files.push_back("file:" + sd_path + "/" + filename);
                }
            }
        }
        closedir(dir);
    }

    if (mp3_files.empty()) {
        ESP_LOGW(TAG, "No MP3 files found on SD card");
        return false;
    }

    // Sort files
    std::sort(mp3_files.begin(), mp3_files.end());

    ESP_LOGI(TAG, "Found %d MP3 files", (int)mp3_files.size());
    return play_list(mp3_files, loop);
}

bool MusicPlayer::pause()
{
    if (state_ != MusicState::PLAYING) return false;

    ESP_LOGI(TAG, "Pause");
    auto result = AudioHelper::call_function_sync(
        AudioHelper::FunctionId::PlayControl,
        BROOKESIA_DESCRIBE_TO_STR(AudioHelper::PlayControlAction::Pause)
    );
    return result.has_value();
}

bool MusicPlayer::resume()
{
    if (state_ != MusicState::PAUSED) return false;

    ESP_LOGI(TAG, "Resume");
    auto result = AudioHelper::call_function_sync(
        AudioHelper::FunctionId::PlayControl,
        BROOKESIA_DESCRIBE_TO_STR(AudioHelper::PlayControlAction::Resume)
    );
    return result.has_value();
}

bool MusicPlayer::stop()
{
    if (state_ == MusicState::IDLE) return false;

    ESP_LOGI(TAG, "Stop");
    auto result = AudioHelper::call_function_sync(
        AudioHelper::FunctionId::PlayControl,
        BROOKESIA_DESCRIBE_TO_STR(AudioHelper::PlayControlAction::Stop)
    );
    current_song_.clear();
    set_state(MusicState::IDLE);
    return result.has_value();
}

bool MusicPlayer::toggle_pause()
{
    if (state_ == MusicState::PLAYING) {
        return pause();
    } else if (state_ == MusicState::PAUSED) {
        return resume();
    }
    return false;
}

bool MusicPlayer::set_volume(float volume)
{
    volume_ = std::max(0.0f, std::min(1.0f, volume));
    ESP_LOGI(TAG, "Volume: %.0f%%", volume_ * 100);

    auto result = AudioHelper::call_function_sync(AudioHelper::FunctionId::SetVolume, (double)volume_);
    return result.has_value();
}

bool MusicPlayer::set_mute(bool mute)
{
    muted_ = mute;
    ESP_LOGI(TAG, "Mute: %d", mute);

    auto result = AudioHelper::call_function_sync(AudioHelper::FunctionId::SetMute, mute);
    return result.has_value();
}

void MusicPlayer::set_state(MusicState state)
{
    if (state_ != state) {
        state_ = state;
        const char* names[] = {"IDLE", "PLAYING", "PAUSED"};
        ESP_LOGI(TAG, "State -> %s", names[static_cast<int>(state)]);
        if (callbacks_.on_state_changed) {
            callbacks_.on_state_changed(state);
        }
    }
}

} // namespace esp_brookesia::home_panel
