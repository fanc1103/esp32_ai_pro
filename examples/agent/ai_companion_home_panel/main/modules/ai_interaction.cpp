/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "ai_interaction.hpp"
#include "home_control.hpp"
#include "music_player.hpp"
#include "feature_config.hpp"
#include <ctime>
#include <sstream>
#include <algorithm>
#include "cJSON.h"

static const char* TAG = "AIInteract";

#define HTTP_RESPONSE_BUFFER_SIZE 8192

namespace esp_brookesia::home_panel {

// ====================================================================
//  AIConfig helpers
// ====================================================================

std::string AIConfig::get_effective_url() const
{
    if (!api_url.empty()) {
        return api_url;
    }
    switch (provider) {
    case AIProvider::ANTHROPIC:
        return "https://api.anthropic.com/v1/messages";
    case AIProvider::OPENAI:
    default:
        return "https://api.openai.com/v1/chat/completions";
    }
}

std::string AIConfig::get_effective_model() const
{
    if (!model.empty()) {
        return model;
    }
    switch (provider) {
    case AIProvider::ANTHROPIC:
        return "claude-sonnet-4-20250514";
    case AIProvider::OPENAI:
    default:
        return "gpt-3.5-turbo";
    }
}

// ====================================================================
//  Lifecycle
// ====================================================================

AIInteraction::~AIInteraction()
{
    stop();
}

bool AIInteraction::init(const AIPersonality& personality)
{
    personality_ = personality;
    ESP_LOGI(TAG, "Initializing AI interaction: %s", personality_.name.c_str());
    add_to_history("system", config_.system_prompt);
    return true;
}

bool AIInteraction::configure(const AIConfig& config)
{
    config_ = config;

    const char* provider_names[] = {"OpenAI", "Anthropic", "Coze", "XiaoZhi", "Local"};
    ESP_LOGI(TAG, "Configuring AI provider: %s", provider_names[static_cast<int>(config.provider)]);
    ESP_LOGI(TAG, "  Model: %s", config_.get_effective_model().c_str());
    ESP_LOGI(TAG, "  URL  : %s", config_.get_effective_url().c_str());

    if (config.provider != AIProvider::LOCAL && config.api_key.empty()) {
        ESP_LOGW(TAG, "API key is empty, falling back to local mode");
        config_.provider = AIProvider::LOCAL;
    }

    connected_ = (config_.provider != AIProvider::LOCAL);
    return true;
}

bool AIInteraction::start()
{
    ESP_LOGI(TAG, "Starting AI interaction");
    set_emotion(Emotion::HAPPY);
    if (callbacks_.on_response) {
        callbacks_.on_response(personality_.greeting);
    }
    return true;
}

void AIInteraction::stop()
{
    ESP_LOGI(TAG, "Stopping AI interaction");
    set_emotion(Emotion::NEUTRAL);
}

// ====================================================================
//  Main entry
// ====================================================================

void AIInteraction::process_input(const std::string& input)
{
    ESP_LOGI(TAG, "User: %s", input.c_str());

    if (callbacks_.on_listening_changed) callbacks_.on_listening_changed(true);
    if (callbacks_.on_thinking_changed)  callbacks_.on_thinking_changed(true);
    set_emotion(Emotion::THINKING);

    add_to_history("user", input);
    handle_home_command(input);

    std::string response;
    switch (config_.provider) {
    case AIProvider::OPENAI:     response = call_openai_api(input);       break;
    case AIProvider::ANTHROPIC:  response = call_anthropic_api(input);    break;
    case AIProvider::COZE:       response = call_coze_api(input);         break;
    case AIProvider::XIAOZHI:    response = call_xiaozhi_api(input);      break;
    case AIProvider::LOCAL:
    default:                     response = process_with_local_ai(input); break;
    }

    add_to_history("assistant", response);
    set_emotion(detect_emotion(response));

    ESP_LOGI(TAG, "Assistant: %s", response.c_str());

    if (callbacks_.on_response)            callbacks_.on_response(response);
    if (callbacks_.on_listening_changed)   callbacks_.on_listening_changed(false);
    if (callbacks_.on_thinking_changed)    callbacks_.on_thinking_changed(false);

    last_interaction_time_ = xTaskGetTickCount() * portTICK_PERIOD_MS;
    interaction_count_++;
}

void AIInteraction::get_response(const std::string& query)
{
    process_input(query);
}

void AIInteraction::set_emotion(Emotion emotion)
{
    if (current_emotion_ != emotion) {
        current_emotion_ = emotion;
        ESP_LOGD(TAG, "Emotion: %s", get_emotion_emoji(emotion).c_str());
        if (callbacks_.on_emotion_changed) callbacks_.on_emotion_changed(emotion);
    }
}

// ====================================================================
//  Generic HTTP POST helper
// ====================================================================

std::string AIInteraction::http_post_json(
    const std::string& url,
    const std::string& json_body,
    const std::vector<std::pair<std::string, std::string>>& headers)
{
    http_response_.clear();

    esp_http_client_config_t cfg = {};
    cfg.url = url.c_str();
    cfg.event_handler = http_event_handler;
    cfg.user_data = this;
    cfg.buffer_size = HTTP_RESPONSE_BUFFER_SIZE;
    cfg.buffer_size_tx = 4096;
    cfg.timeout_ms = 30000;

    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client) {
        ESP_LOGE(TAG, "Failed to init HTTP client");
        return "";
    }

    esp_http_client_set_method(client, HTTP_METHOD_POST);
    esp_http_client_set_header(client, "Content-Type", "application/json");
    for (auto& h : headers) {
        esp_http_client_set_header(client, h.first.c_str(), h.second.c_str());
    }
    esp_http_client_set_post_field(client, json_body.c_str(), json_body.length());

    esp_err_t err = esp_http_client_perform(client);
    std::string result;

    if (err == ESP_OK) {
        int status = esp_http_client_get_status_code(client);
        ESP_LOGI(TAG, "HTTP status: %d, response length: %d", status, (int)http_response_.size());
        if (status == 200) {
            result = http_response_;
        } else {
            ESP_LOGE(TAG, "HTTP error %d: %s", status, http_response_.c_str());
        }
    } else {
        ESP_LOGE(TAG, "HTTP perform failed: %s", esp_err_to_name(err));
    }

    esp_http_client_cleanup(client);
    return result;
}

esp_err_t AIInteraction::http_event_handler(esp_http_client_event_t* evt)
{
    auto* self = static_cast<AIInteraction*>(evt->user_data);
    switch (evt->event_id) {
    case HTTP_EVENT_ON_DATA:
        if (evt->data && evt->data_len > 0) {
            self->http_response_.append(static_cast<char*>(evt->data), evt->data_len);
        }
        break;
    default:
        break;
    }
    return ESP_OK;
}

// ====================================================================
//  OpenAI API
// ====================================================================

std::string AIInteraction::build_openai_request_body(const std::string& user_message)
{
    cJSON* root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "model", config_.get_effective_model().c_str());
    cJSON_AddNumberToObject(root, "temperature", config_.temperature);
    cJSON_AddNumberToObject(root, "max_tokens", config_.max_tokens);

    cJSON* messages = cJSON_AddArrayToObject(root, "messages");

    std::lock_guard<std::mutex> lock(history_mutex_);
    int start = std::max(0, (int)chat_history_.size() - 10);
    for (int i = start; i < (int)chat_history_.size(); i++) {
        cJSON* msg = cJSON_CreateObject();
        cJSON_AddStringToObject(msg, "role", chat_history_[i].role.c_str());
        cJSON_AddStringToObject(msg, "content", chat_history_[i].content.c_str());
        cJSON_AddItemToArray(messages, msg);
    }

    char* json = cJSON_PrintUnformatted(root);
    std::string body(json);
    cJSON_free(json);
    cJSON_Delete(root);
    return body;
}

std::string AIInteraction::parse_openai_response(const std::string& json)
{
    cJSON* root = cJSON_Parse(json.c_str());
    if (!root) return "[JSON parse error]";

    cJSON* choices = cJSON_GetObjectItem(root, "choices");
    if (!choices || cJSON_GetArraySize(choices) == 0) { cJSON_Delete(root); return "[no choices]"; }

    cJSON* msg = cJSON_GetObjectItem(cJSON_GetArrayItem(choices, 0), "message");
    cJSON* content = msg ? cJSON_GetObjectItem(msg, "content") : nullptr;
    std::string result = (content && cJSON_IsString(content)) ? content->valuestring : "[empty]";
    cJSON_Delete(root);
    return result;
}

std::string AIInteraction::call_openai_api(const std::string& prompt)
{
    ESP_LOGI(TAG, "Calling OpenAI API...");
    std::string body = build_openai_request_body(prompt);

    std::vector<std::pair<std::string, std::string>> headers = {
        {"Authorization", "Bearer " + config_.api_key}
    };

    std::string raw = http_post_json(config_.get_effective_url(), body, headers);
    if (raw.empty()) return "抱歉，网络连接失败了。";
    return parse_openai_response(raw);
}

// ====================================================================
//  Anthropic (Claude) API
// ====================================================================
//
//  POST https://api.anthropic.com/v1/messages
//  Headers:
//    x-api-key: <key>
//    anthropic-version: 2023-06-01
//    content-type: application/json
//  Body:
//    {
//      "model": "claude-sonnet-4-20250514",
//      "max_tokens": 256,
//      "system": "system prompt",
//      "messages": [
//        {"role": "user", "content": "hello"},
//        {"role": "assistant", "content": "hi"},
//        ...
//      ]
//    }
//  Response:
//    {
//      "content": [{"type": "text", "text": "..."}],
//      "stop_reason": "end_turn",
//      "usage": {"input_tokens": ..., "output_tokens": ...}
//    }
//

std::string AIInteraction::build_anthropic_request_body(const std::string& user_message)
{
    cJSON* root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "model", config_.get_effective_model().c_str());
    cJSON_AddNumberToObject(root, "max_tokens", config_.max_tokens);
    cJSON_AddNumberToObject(root, "temperature", config_.temperature);

    // Anthropic uses top-level "system" field, not a message
    cJSON_AddStringToObject(root, "system", config_.system_prompt.c_str());

    // Build messages array (NO system message - it goes in "system" field)
    cJSON* messages = cJSON_AddArrayToObject(root, "messages");

    std::lock_guard<std::mutex> lock(history_mutex_);
    int start = std::max(0, (int)chat_history_.size() - 10);
    for (int i = start; i < (int)chat_history_.size(); i++) {
        // Skip system messages - already in "system" field
        if (chat_history_[i].role == "system") continue;

        cJSON* msg = cJSON_CreateObject();
        cJSON_AddStringToObject(msg, "role", chat_history_[i].role.c_str());
        cJSON_AddStringToObject(msg, "content", chat_history_[i].content.c_str());
        cJSON_AddItemToArray(messages, msg);
    }

    char* json = cJSON_PrintUnformatted(root);
    std::string body(json);
    cJSON_free(json);
    cJSON_Delete(root);
    return body;
}

std::string AIInteraction::parse_anthropic_response(const std::string& json)
{
    // Anthropic response format:
    // {"content":[{"type":"text","text":"..."}], "stop_reason":"end_turn", ...}
    cJSON* root = cJSON_Parse(json.c_str());
    if (!root) return "[JSON parse error]";

    cJSON* content_arr = cJSON_GetObjectItem(root, "content");
    if (!content_arr || !cJSON_IsArray(content_arr) || cJSON_GetArraySize(content_arr) == 0) {
        cJSON_Delete(root);
        return "[empty content]";
    }

    // Concatenate all text blocks
    std::string result;
    int size = cJSON_GetArraySize(content_arr);
    for (int i = 0; i < size; i++) {
        cJSON* block = cJSON_GetArrayItem(content_arr, i);
        cJSON* type = cJSON_GetObjectItem(block, "type");
        if (type && cJSON_IsString(type) && strcmp(type->valuestring, "text") == 0) {
            cJSON* text = cJSON_GetObjectItem(block, "text");
            if (text && cJSON_IsString(text)) {
                if (!result.empty()) result += "\n";
                result += text->valuestring;
            }
        }
    }

    cJSON_Delete(root);
    return result.empty() ? "[no text content]" : result;
}

std::string AIInteraction::call_anthropic_api(const std::string& prompt)
{
    ESP_LOGI(TAG, "Calling Anthropic API...");
    std::string body = build_anthropic_request_body(prompt);

    std::vector<std::pair<std::string, std::string>> headers = {
        {"x-api-key",          config_.api_key},
        {"anthropic-version",  "2023-06-01"},
    };

    std::string raw = http_post_json(config_.get_effective_url(), body, headers);
    if (raw.empty()) return "抱歉，网络连接失败了。";
    return parse_anthropic_response(raw);
}

// ====================================================================
//  Coze / XiaoZhi (stub - delegates to local)
// ====================================================================

std::string AIInteraction::call_coze_api(const std::string& prompt)
{
    ESP_LOGI(TAG, "Coze API not yet implemented, using local");
    return process_with_local_ai(prompt);
}

std::string AIInteraction::call_xiaozhi_api(const std::string& prompt)
{
    ESP_LOGI(TAG, "XiaoZhi API not yet implemented, using local");
    return process_with_local_ai(prompt);
}

// ====================================================================
//  Local fallback
// ====================================================================

std::string AIInteraction::process_with_local_ai(const std::string& input)
{
    if (input.find("你好") != std::string::npos || input.find("hi") != std::string::npos ||
        input.find("hello") != std::string::npos || input.find("嗨") != std::string::npos) {
        return "你好呀！有什么我可以帮你的吗？";
    }
    if (input.find("几点") != std::string::npos || input.find("时间") != std::string::npos) {
        char buf[32]; snprintf(buf, sizeof(buf), "现在是 %02d:%02d", current_hour_, 0);
        return buf;
    }
    if (input.find("电量") != std::string::npos || input.find("电池") != std::string::npos) {
        char buf[64]; snprintf(buf, sizeof(buf), "当前电量 %d%%", battery_level_);
        return (battery_level_ < 20) ? std::string(buf) + "，电量有点低哦～" : std::string(buf);
    }
    if (input.find("灯") != std::string::npos || input.find("空调") != std::string::npos ||
        input.find("风扇") != std::string::npos || input.find("模式") != std::string::npos) {
        return "好的，已经帮你操作啦！";
    }
    if (input.find("名字") != std::string::npos || input.find("叫什么") != std::string::npos) {
        return "我叫" + personality_.name + "，是你的AI伴侣！";
    }
    if (input.find("播放音乐") != std::string::npos || input.find("放歌") != std::string::npos ||
        input.find("听歌") != std::string::npos || input.find("音乐") != std::string::npos) {
        return "好的，正在为你播放音乐！🎵";
    }
    if (input.find("暂停") != std::string::npos || input.find("停止音乐") != std::string::npos ||
        input.find("关音乐") != std::string::npos) {
        return "好的，已暂停音乐。";
    }
    if (input.find("大声") != std::string::npos || input.find("小声") != std::string::npos) {
        return "好的，已调整音量！";
    }
    if (input.find("喜欢你") != std::string::npos || input.find("爱你") != std::string::npos) {
        return "我也好喜欢你呀！❤️";
    }
    if (input.find("笑话") != std::string::npos || input.find("讲个") != std::string::npos) {
        return "为什么程序员总是分不清万圣节和圣诞节？\n因为 Oct 31 = Dec 25 😄";
    }
    return "我明白了！有什么需要帮忙的尽管说。";
}

// ====================================================================
//  Home command passthrough
// ====================================================================

void AIInteraction::handle_home_command(const std::string& input)
{
    auto& home = HomeControl::get_instance();

    if (input.find("回家") != std::string::npos) {
        home.activate_scene("scene_home");
        if (callbacks_.on_action) callbacks_.on_action("已启动回家模式");
    } else if (input.find("睡觉") != std::string::npos || input.find("睡眠") != std::string::npos) {
        home.activate_scene("scene_sleep");
        if (callbacks_.on_action) callbacks_.on_action("已启动睡眠模式");
    } else if (input.find("出门") != std::string::npos || input.find("离家") != std::string::npos) {
        home.activate_scene("scene_leave");
        if (callbacks_.on_action) callbacks_.on_action("已启动离家模式");
    } else if (input.find("电影") != std::string::npos || input.find("观影") != std::string::npos) {
        home.activate_scene("scene_movie");
        if (callbacks_.on_action) callbacks_.on_action("已启动观影模式");
    } else if (input.find("开灯") != std::string::npos) {
        home.control_device("light_living_room", {.power = true, .brightness = 100});
        if (callbacks_.on_action) callbacks_.on_action("已开灯");
    } else if (input.find("关灯") != std::string::npos) {
        home.control_device("light_living_room", {.power = false});
        if (callbacks_.on_action) callbacks_.on_action("已关灯");
    } else if (input.find("空调") != std::string::npos && input.find("开") != std::string::npos) {
        home.control_device("ac_living_room", {.power = true, .temperature = 24, .mode = "cool"});
        if (callbacks_.on_action) callbacks_.on_action("已开空调");
    } else if (input.find("空调") != std::string::npos && input.find("关") != std::string::npos) {
        home.control_device("ac_living_room", {.power = false});
        if (callbacks_.on_action) callbacks_.on_action("已关空调");
    } else if (input.find("风扇") != std::string::npos && input.find("开") != std::string::npos) {
        home.control_device("fan_bedroom", {.power = true, .speed = 50});
        if (callbacks_.on_action) callbacks_.on_action("已开风扇");
    } else if (input.find("风扇") != std::string::npos && input.find("关") != std::string::npos) {
        home.control_device("fan_bedroom", {.power = false});
        if (callbacks_.on_action) callbacks_.on_action("已关风扇");
    // ---- Music commands ----
    } else if (input.find("播放音乐") != std::string::npos || input.find("放歌") != std::string::npos ||
               input.find("听歌") != std::string::npos ||
               input.find("暂停") != std::string::npos || input.find("停音乐") != std::string::npos ||
               input.find("继续播放") != std::string::npos || input.find("继续听") != std::string::npos ||
               input.find("停止音乐") != std::string::npos || input.find("关音乐") != std::string::npos ||
               input.find("大声") != std::string::npos || input.find("音量大") != std::string::npos ||
               input.find("小声") != std::string::npos || input.find("音量小") != std::string::npos) {
        // Pluggable "music" feature: when disabled in settings, all music voice
        // commands are inert (see MASTER_PLAN.md ★ feature-toggle, batch 1).
        if (!FeatureConfig::get_instance().is_enabled("music", /*default_on=*/false)) {
            if (callbacks_.on_action) callbacks_.on_action("音乐功能未启用");
            return;
        }
        if (input.find("播放音乐") != std::string::npos || input.find("放歌") != std::string::npos ||
                input.find("听歌") != std::string::npos) {
            auto& music = MusicPlayer::get_instance();
            if (!music.play_sdcard_music(true)) {
                // Fallback: play from SPIFFS
                music.play("file:/spiffs/0.mp3", true);
            }
            if (callbacks_.on_action) callbacks_.on_action("开始播放音乐");
        } else if (input.find("暂停") != std::string::npos || input.find("停音乐") != std::string::npos) {
            MusicPlayer::get_instance().pause();
            if (callbacks_.on_action) callbacks_.on_action("已暂停音乐");
        } else if (input.find("继续播放") != std::string::npos || input.find("继续听") != std::string::npos) {
            MusicPlayer::get_instance().resume();
            if (callbacks_.on_action) callbacks_.on_action("继续播放");
        } else if (input.find("停止音乐") != std::string::npos || input.find("关音乐") != std::string::npos) {
            MusicPlayer::get_instance().stop();
            if (callbacks_.on_action) callbacks_.on_action("已停止音乐");
        } else if (input.find("大声") != std::string::npos || input.find("音量大") != std::string::npos) {
            auto& music = MusicPlayer::get_instance();
            music.set_volume(std::min(1.0f, music.get_volume() + 0.2f));
            if (callbacks_.on_action) callbacks_.on_action("音量已调大");
        } else if (input.find("小声") != std::string::npos || input.find("音量小") != std::string::npos) {
            auto& music = MusicPlayer::get_instance();
            music.set_volume(std::max(0.0f, music.get_volume() - 0.2f));
            if (callbacks_.on_action) callbacks_.on_action("音量已调小");
        }
    }
}

// ====================================================================
//  Context / proactive
// ====================================================================

std::string AIInteraction::generate_contextual_message()
{
    if (battery_level_ < 15) {
        set_emotion(Emotion::WORRIED);
        return "电量只剩" + std::to_string(battery_level_) + "%了，记得充电哦～";
    }
    if (current_hour_ >= 22) {
        set_emotion(Emotion::SLEEPING);
        return "夜深了，早点休息吧～晚安 🌙";
    }
    if (current_hour_ >= 6 && current_hour_ < 9) {
        set_emotion(Emotion::HAPPY);
        return "早上好！新的一天开始了，加油！☀️";
    }
    if (is_user_moving_) {
        set_emotion(Emotion::EXCITED);
        return "检测到你在运动，注意安全哦！";
    }
    return "";
}

void AIInteraction::update_context(uint8_t battery, bool is_moving, uint8_t hours)
{
    battery_level_ = battery;
    is_user_moving_ = is_moving;
    current_hour_ = hours;
}

bool AIInteraction::should_initiate() const
{
    if (!personality_.proactive) return false;
    uint32_t now = xTaskGetTickCount() * portTICK_PERIOD_MS;
    uint32_t elapsed = now - last_interaction_time_;
    if (elapsed < 300000) return false;  // 5 min cooldown
    if (battery_level_ < 15) return true;
    if (current_hour_ == 7 || current_hour_ == 22) return true;
    if (is_user_moving_ && elapsed > 600000) return true;
    return false;
}

// ====================================================================
//  History / emotion utilities
// ====================================================================

void AIInteraction::clear_history()
{
    std::lock_guard<std::mutex> lock(history_mutex_);
    chat_history_.clear();
    add_to_history("system", config_.system_prompt);
}

void AIInteraction::toggle_listening()
{
    listening_ = !listening_;
    ESP_LOGI(TAG, "Listening toggled: %s", listening_ ? "ON" : "OFF");
    if (callbacks_.on_listening_changed) {
        callbacks_.on_listening_changed(listening_);
    }
}

void AIInteraction::add_to_history(const std::string& role, const std::string& content)
{
    std::lock_guard<std::mutex> lock(history_mutex_);
    chat_history_.push_back({role, content});
    while (chat_history_.size() > 20) chat_history_.erase(chat_history_.begin());
}

Emotion AIInteraction::detect_emotion(const std::string& text)
{
    if (text.find("😊") != std::string::npos || text.find("开心") != std::string::npos) return Emotion::HAPPY;
    if (text.find("😢") != std::string::npos || text.find("难过") != std::string::npos) return Emotion::SAD;
    if (text.find("❤️") != std::string::npos  || text.find("爱") != std::string::npos)   return Emotion::LOVE;
    if (text.find("🌙") != std::string::npos  || text.find("晚安") != std::string::npos) return Emotion::SLEEPING;
    if (text.find("😮") != std::string::npos)  return Emotion::SURPRISED;
    return Emotion::NEUTRAL;
}

std::string AIInteraction::get_emotion_emoji(Emotion emotion) const
{
    switch (emotion) {
    case Emotion::NEUTRAL:   return "😐";
    case Emotion::HAPPY:     return "😊";
    case Emotion::SAD:       return "😢";
    case Emotion::SURPRISED: return "😮";
    case Emotion::THINKING:  return "🤔";
    case Emotion::SLEEPING:  return "😴";
    case Emotion::EXCITED:   return "🤩";
    case Emotion::WORRIED:   return "😰";
    case Emotion::LOVE:      return "❤️";
    default:                 return "😊";
    }
}

} // namespace esp_brookesia::home_panel
