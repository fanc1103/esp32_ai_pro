/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "home_control.hpp"
#include <algorithm>
#include <sstream>

static const char* TAG = "HomeCtrl";

namespace esp_brookesia::home_panel {

bool HomeControl::init()
{
    ESP_LOGI(TAG, "Initializing home control");

    // Add default rooms and devices for demo
    // In real implementation, these would be loaded from NVS or received from cloud

    // Living room
    add_device({
        .id = "light_living_room",
        .name = "客厅灯",
        .room = "客厅",
        .type = DeviceType::LIGHT,
        .state = {.power = false, .brightness = 100},
        .online = true
    });

    add_device({
        .id = "ac_living_room",
        .name = "空调",
        .room = "客厅",
        .type = DeviceType::THERMOSTAT,
        .state = {.power = false, .temperature = 24, .mode = "cool"},
        .online = true
    });

    // Bedroom
    add_device({
        .id = "light_bedroom",
        .name = "卧室灯",
        .room = "卧室",
        .type = DeviceType::LIGHT,
        .state = {.power = false, .brightness = 80},
        .online = true
    });

    add_device({
        .id = "fan_bedroom",
        .name = "风扇",
        .room = "卧室",
        .type = DeviceType::FAN,
        .state = {.power = false, .speed = 50},
        .online = true
    });

    // Study
    add_device({
        .id = "light_study",
        .name = "书房灯",
        .room = "书房",
        .type = DeviceType::LIGHT,
        .state = {.power = false, .brightness = 100},
        .online = true
    });

    // Default scenes
    add_scene({
        .id = "scene_home",
        .name = "回家模式",
        .icon = "home",
        .device_states = {
            {"light_living_room", {.power = true, .brightness = 100}},
            {"ac_living_room", {.power = true, .temperature = 24, .mode = "cool"}}
        }
    });

    add_scene({
        .id = "scene_sleep",
        .name = "睡眠模式",
        .icon = "moon",
        .device_states = {
            {"light_living_room", {.power = false}},
            {"light_bedroom", {.power = false}},
            {"ac_living_room", {.power = true, .temperature = 26, .mode = "sleep"}},
            {"fan_bedroom", {.power = true, .speed = 30}}
        }
    });

    add_scene({
        .id = "scene_leave",
        .name = "离家模式",
        .icon = "exit",
        .device_states = {
            {"light_living_room", {.power = false}},
            {"light_bedroom", {.power = false}},
            {"light_study", {.power = false}},
            {"ac_living_room", {.power = false}},
            {"fan_bedroom", {.power = false}}
        }
    });

    add_scene({
        .id = "scene_movie",
        .name = "观影模式",
        .icon = "movie",
        .device_states = {
            {"light_living_room", {.power = true, .brightness = 20}},
            {"ac_living_room", {.power = true, .temperature = 24}}
        }
    });

    ESP_LOGI(TAG, "Home control initialized with %d devices, %d scenes", devices_.size(), scenes_.size());
    return true;
}

bool HomeControl::add_device(const SmartDevice& device)
{
    // Check if device already exists
    auto it = std::find_if(devices_.begin(), devices_.end(),
        [&device](const SmartDevice& d) { return d.id == device.id; });

    if (it != devices_.end()) {
        ESP_LOGW(TAG, "Device %s already exists", device.id.c_str());
        return false;
    }

    devices_.push_back(device);
    ESP_LOGI(TAG, "Added device: %s (%s)", device.name.c_str(), device.id.c_str());
    return true;
}

bool HomeControl::remove_device(const std::string& id)
{
    auto it = std::remove_if(devices_.begin(), devices_.end(),
        [&id](const SmartDevice& d) { return d.id == id; });

    if (it == devices_.end()) {
        ESP_LOGW(TAG, "Device %s not found", id.c_str());
        return false;
    }

    devices_.erase(it, devices_.end());
    ESP_LOGI(TAG, "Removed device: %s", id.c_str());
    return true;
}

SmartDevice* HomeControl::get_device(const std::string& id)
{
    auto it = std::find_if(devices_.begin(), devices_.end(),
        [&id](const SmartDevice& d) { return d.id == id; });

    return (it != devices_.end()) ? &(*it) : nullptr;
}

std::vector<SmartDevice*> HomeControl::get_devices_by_room(const std::string& room)
{
    std::vector<SmartDevice*> result;
    for (auto& device : devices_) {
        if (device.room == room) {
            result.push_back(&device);
        }
    }
    return result;
}

bool HomeControl::control_device(const std::string& id, const DeviceState& state)
{
    SmartDevice* device = get_device(id);
    if (!device) {
        ESP_LOGW(TAG, "Device %s not found", id.c_str());
        return false;
    }

    if (!device->online) {
        ESP_LOGW(TAG, "Device %s is offline", id.c_str());
        if (callbacks_.on_notification) {
            callbacks_.on_notification(device->name + " 设备离线");
        }
        return false;
    }

    // Update state
    device->state = state;

    // Send command to device
    if (send_device_command(*device, state)) {
        ESP_LOGI(TAG, "Controlled device %s: power=%d", device->name.c_str(), state.power);
        if (callbacks_.on_device_changed) {
            callbacks_.on_device_changed(*device);
        }
        return true;
    }

    return false;
}

bool HomeControl::toggle_device(const std::string& id)
{
    SmartDevice* device = get_device(id);
    if (!device) return false;

    DeviceState new_state = device->state;
    new_state.power = !new_state.power;
    return control_device(id, new_state);
}

bool HomeControl::add_scene(const Scene& scene)
{
    // Check if scene already exists
    auto it = std::find_if(scenes_.begin(), scenes_.end(),
        [&scene](const Scene& s) { return s.id == scene.id; });

    if (it != scenes_.end()) {
        ESP_LOGW(TAG, "Scene %s already exists", scene.id.c_str());
        return false;
    }

    scenes_.push_back(scene);
    ESP_LOGI(TAG, "Added scene: %s (%s)", scene.name.c_str(), scene.id.c_str());
    return true;
}

bool HomeControl::activate_scene(const std::string& id)
{
    auto it = std::find_if(scenes_.begin(), scenes_.end(),
        [&id](const Scene& s) { return s.id == id; });

    if (it == scenes_.end()) {
        ESP_LOGW(TAG, "Scene %s not found", id.c_str());
        return false;
    }

    const Scene& scene = *it;
    ESP_LOGI(TAG, "Activating scene: %s", scene.name.c_str());

    // Apply device states
    for (const auto& [device_id, state] : scene.device_states) {
        control_device(device_id, state);
    }

    if (callbacks_.on_scene_activated) {
        callbacks_.on_scene_activated(scene.name);
    }

    return true;
}

bool HomeControl::process_voice_command(const std::string& command)
{
    ESP_LOGI(TAG, "Processing voice command: %s", command.c_str());

    // Simple keyword matching for demo
    // In real implementation, this would use NLP or send to AI agent

    // Scene commands
    if (command.find("回家") != std::string::npos) {
        return activate_scene("scene_home");
    }
    if (command.find("睡觉") != std::string::npos || command.find("睡眠") != std::string::npos) {
        return activate_scene("scene_sleep");
    }
    if (command.find("出门") != std::string::npos || command.find("离家") != std::string::npos) {
        return activate_scene("scene_leave");
    }
    if (command.find("电影") != std::string::npos || command.find("观影") != std::string::npos) {
        return activate_scene("scene_movie");
    }

    // Device commands
    if (command.find("开灯") != std::string::npos) {
        if (command.find("客厅") != std::string::npos) {
            return control_device("light_living_room", {.power = true, .brightness = 100});
        }
        if (command.find("卧室") != std::string::npos) {
            return control_device("light_bedroom", {.power = true, .brightness = 80});
        }
        if (command.find("书房") != std::string::npos) {
            return control_device("light_study", {.power = true, .brightness = 100});
        }
        // Default: turn on living room light
        return control_device("light_living_room", {.power = true, .brightness = 100});
    }

    if (command.find("关灯") != std::string::npos) {
        if (command.find("客厅") != std::string::npos) {
            return control_device("light_living_room", {.power = false});
        }
        if (command.find("卧室") != std::string::npos) {
            return control_device("light_bedroom", {.power = false});
        }
        if (command.find("书房") != std::string::npos) {
            return control_device("light_study", {.power = false});
        }
        // Default: turn off all lights
        control_device("light_living_room", {.power = false});
        control_device("light_bedroom", {.power = false});
        control_device("light_study", {.power = false});
        return true;
    }

    if (command.find("空调") != std::string::npos) {
        if (command.find("开") != std::string::npos) {
            return control_device("ac_living_room", {.power = true, .temperature = 24, .mode = "cool"});
        }
        if (command.find("关") != std::string::npos) {
            return control_device("ac_living_room", {.power = false});
        }
    }

    if (command.find("风扇") != std::string::npos) {
        if (command.find("开") != std::string::npos) {
            return control_device("fan_bedroom", {.power = true, .speed = 50});
        }
        if (command.find("关") != std::string::npos) {
            return control_device("fan_bedroom", {.power = false});
        }
    }

    ESP_LOGW(TAG, "Command not recognized: %s", command.c_str());
    return false;
}

std::string HomeControl::get_status_summary() const
{
    std::stringstream ss;
    ss << "智能家居状态:\n";

    // Group by room
    std::map<std::string, std::vector<const SmartDevice*>> room_devices;
    for (const auto& device : devices_) {
        room_devices[device.room].push_back(&device);
    }

    for (const auto& [room, devices] : room_devices) {
        ss << "\n" << room << ":\n";
        for (const auto* device : devices) {
            ss << "  " << device->name << ": ";
            if (device->state.power) {
                ss << "开启";
                if (device->type == DeviceType::LIGHT) {
                    ss << " (" << device->state.brightness << "%)";
                } else if (device->type == DeviceType::THERMOSTAT) {
                    ss << " (" << device->state.temperature << "°C)";
                } else if (device->type == DeviceType::FAN) {
                    ss << " (" << device->state.speed << "%)";
                }
            } else {
                ss << "关闭";
            }
            if (!device->online) {
                ss << " [离线]";
            }
            ss << "\n";
        }
    }

    return ss.str();
}

bool HomeControl::send_device_command(const SmartDevice& device, const DeviceState& state)
{
    // In real implementation, this would send commands via:
    // - MQTT to local gateway
    // - HTTP to cloud service
    // - BLE to device
    // - Zigbee/Z-Wave via gateway

    ESP_LOGI(TAG, "Sending command to %s: power=%d", device.id.c_str(), state.power);

    // Simulate success for demo
    return true;
}

std::string HomeControl::device_type_to_string(DeviceType type) const
{
    switch (type) {
    case DeviceType::LIGHT: return "灯";
    case DeviceType::SWITCH: return "开关";
    case DeviceType::FAN: return "风扇";
    case DeviceType::THERMOSTAT: return "温控器";
    case DeviceType::SENSOR: return "传感器";
    case DeviceType::OTHER: return "其他";
    default: return "未知";
    }
}

} // namespace esp_brookesia::home_panel
