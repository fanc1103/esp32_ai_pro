/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include <string>
#include <vector>
#include <map>
#include <functional>
#include "esp_log.h"

namespace esp_brookesia::home_panel {

/**
 * @brief Device types
 */
enum class DeviceType {
    LIGHT,
    SWITCH,
    FAN,
    THERMOSTAT,
    SENSOR,
    OTHER
};

/**
 * @brief Device state
 */
struct DeviceState {
    bool power = false;
    int brightness = 100;      // 0-100 for lights
    int temperature = 22;      // For thermostat
    int speed = 0;             // For fans (0-100)
    std::string mode = "auto";
    std::map<std::string, std::string> extra;
};

/**
 * @brief Smart device
 */
struct SmartDevice {
    std::string id;
    std::string name;
    std::string room;
    DeviceType type;
    DeviceState state;
    bool online = false;
};

/**
 * @brief Scene
 */
struct Scene {
    std::string id;
    std::string name;
    std::string icon;
    std::map<std::string, DeviceState> device_states;
};

/**
 * @brief Home control callbacks
 */
struct HomeControlCallbacks {
    std::function<void(const SmartDevice&)> on_device_changed;
    std::function<void(const std::string&)> on_scene_activated;
    std::function<void(const std::string&)> on_notification;
};

/**
 * @brief Home Control Manager
 */
class HomeControl {
public:
    static HomeControl& get_instance() {
        static HomeControl instance;
        return instance;
    }

    /**
     * @brief Initialize home control
     */
    bool init();

    /**
     * @brief Add a device
     */
    bool add_device(const SmartDevice& device);

    /**
     * @brief Remove a device
     */
    bool remove_device(const std::string& id);

    /**
     * @brief Get device by ID
     */
    SmartDevice* get_device(const std::string& id);

    /**
     * @brief Get all devices
     */
    const std::vector<SmartDevice>& get_devices() const { return devices_; }

    /**
     * @brief Get devices by room
     */
    std::vector<SmartDevice*> get_devices_by_room(const std::string& room);

    /**
     * @brief Control device
     */
    bool control_device(const std::string& id, const DeviceState& state);

    /**
     * @brief Toggle device power
     */
    bool toggle_device(const std::string& id);

    /**
     * @brief Add scene
     */
    bool add_scene(const Scene& scene);

    /**
     * @brief Activate scene
     */
    bool activate_scene(const std::string& id);

    /**
     * @brief Get all scenes
     */
    const std::vector<Scene>& get_scenes() const { return scenes_; }

    /**
     * @brief Set callbacks
     */
    void set_callbacks(const HomeControlCallbacks& callbacks) { callbacks_ = callbacks; }

    /**
     * @brief Process voice command
     */
    bool process_voice_command(const std::string& command);

    /**
     * @brief Get status summary
     */
    std::string get_status_summary() const;

private:
    HomeControl() = default;
    ~HomeControl() = default;
    HomeControl(const HomeControl&) = delete;
    HomeControl& operator=(const HomeControl&) = delete;

    bool send_device_command(const SmartDevice& device, const DeviceState& state);
    std::string device_type_to_string(DeviceType type) const;

    HomeControlCallbacks callbacks_;
    std::vector<SmartDevice> devices_;
    std::vector<Scene> scenes_;
};

} // namespace esp_brookesia::home_panel
