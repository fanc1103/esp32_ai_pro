# AI Companion + Home Panel

## Overview

This example combines an AI companion with a smart home control panel, running on the ESP32-S3-Touch-LCD-1.85B development board. It features:

- **AI Voice Interaction**: Chat with AI companion using voice or text
- **Smart Home Control**: Control lights, AC, fans, and scenes
- **Emotion Display**: AI shows emotions through expressions
- **Sensor Integration**: IMU for gestures, RTC for time, battery monitoring
- **Watch Face**: Time display with step counter and notifications

## Hardware Requirements

- ESP32-S3-Touch-LCD-1.85B (Waveshare)
  - ESP32-S3R8 (8MB PSRAM, 16MB Flash)
  - 1.85" LCD (360×360, ST77916)
  - Touch (CST816S)
  - Audio (ES8311/ES7210)
  - IMU (QMI8658)
  - RTC (PCF85063)
  - Battery gauge (BQ27220)

## Features

### 1. AI Companion
- Voice/text conversation
- Emotion expressions (happy, sad, thinking, etc.)
- Context-aware responses
- Proactive messages based on:
  - Time of day
  - Battery level
  - User activity
  - Home status

### 2. Smart Home Control
- **Supported Devices**:
  - Lights (brightness control)
  - AC (temperature, mode)
  - Fans (speed control)
- **Scenes**:
  - 回家模式 (Home): Turn on lights, AC
  - 睡眠模式 (Sleep): Dim lights, adjust AC
  - 离家模式 (Leave): Turn off everything
  - 观影模式 (Movie): Dim lights
- **Voice Commands**:
  - "开灯" / "关灯" - Turn on/off lights
  - "开空调" / "关空调" - Turn on/off AC
  - "回家模式" - Activate home scene
  - "睡觉" - Activate sleep scene

### 3. Sensor Features
- **IMU (QMI8658)**:
  - Step counting
  - Wrist raise detection
  - Movement detection
  - Gesture recognition
- **RTC (PCF85063)**:
  - Accurate timekeeping
  - Alarm function
  - Battery backup
- **Battery (BQ27220)**:
  - Percentage monitoring
  - Voltage/current reading
  - Low battery warnings
  - Health status

### 4. UI Pages
- **Watch Face**: Time, date, battery, steps
- **Home Control**: Device grid, scene buttons
- **AI Chat**: Conversation interface
- **Status**: System information

### 5. Interactions
- **Swipe Left/Right**: Switch pages
- **Tap**: Select/activate
- **Voice Button**: Start voice input
- **Wrist Raise**: Wake up screen

## Building

### Prerequisites

1. ESP-IDF v5.3 or later
2. ESP-Brookesia components

### Build Commands

```bash
# Set target
idf.py set-target esp32s3

# Build
idf.py build

# Flash
idf.py -p /dev/ttyUSB0 flash monitor
```

## Project Structure

```
ai_companion_home_panel/
├── CMakeLists.txt
├── sdkconfig.defaults
├── partitions_16m.csv
├── README.md
└── main/
    ├── CMakeLists.txt
    ├── idf_component.yml
    ├── main.cpp                    # Main application
    └── modules/
        ├── sensor_manager.hpp/cpp  # Sensor management
        ├── home_control.hpp/cpp    # Smart home control
        ├── ai_interaction.hpp/cpp  # AI interaction
        └── ui_manager.hpp/cpp      # UI management
```

## Module Architecture

```
┌─────────────────────────────────────────────────────────┐
│                      main.cpp                           │
│  (Initialize all modules, handle callbacks)             │
└─────────────────────────────────────────────────────────┘
                         │
         ┌───────────────┼───────────────┐
         │               │               │
         ▼               ▼               ▼
┌─────────────┐  ┌─────────────┐  ┌─────────────┐
│   Sensor    │  │    Home     │  │     AI      │
│   Manager   │  │   Control   │  │ Interaction │
└─────────────┘  └─────────────┘  └─────────────┘
         │               │               │
         └───────────────┼───────────────┘
                         │
                         ▼
                 ┌─────────────┐
                 │     UI      │
                 │   Manager   │
                 └─────────────┘
```

## API Reference

### SensorManager
```cpp
// Get instance
auto& sensor = SensorManager::get_instance();

// Initialize
sensor.init();
sensor.start();

// Get data
const SensorData& data = sensor.get_data();
// data.battery_percentage
// data.step_count
// data.hours, data.minutes, data.seconds
// data.is_moving, data.is_wrist_raised

// Set alarm
sensor.set_alarm(7, 0);  // 7:00 AM
```

### HomeControl
```cpp
// Get instance
auto& home = HomeControl::get_instance();

// Initialize
home.init();

// Control devices
home.toggle_device("light_living_room");
home.control_device("ac_living_room", {.power = true, .temperature = 24});

// Activate scenes
home.activate_scene("scene_home");

// Voice command
home.process_voice_command("开灯");
```

### AIInteraction
```cpp
// Get instance
auto& ai = AIInteraction::get_instance();

// Initialize
AIPersonality personality;
personality.name = "小智";
ai.init(personality);
ai.start();

// Process input
ai.process_input("你好");

// Get emotion
Emotion emotion = ai.get_emotion();
```

### UIManager
```cpp
// Get instance
auto& ui = UIManager::get_instance();

// Initialize
ui.init();
ui.start();

// Switch pages
ui.switch_page(UIPage::HOME_CONTROL);

// Show notification
ui.show_notification("消息内容", 3000);

// Update display
ui.update_watch_face(sensor_data);
ui.update_ai_chat("消息", false);
```

## Voice Commands

| Command | Action |
|---------|--------|
| 你好/嗨 | Greet AI |
| 开灯 | Turn on lights |
| 关灯 | Turn off lights |
| 开空调 | Turn on AC |
| 关空调 | Turn off AC |
| 回家模式 | Activate home scene |
| 睡觉/睡眠模式 | Activate sleep scene |
| 出门/离家模式 | Activate leave scene |
| 电影/观影模式 | Activate movie scene |
| 几点/时间 | Query time |
| 电量/电池 | Query battery |

## Customization

### Adding New Devices

Edit `home_control.cpp`:

```cpp
add_device({
    .id = "light_kitchen",
    .name = "厨房灯",
    .room = "厨房",
    .type = DeviceType::LIGHT,
    .state = {.power = false, .brightness = 100},
    .online = true
});
```

### Adding New Scenes

Edit `home_control.cpp`:

```cpp
add_scene({
    .id = "scene_party",
    .name = "派对模式",
    .icon = "party",
    .device_states = {
        {"light_living_room", {.power = true, .brightness = 100}},
        {"light_bedroom", {.power = true, .brightness = 100}}
    }
});
```

### Changing AI Personality

Edit `main.cpp`:

```cpp
AIPersonality personality;
personality.name = "小助手";
personality.greeting = "嗨！我是你的智能助手！";
personality.proactive = true;
ai.init(personality);
```

## Future Enhancements

1. **LVGL Integration**: Full graphical UI with animations
2. **Voice Recognition**: Real speech-to-text
3. **Cloud Connectivity**: MQTT for remote control
4. **OTA Updates**: Over-the-air firmware updates
5. **BLE Provisioning**: Bluetooth setup
6. **More Devices**: Sensors, cameras, locks
7. **AI Improvements**: Better NLP, context memory
8. **Health Features**: Sleep tracking, heart rate

## Troubleshooting

### No Display
- Check SPI connections in `board_peripherals.yaml`
- Verify LCD driver is initialized

### No Touch Response
- Check I2C connections
- Verify touch interrupt GPIO

### Audio Issues
- Check I2S pin configuration
- Verify codec initialization

### Sensor Not Working
- Check I2C address conflicts
- Verify power supply

## License

Apache-2.0

## Support

For issues and questions:
- ESP-Brookesia GitHub: https://github.com/espressif/esp-brookesia
- ESP32 Forum: https://esp32.com
