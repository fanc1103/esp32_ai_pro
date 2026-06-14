/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include <string>
#include <functional>
#include <memory>
#include <vector>
#include <mutex>
#include "esp_log.h"
#include "esp_http_client.h"

namespace esp_brookesia::home_panel {

/**
 * @brief AI emotion types
 */
enum class Emotion {
    NEUTRAL,
    HAPPY,
    SAD,
    SURPRISED,
    THINKING,
    SLEEPING,
    EXCITED,
    WORRIED,
    LOVE
};

/**
 * @brief AI provider types
 */
enum class AIProvider {
    OPENAI,     // OpenAI / compatible APIs
    ANTHROPIC,  // Anthropic Claude API
    COZE,       // Coze API
    XIAOZHI,    // XiaoZhi API
    LOCAL,      // Local simple responses
};

/**
 * @brief AI configuration
 */
struct AIConfig {
    AIProvider provider = AIProvider::LOCAL;
    std::string api_key;
    std::string model = "gpt-3.5-turbo";
    std::string api_url;  // Auto-set per provider if empty
    std::string system_prompt = "你是一个可爱的AI伴侣，名叫小智。你善于控制智能家居设备，并能与用户进行友好的对话。回答要简洁、友好、有趣。";
    float temperature = 0.7;
    int max_tokens = 256;

    /**
     * @brief Get the effective API URL (auto-fill default if empty)
     */
    std::string get_effective_url() const;

    /**
     * @brief Get the effective model name (auto-fill default if empty)
     */
    std::string get_effective_model() const;
};

/**
 * @brief Chat message
 */
struct ChatMessage {
    std::string role;    // "system", "user", "assistant"
    std::string content;
};

/**
 * @brief AI interaction callbacks
 */
struct AIInteractionCallbacks {
    std::function<void(const std::string&)> on_response;
    std::function<void(Emotion)> on_emotion_changed;
    std::function<void(const std::string&)> on_action;
    std::function<void(bool)> on_listening_changed;
    std::function<void(bool)> on_thinking_changed;
};

/**
 * @brief AI Personality configuration
 */
struct AIPersonality {
    std::string name = "小智";
    std::string avatar = "default";
    std::string greeting = "你好！我是小智，很高兴见到你！";
    std::string language = "zh-CN";
    bool proactive = true;
};

/**
 * @brief AI Interaction Manager with multi-provider LLM support
 */
class AIInteraction {
public:
    static AIInteraction& get_instance() {
        static AIInteraction instance;
        return instance;
    }

    bool init(const AIPersonality& personality = {});
    bool configure(const AIConfig& config);
    bool start();
    void stop();
    void process_input(const std::string& input);
    void get_response(const std::string& query);
    void set_emotion(Emotion emotion);
    Emotion get_emotion() const { return current_emotion_; }
    void set_callbacks(const AIInteractionCallbacks& callbacks) { callbacks_ = callbacks; }
    const AIPersonality& get_personality() const { return personality_; }
    std::string generate_contextual_message();
    void update_context(uint8_t battery, bool is_moving, uint8_t hours);
    bool should_initiate() const;
    bool is_connected() const { return connected_; }
    const std::vector<ChatMessage>& get_chat_history() const { return chat_history_; }
    void clear_history();
    bool is_listening() const { return listening_; }
    void toggle_listening();

private:
    AIInteraction() = default;
    ~AIInteraction();
    AIInteraction(const AIInteraction&) = delete;
    AIInteraction& operator=(const AIInteraction&) = delete;

    // ---- Per-provider HTTP calls ----
    std::string call_openai_api(const std::string& prompt);
    std::string call_anthropic_api(const std::string& prompt);
    std::string call_coze_api(const std::string& prompt);
    std::string call_xiaozhi_api(const std::string& prompt);
    std::string process_with_local_ai(const std::string& input);

    // ---- Per-provider request/response builders ----
    std::string build_openai_request_body(const std::string& user_message);
    std::string build_anthropic_request_body(const std::string& user_message);
    std::string parse_openai_response(const std::string& response_json);
    std::string parse_anthropic_response(const std::string& response_json);

    // ---- Generic HTTP helper ----
    std::string http_post_json(const std::string& url,
                               const std::string& json_body,
                               const std::vector<std::pair<std::string, std::string>>& headers);

    // ---- Utilities ----
    std::string get_emotion_emoji(Emotion emotion) const;
    Emotion detect_emotion(const std::string& text);
    void handle_home_command(const std::string& input);
    void add_to_history(const std::string& role, const std::string& content);

    static esp_err_t http_event_handler(esp_http_client_event_t* evt);

    AIInteractionCallbacks callbacks_;
    AIPersonality personality_;
    AIConfig config_;
    Emotion current_emotion_ = Emotion::NEUTRAL;

    std::vector<ChatMessage> chat_history_;
    std::mutex history_mutex_;

    uint8_t battery_level_ = 100;
    bool is_user_moving_ = false;
    uint8_t current_hour_ = 12;
    uint32_t last_interaction_time_ = 0;
    uint32_t interaction_count_ = 0;

    bool listening_ = false;
    bool processing_ = false;
    bool connected_ = false;

    std::string http_response_;
};

} // namespace esp_brookesia::home_panel
