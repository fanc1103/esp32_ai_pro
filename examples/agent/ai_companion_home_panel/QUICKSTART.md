# 快速开始指南

## 第一步：编译项目

```bash
# 进入项目目录
cd /home/fanc/Downloads/esp-brookesia-master/esp-brookesia-master/examples/agent/ai_companion_home_panel

# 设置目标芯片
idf.py set-target esp32s3

# 编译
idf.py build
```

## 第二步：烧录和运行

```bash
# 烧录并监控
idf.py -p /dev/ttyUSB0 flash monitor
```

## 第三步：预期输出

成功启动后，你应该看到类似以下的日志：

```
I (xxx) Main: === AI Companion + Home Panel ===
I (xxx) Main: Initializing HAL devices...
I (xxx) Main: Starting Service Manager...
I (xxx) Main: Initializing Sensor Manager...
I (xxx) BQ27220_FUEL_GAUGE: BQ27220 fuel gauge initialized successfully
I (xxx) QMI8658_IMU: QMI8658 IMU sensor initialized successfully
I (xxx) PCF85063_RTC: PCF85063 RTC initialized successfully
I (xxx) Main: Initializing Home Control...
I (xxx) HomeCtrl: Added device: 客厅灯 (light_living_room)
I (xxx) HomeCtrl: Added device: 空调 (ac_living_room)
...
I (xxx) Main: Initializing AI Interaction...
I (xxx) Main: Initializing UI Manager...
I (xxx) Main: Starting all managers...
I (xxx) Main: System initialized successfully!
I (xxx) Main: Features:
I (xxx) Main:   - Time display with RTC
I (xxx) Main:   - IMU 6-axis sensor
I (xxx) Main:   - Battery monitoring (BQ27220)
I (xxx) Main:   - Smart home control
I (xxx) Main:   - AI companion chat
I (xxx) Main:   - Emotion expressions
```

## 第四步：测试功能

### 查看传感器数据
日志会定期显示传感器数据：
```
I (xxx) Main: Sensor: Battery=85%, Steps=0, Moving=0
```

### 测试智能家居控制
在串口监视器中输入命令（需要修改代码添加串口命令解析）：

### 测试 AI 交互
AI 会在特定时间主动发起对话：
- 早上 7:00：早安问候
- 晚上 10:00：晚安提醒
- 电量低于 15%：充电提醒

## 第五步：自定义配置

### 修改智能家居设备
编辑 `main/modules/home_control.cpp`：

```cpp
// 添加新设备
add_device({
    .id = "light_kitchen",
    .name = "厨房灯",
    .room = "厨房",
    .type = DeviceType::LIGHT,
    .state = {.power = false, .brightness = 100},
    .online = true
});
```

### 修改 AI 个性
编辑 `main/main.cpp`：

```cpp
AIPersonality personality;
personality.name = "小助手";  // 修改名字
personality.greeting = "嗨！我是你的智能助手！";  // 修改问候语
```

### 修改场景
编辑 `main/modules/home_control.cpp`：

```cpp
add_scene({
    .id = "scene_party",
    .name = "派对模式",
    .icon = "party",
    .device_states = {
        {"light_living_room", {.power = true, .brightness = 100}},
    }
});
```

## 常见问题

### Q: 编译失败怎么办？
A: 检查以下几点：
1. ESP-IDF 版本是否为 v5.3+
2. 是否正确设置了目标芯片
3. 依赖组件是否完整

### Q: 没有显示输出？
A: 检查以下几点：
1. LCD 连接是否正确
2. 引脚配置是否匹配
3. 驱动是否初始化成功

### Q: 传感器数据不更新？
A: 检查以下几点：
1. I2C 连接是否正确
2. 传感器地址是否正确
3. 电源是否正常

### Q: 如何添加语音功能？
A: 需要集成：
1. 麦克风驱动
2. 语音识别库 (如 ESP-SR)
3. 语音合成库

## 下一步

1. **集成 LVGL**：实现完整的图形界面
2. **添加语音**：集成语音识别和合成
3. **连接云平台**：通过 MQTT 连接智能家居平台
4. **优化算法**：改进步数检测、手势识别等

## 技术支持

- ESP-Brookesia 文档：https://docs.espressif.com/projects/esp-brookesia
- ESP-IDF 文档：https://docs.espressif.com/projects/esp-idf
- GitHub Issues：https://github.com/espressif/esp-brookesia/issues
