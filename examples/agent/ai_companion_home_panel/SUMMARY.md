# AI 伴侣 + 智能家居面板 项目总结

## 项目概述

这是一个基于 ESP32-S3-Touch-LCD-1.85B 开发板的完整应用示例，集成了 AI 伴侣和智能家居控制功能。

## 项目结构

```
ai_companion_home_panel/
├── CMakeLists.txt                      # 项目主 CMake
├── sdkconfig.defaults                  # SDK 配置
├── partitions_16m.csv                  # 分区表
├── README.md                           # 详细文档
└── main/
    ├── CMakeLists.txt                  # 组件 CMake
    ├── idf_component.yml               # 组件依赖
    ├── main.cpp                        # 主程序入口
    └── modules/
        ├── sensor_manager.hpp/cpp      # 传感器管理
        ├── home_control.hpp/cpp        # 智能家居控制
        ├── ai_interaction.hpp/cpp      # AI 交互
        └── ui_manager.hpp/cpp          # UI 管理
```

## 核心模块

### 1. SensorManager (传感器管理)
- **功能**: 管理所有传感器数据采集
- **传感器**: IMU (QMI8658), RTC (PCF85063), Battery (BQ27220)
- **特性**:
  - 步数检测
  - 抬腕检测
  - 运动状态检测
  - 低电量警告
  - 闹钟触发

### 2. HomeControl (智能家居控制)
- **功能**: 管理智能家居设备和场景
- **支持设备**:
  - 灯光 (亮度控制)
  - 空调 (温度、模式)
  - 风扇 (速度控制)
- **预设场景**:
  - 回家模式
  - 睡眠模式
  - 离家模式
  - 观影模式
- **语音命令**: 开灯、关灯、开空调、关空调等

### 3. AIInteraction (AI 交互)
- **功能**: AI 伴侣对话和情感表达
- **特性**:
  - 文本对话
  - 情感表达 (开心、难过、思考等)
  - 上下文感知
  - 主动对话 (基于时间、电量、活动)
  - 智能家居控制集成

### 4. UIManager (UI 管理)
- **功能**: 管理显示界面
- **页面**:
  - 表盘页面 (时间、日期、电量、步数)
  - 智能家居控制页面
  - AI 聊天页面
  - 状态页面
- **交互**:
  - 左右滑动切换页面
  - 点击选择
  - 通知显示

## 功能特性

### AI 伴侣功能
| 功能 | 说明 |
|------|------|
| 对话 | 支持中文对话，情感化回复 |
| 情感 | 9种情感状态：中性、开心、难过、惊讶、思考、睡眠、兴奋、担心、爱 |
| 主动交互 | 基于时间、电量、活动状态主动发起对话 |
| 智能家居控制 | 通过语音命令控制家居设备 |

### 智能家居功能
| 功能 | 说明 |
|------|------|
| 设备控制 | 灯光、空调、风扇等 |
| 场景模式 | 回家、睡眠、离家、观影 |
| 语音命令 | 自然语言控制 |
| 状态监控 | 实时设备状态 |

### 传感器功能
| 功能 | 说明 |
|------|------|
| 计步 | 基于 IMU 的步伐检测 |
| 抬腕亮屏 | 检测抬腕动作唤醒屏幕 |
| 时间显示 | RTC 精准时间 |
| 电量监控 | 实时电量、低电量警告 |
| 闹钟 | 可设置闹钟提醒 |

### UI 功能
| 功能 | 说明 |
|------|------|
| 表盘 | 时间、日期、电量、步数显示 |
| 设备控制 | 设备列表、开关控制 |
| AI 聊天 | 对话界面 |
| 通知 | 弹窗通知 |

## 技术架构

```
┌─────────────────────────────────────────────────────────┐
│                      main.cpp                           │
│  (初始化模块、处理回调、主循环)                            │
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

## 编译和运行

### 前置条件
1. ESP-IDF v5.3+
2. ESP32-S3-Touch-LCD-1.85B 开发板

### 编译命令
```bash
cd /home/fanc/Downloads/esp-brookesia-master/esp-brookesia-master/examples/agent/ai_companion_home_panel

idf.py set-target esp32s3
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor
```

## 扩展方向

### 1. 短期扩展 (1-2周)
- [ ] 集成 LVGL 图形库
- [ ] 实现完整 UI 界面
- [ ] 添加更多设备类型
- [ ] 优化步数检测算法

### 2. 中期扩展 (2-4周)
- [ ] 集成语音识别 (ASR)
- [ ] 集成语音合成 (TTS)
- [ ] 连接真实智能家居平台 (MQTT)
- [ ] 添加 BLE 配网功能

### 3. 长期扩展 (1-2月)
- [ ] 集成 OpenAI/Coze API
- [ ] 添加 OTA 升级功能
- [ ] 实现健康监测功能
- [ ] 添加摄像头支持

## 代码统计

| 文件 | 行数 | 说明 |
|------|------|------|
| main.cpp | ~374 | 主程序 |
| sensor_manager.hpp | ~90 | 传感器头文件 |
| sensor_manager.cpp | ~200 | 传感器实现 |
| home_control.hpp | ~100 | 家居控制头文件 |
| home_control.cpp | ~350 | 家居控制实现 |
| ai_interaction.hpp | ~90 | AI 交互头文件 |
| ai_interaction.cpp | ~320 | AI 交互实现 |
| ui_manager.hpp | ~90 | UI 管理头文件 |
| ui_manager.cpp | ~280 | UI 管理实现 |
| **总计** | **~1894** | |

## 关键 API

### 传感器数据
```cpp
auto& sensor = SensorManager::get_instance();
const SensorData& data = sensor.get_data();
// data.battery_percentage, data.step_count, data.hours, etc.
```

### 智能家居控制
```cpp
auto& home = HomeControl::get_instance();
home.toggle_device("light_living_room");
home.activate_scene("scene_home");
home.process_voice_command("开灯");
```

### AI 交互
```cpp
auto& ai = AIInteraction::get_instance();
ai.process_input("你好");
Emotion emotion = ai.get_emotion();
```

### UI 控制
```cpp
auto& ui = UIManager::get_instance();
ui.switch_page(UIPage::HOME_CONTROL);
ui.show_notification("消息", 3000);
ui.show_emotion(Emotion::HAPPY);
```

## 总结

这个项目展示了如何在 ESP32 嵌入式平台上实现一个完整的 AI 伴侣 + 智能家居面板应用。通过模块化设计，各个功能模块可以独立开发和测试，也可以灵活组合使用。

项目充分利用了 ESP-Brookesia 框架提供的硬件抽象层、服务管理层和 AI 代理框架，大大简化了开发复杂度。同时，通过自定义的传感器管理、家居控制和 AI 交互模块，实现了丰富的应用功能。

**下一步建议**：
1. 先编译运行基础框架
2. 验证传感器数据采集
3. 逐步集成 LVGL UI
4. 最后连接真实智能家居平台
