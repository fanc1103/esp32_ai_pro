# 第一阶段项目设计

> 迭代 1: 基础 + 核心展示
> 预计时间: 3-4 天
> 目标: 时钟页面 + 离线 TTS + 按钮控制

---

## 一、架构设计

### 1.1 模块架构

```
┌─────────────────────────────────────────────────────────────┐
│                    第一阶段模块架构                           │
├─────────────────────────────────────────────────────────────┤
│                                                             │
│  应用层                                                      │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────┐         │
│  │ UIManager   │  │ TTSManager  │  │ButtonManager│         │
│  │ (时钟页面)   │  │ (音频播放)   │  │ (按钮控制)   │         │
│  └──────┬──────┘  └──────┬──────┘  └──────┬──────┘         │
│         │                │                │                 │
│  ───────┼────────────────┼────────────────┼─────────────   │
│         │                │                │                 │
│  服务层  │                │                │                 │
│  ┌──────┴──────┐  ┌──────┴──────┐  ┌──────┴──────┐         │
│  │SensorManager│  │AudioPlayer  │  │ GPIO Reader │         │
│  │ (RTC/电量)   │  │ (I2S DAC)   │  │ (GPIO0)    │         │
│  └──────┬──────┘  └──────┬──────┘  └──────┬──────┘         │
│         │                │                │                 │
│  ───────┼────────────────┼────────────────┼─────────────   │
│         │                │                │                 │
│  驱动层  │                │                │                 │
│  ┌──────┴──────┐  ┌──────┴──────┐  ┌──────┴──────┐         │
│  │ PCF85063   │  │ ES8311      │  │ GPIO0       │         │
│  │ BQ27220    │  │ I2S         │  │ Button      │         │
│  │ QMI8658    │  │             │  │             │         │
│  └─────────────┘  └─────────────┘  └─────────────┘         │
│                                                             │
└─────────────────────────────────────────────────────────────┘
```

### 1.2 数据流

```
┌─────────────────────────────────────────────────────────────┐
│                       数据流                                 │
├─────────────────────────────────────────────────────────────┤
│                                                             │
│  传感器数据流:                                               │
│  PCF85063 RTC ──→ SensorManager ──→ UIManager ──→ 显示      │
│  BQ27220 电量 ──→ SensorManager ──→ UIManager ──→ 显示      │
│  QMI8658 IMU  ──→ SensorManager ──→ UIManager ──→ 显示      │
│                                                             │
│  音频数据流:                                                 │
│  SD卡 WAV文件 ──→ TTSManager ──→ AudioPlayer ──→ ES8311 DAC │
│                                                             │
│  按钮数据流:                                                 │
│  GPIO0 按钮 ──→ ButtonManager ──→ UIManager ──→ 页面切换    │
│  PWR 按钮   ──→ ButtonManager ──→ 电源管理                  │
│                                                             │
└─────────────────────────────────────────────────────────────┘
```

---

## 二、模块设计

### 2.1 SensorManager（传感器管理器）

**职责**:
- 读取 RTC 时间
- 读取电池电量
- 读取 IMU 数据（步数）

**接口设计**:
```cpp
// sensor_manager.hpp

#pragma once

#include <cstdint>
#include <string>

// 时间结构
struct DateTime {
    int year;
    int month;
    int day;
    int hour;
    int minute;
    int second;
    int weekday;  // 0=周日, 1=周一, ..., 6=周六
};

// 电池信息
struct BatteryInfo {
    int percentage;     // 电量百分比 (0-100)
    int voltage_mv;     // 电压 (mV)
    int current_ma;     // 电流 (mA)
    bool is_charging;   // 是否充电中
};

// IMU 数据
struct IMUData {
    int steps;          // 步数
    float accel_x;      // 加速度 X (m/s²)
    float accel_y;      // 加速度 Y
    float accel_z;      // 加速度 Z
    float gyro_x;       // 陀螺仪 X (deg/s)
    float gyro_y;       // 陀螺仪 Y
    float gyro_z;       // 陀螺仪 Z
};

class SensorManager {
public:
    static SensorManager& get_instance();
    
    // 初始化
    bool init();
    
    // 时间
    DateTime get_time();
    bool set_time(const DateTime& dt);
    std::string get_time_string();      // "12:34"
    std::string get_date_string();      // "2026-05-30"
    std::string get_weekday_string();   // "周五"
    
    // 电池
    BatteryInfo get_battery();
    int get_battery_percentage();
    bool is_battery_low();              // < 10%
    
    // IMU
    IMUData get_imu_data();
    int get_steps();
    void reset_steps();
    
    // 更新（内部定时调用）
    void update();
};
```

**实现要点** (基于实际 HAL 驱动 API):

> 详细设计评审报告见: plans/stage1_design_review.md

```cpp
// sensor_manager.cpp
// 注意: 实际实现使用 esp_board_periph 框架管理 I2C 设备,
// 而非直接操作 i2c_cmd_handle_t。

#include "sensor_manager.hpp"
#include "esp_log.h"
#include "esp_board_device.h"
#include "rtc/pcf85063_rtc.h"
#include "power/bq27220_fuel_gauge.h"
#include "sensors/qmi8658_imu.h"

static const char* TAG = "SensorMgr";

SensorManager& SensorManager::get_instance() {
    static SensorManager instance;
    return instance;
}

bool SensorManager::init() {
    ESP_LOGI(TAG, "Initializing sensor manager");

    // 1. 初始化 RTC (PCF85063 @ 0x51)
    //    通过 esp_board_device 获取 handle
    //    验证: 读取 CONTROL_1 寄存器
    //    确保: RTC 正在运行 (清除 STOP 位)

    // 2. 初始化电量计 (BQ27220 @ 0x55)
    //    发送 CONTROL 命令读取设备类型验证通信
    //    首次读取电池状态填充缓存

    // 3. 初始化 IMU (QMI8658 @ 0x6B)
    //    读取 WHO_AM_I 验证设备ID (期望 0x05)
    //    配置: ±8G / ±2048dps / ODR 480Hz
    //    启用: 加速度 + 陀螺仪 + 温度

    ESP_LOGI(TAG, "Sensor manager initialized");
    return true;
}

DateTime SensorManager::get_time() {
    DateTime dt;

    // 使用 HAL API: pcf85063_get_time(rtc_handle_, &pcf_time)
    // HAL 层自动处理 BCD 解码、掩码清除无用位
    // 寄存器 0x04-0x0A: 秒/分/时/日/星期/月/年 (BCD编码)

    // pcf85063_time_t -> DateTime 映射:
    // dt.year = 2000 + pcf_time.years
    // dt.month = pcf_time.months
    // dt.day = pcf_time.days
    // dt.hour = pcf_time.hours
    // dt.minute = pcf_time.minutes
    // dt.second = pcf_time.seconds
    // dt.weekday = pcf_time.weekdays (0=周日)

    return dt;
}

std::string SensorManager::get_time_string() {
    DateTime dt = get_time();
    char buf[16];
    snprintf(buf, sizeof(buf), "%02d:%02d", dt.hour, dt.minute);
    return std::string(buf);
}

BatteryInfo SensorManager::get_battery() {
    BatteryInfo info;

    // 使用 HAL API: bq27220_get_battery_state(fuel_gauge_handle_, &bq_state)
    // 一次调用读取全部电池参数:
    //   - STATE_OF_CHARGE (0x2C): 百分比 0-100
    //   - VOLTAGE (0x08): 电压 mV
    //   - AVERAGE_CURRENT (0x14): 平均电流 mA (signed, 正=放电, 负=充电)
    //   - TEMPERATURE (0x06): 温度 (0.1K, 需转换: temp_k/10 - 273.15)
    //   - REMAINING_CAPACITY (0x10): 剩余容量 mAh
    //   - FULL_CHARGE_CAPACITY (0x12): 满充容量 mAh
    //   - STATE_OF_HEALTH (0x2E): 健康度 %

    // 充电判断: bq_state.average_current_ma < 0

    return info;
}

IMUData SensorManager::get_imu_data() {
    IMUData data;

    // 使用 HAL API: qmi8658_read_sensor_data(imu_handle_, &qmi_data)
    // 先读 STATUS0 (0x2E) 检查数据就绪:
    //   bit0: ACC_AVAIL, bit1: GYR_AVAIL
    // 加速度: 寄存器 0x33-0x38, 16-bit little-endian, scale=8.0/32768.0 g/LSB
    // 陀螺仪: 寄存器 0x39-0x3E, 16-bit little-endian, scale=2048.0/32768.0 dps/LSB
    // 温度: 寄存器 0x40-0x41, 16-bit signed, raw/256.0 = °C

    return data;
}
```

### 2.2 TTSManager（TTS 管理器）

**职责**:
- 加载预录音频
- 文本解析
- 音频拼接
- 音频播放

**接口设计**:
```cpp
// tts_manager.hpp

#pragma once

#include <string>
#include <vector>
#include <cstdint>

// TTS 回调
using TTSCallback = std::function<void(bool playing)>;

class TTSManager {
public:
    static TTSManager& get_instance();
    
    // 初始化
    bool init(const std::string& audio_base_path = "/sdcard/tts");
    
    // 播放文本（自动解析并拼接音频）
    bool speak(const std::string& text);
    
    // 播放单个音频文件
    bool speak_file(const std::string& file_path);
    
    // 播放导航提示
    bool speak_navigation(uint16_t distance, uint8_t action);
    // action: 0=直行, 1=左转, 2=右转, 3=到达
    
    // 播放系统通知
    bool speak_notification(const std::string& type);
    // type: "battery_low", "wifi_connected", "charging", ...
    
    // 停止播放
    void stop();
    
    // 音量控制
    void set_volume(uint8_t volume);  // 0-100
    uint8_t get_volume() const;
    
    // 状态
    bool is_playing() const;
    
    // 回调注册
    void set_callback(TTSCallback cb);
    
private:
    TTSManager() = default;
    
    // 文本解析
    std::vector<std::string> parse_text(const std::string& text);
    
    // 音频拼接
    std::vector<uint8_t> concat_audio(const std::vector<std::string>& files);
    
    // 读取 WAV 文件
    std::vector<uint8_t> read_wav(const std::string& path);
    
    // 成员变量
    std::string base_path_;
    uint8_t volume_ = 80;
    bool playing_ = false;
    TTSCallback callback_;
};
```

**实现要点**:
```cpp
// tts_manager.cpp

#include "tts_manager.hpp"
#include "esp_log.h"
#include "driver/i2s.h"
#include "esp_vfs_fat.h"

static const char* TAG = "TTSManager";

TTSManager& TTSManager::get_instance() {
    static TTSManager instance;
    return instance;
}

bool TTSManager::init(const std::string& audio_base_path) {
    ESP_LOGI(TAG, "Initializing TTS manager");
    base_path_ = audio_base_path;
    
    // 初始化 I2S DAC
    i2s_config_t i2s_config = {
        .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX),
        .sample_rate = 16000,
        .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
        .channel_format = I2S_CHANNEL_FMT_ONLY_LEFT,
        .communication_format = I2S_COMM_FORMAT_STAND_I2S,
        .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
        .dma_buf_count = 8,
        .dma_buf_len = 1024,
        .use_apll = false,
        .tx_desc_auto_clear = true,
    };
    
    i2s_pin_config_t pin_config = {
        .bck_io_num = 48,      // I2S_BCLK
        .ws_io_num = 38,       // I2S_LRCK
        .data_out_num = 47,    // I2S_DOUT
        .data_in_num = I2S_PIN_NO_CHANGE,
    };
    
    i2s_driver_install(I2S_NUM_0, &i2s_config, 0, NULL);
    i2s_set_pin(I2S_NUM_0, &pin_config);
    
    // 初始化功放 GPIO
    gpio_config_t io_conf = {
        .pin_bit_mask = 1ULL << 9,  // PA_CTRL
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&io_conf);
    gpio_set_level(GPIO_NUM_9, 1);  // 开启功放
    
    ESP_LOGI(TAG, "TTS manager initialized");
    return true;
}

bool TTSManager::speak(const std::string& text) {
    ESP_LOGI(TAG, "Speaking: %s", text.c_str());
    
    // 解析文本
    auto files = parse_text(text);
    if (files.empty()) {
        ESP_LOGW(TAG, "No audio files for text: %s", text.c_str());
        return false;
    }
    
    // 拼接音频
    auto audio = concat_audio(files);
    if (audio.empty()) {
        ESP_LOGW(TAG, "Failed to concat audio");
        return false;
    }
    
    // 播放
    playing_ = true;
    if (callback_) callback_(true);
    
    // I2S 写入
    size_t bytes_written = 0;
    i2s_write(I2S_NUM_0, audio.data(), audio.size(), &bytes_written, portMAX_DELAY);
    
    playing_ = false;
    if (callback_) callback_(false);
    
    return true;
}

std::vector<std::string> TTSManager::parse_text(const std::string& text) {
    std::vector<std::string> files;
    
    // 简单的关键词匹配
    if (text.find("前方") != std::string::npos) {
        files.push_back(base_path_ + "/navigation/front.wav");
    }
    if (text.find("100米") != std::string::npos) {
        files.push_back(base_path_ + "/navigation/distance_100.wav");
    }
    if (text.find("500米") != std::string::npos) {
        files.push_back(base_path_ + "/navigation/distance_500.wav");
    }
    if (text.find("左转") != std::string::npos) {
        files.push_back(base_path_ + "/navigation/turn_left.wav");
    }
    if (text.find("右转") != std::string::npos) {
        files.push_back(base_path_ + "/navigation/turn_right.wav");
    }
    // ... 更多关键词
    
    return files;
}
```

### 2.3 ButtonManager（按钮管理器）

**职责**:
- GPIO0 按钮读取
- 按钮状态机
- 模式管理
- 事件分发

**接口设计**:
```cpp
// button_manager.hpp

#pragma once

#include <cstdint>
#include <functional>

// 按钮事件
enum class ButtonEvent {
    SINGLE_CLICK,       // 单击
    DOUBLE_CLICK,       // 双击
    TRIPLE_CLICK,       // 三击
    MEDIUM_PRESS,       // 中按 (1-2 秒)
    LONG_PRESS,         // 长按 (3-5 秒)
    EXTRA_LONG_PRESS,   // 超长按 (> 5 秒)
};

// 按钮模式
enum class ButtonMode {
    DEFAULT,            // 通用模式
    AI_CHAT,            // AI 对话模式
    NAVIGATION,         // 导航模式
    MUSIC_PLAYER,       // 音乐播放模式
};

// PWR 按钮事件
enum class PWRButtonEvent {
    SHORT_PRESS,        // 短按 - 亮屏/息屏
    LONG_PRESS_3S,      // 长按 3 秒 - 快捷菜单
    LONG_PRESS_5S,      // 长按 5 秒 - 强制关机
};

// 回调类型
using ButtonCallback = std::function<void(ButtonEvent)>;
using PWRButtonCallback = std::function<void(PWRButtonEvent)>;

class ButtonManager {
public:
    static ButtonManager& get_instance();
    
    // 初始化
    bool init();
    
    // 设置模式
    void set_mode(ButtonMode mode);
    ButtonMode get_mode() const;
    const char* get_mode_name() const;
    
    // 注册回调
    void register_boot_callback(ButtonCallback cb);
    void register_pwr_callback(PWRButtonCallback cb);
    
    // 启用/禁用
    void enable(bool enabled);
    bool is_enabled() const;
    
    // 更新（内部定时调用）
    void update();
    
private:
    ButtonManager() = default;
    
    // BOOT 按钮状态机
    void update_boot_button();
    
    // PWR 按钮状态机
    void update_pwr_button();
    
    // 成员变量
    ButtonMode mode_ = ButtonMode::DEFAULT;
    bool enabled_ = true;
    ButtonCallback boot_callback_;
    PWRButtonCallback pwr_callback_;
    
    // BOOT 按钮状态
    enum class BootState {
        IDLE,
        PRESSED,
        WAIT_DOUBLE_CLICK,
        WAIT_TRIPLE_CLICK,
        HELD_1,
        HELD_2,
        HELD_3,
    };
    BootState boot_state_ = BootState::IDLE;
    uint32_t boot_press_time_ = 0;
    uint32_t boot_release_time_ = 0;
    int boot_click_count_ = 0;
    
    // PWR 按钮状态
    enum class PWRState {
        IDLE,
        PRESSED,
        HELD_1,
        HELD_2,
    };
    PWRState pwr_state_ = PWRState::IDLE;
    uint32_t pwr_press_time_ = 0;
};
```

**实现要点**:
```cpp
// button_manager.cpp

#include "button_manager.hpp"
#include "esp_log.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char* TAG = "ButtonMgr";

// 时间阈值 (ms)
#define DOUBLE_CLICK_TIMEOUT    300
#define TRIPLE_CLICK_TIMEOUT    500
#define MEDIUM_PRESS_TIME       1000
#define LONG_PRESS_TIME         3000
#define EXTRA_LONG_PRESS_TIME   5000

// PWR 按钮阈值
#define PWR_LONG_PRESS_3S       3000
#define PWR_LONG_PRESS_5S       5000

ButtonManager& ButtonManager::get_instance() {
    static ButtonManager instance;
    return instance;
}

bool ButtonManager::init() {
    ESP_LOGI(TAG, "Initializing button manager");
    
    // BOOT 按钮 (GPIO0)
    gpio_config_t boot_conf = {
        .pin_bit_mask = 1ULL << GPIO_NUM_0,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&boot_conf);
    
    // PWR 按钮（如果有 GPIO）
    // ...
    
    ESP_LOGI(TAG, "Button manager initialized");
    return true;
}

void ButtonManager::set_mode(ButtonMode mode) {
    mode_ = mode;
    ESP_LOGI(TAG, "Button mode: %s", get_mode_name());
}

const char* ButtonManager::get_mode_name() const {
    switch (mode_) {
        case ButtonMode::DEFAULT: return "DEFAULT";
        case ButtonMode::AI_CHAT: return "AI_CHAT";
        case ButtonMode::NAVIGATION: return "NAVIGATION";
        case ButtonMode::MUSIC_PLAYER: return "MUSIC_PLAYER";
        default: return "UNKNOWN";
    }
}

void ButtonManager::update() {
    if (!enabled_) return;
    
    update_boot_button();
    update_pwr_button();
}

void ButtonManager::update_boot_button() {
    bool pressed = (gpio_get_level(GPIO_NUM_0) == 0);  // 低电平有效
    uint32_t now = xTaskGetTickCount() * portTICK_PERIOD_MS;
    
    switch (boot_state_) {
        case BootState::IDLE:
            if (pressed) {
                boot_state_ = BootState::PRESSED;
                boot_press_time_ = now;
            }
            break;
            
        case BootState::PRESSED:
            if (!pressed) {
                // 松开
                uint32_t duration = now - boot_press_time_;
                boot_release_time_ = now;
                
                if (duration < MEDIUM_PRESS_TIME) {
                    // 短按，等待双击
                    boot_state_ = BootState::WAIT_DOUBLE_CLICK;
                    boot_click_count_ = 1;
                } else if (duration < LONG_PRESS_TIME) {
                    // 中按
                    if (boot_callback_) boot_callback_(ButtonEvent::MEDIUM_PRESS);
                    boot_state_ = BootState::IDLE;
                } else if (duration < EXTRA_LONG_PRESS_TIME) {
                    // 长按
                    if (boot_callback_) boot_callback_(ButtonEvent::LONG_PRESS);
                    boot_state_ = BootState::IDLE;
                } else {
                    // 超长按
                    if (boot_callback_) boot_callback_(ButtonEvent::EXTRA_LONG_PRESS);
                    boot_state_ = BootState::IDLE;
                }
            } else {
                // 持续按下
                uint32_t duration = now - boot_press_time_;
                if (duration >= EXTRA_LONG_PRESS_TIME) {
                    boot_state_ = BootState::HELD_3;
                } else if (duration >= LONG_PRESS_TIME) {
                    boot_state_ = BootState::HELD_2;
                } else if (duration >= MEDIUM_PRESS_TIME) {
                    boot_state_ = BootState::HELD_1;
                }
            }
            break;
            
        case BootState::WAIT_DOUBLE_CLICK:
            if (pressed) {
                // 第二次按下
                boot_state_ = BootState::WAIT_TRIPLE_CLICK;
                boot_press_time_ = now;
            } else if (now - boot_release_time_ > DOUBLE_CLICK_TIMEOUT) {
                // 超时，单击
                if (boot_callback_) boot_callback_(ButtonEvent::SINGLE_CLICK);
                boot_state_ = BootState::IDLE;
            }
            break;
            
        case BootState::WAIT_TRIPLE_CLICK:
            if (!pressed) {
                // 第二次松开
                boot_click_count_ = 2;
                boot_release_time_ = now;
                
                // 等待第三次按下
                // ...
            }
            break;
            
        // ...
    }
}
```

### 2.4 UIManager 更新

**新增方法**:
```cpp
// ui_manager.hpp 新增

class UIManager {
public:
    // 时钟页面更新
    void update_watch_face();
    
    // 电源管理
    void screen_on();
    void screen_off();
    void toggle_screen();
    bool is_screen_on() const;
    
    // 快捷菜单
    void show_quick_menu();
    void hide_quick_menu();
    
private:
    // 时钟页面数据
    std::string time_str_;
    std::string date_str_;
    std::string weekday_str_;
    int battery_percent_;
    int steps_;
    
    // 屏幕状态
    bool screen_on_ = true;
    uint32_t last_activity_time_ = 0;
    
    // 快捷菜单
    bool quick_menu_visible_ = false;
};
```

---

## 三、数据结构设计

### 3.1 配置数据

```cpp
// 阶段一配置（简化版）
struct Stage1Config {
    // 时钟
    struct {
        bool show_seconds = false;
        bool show_date = true;
        bool show_battery = true;
        bool show_steps = true;
    } watch_face;
    
    // TTS
    struct {
        uint8_t volume = 80;
        std::string audio_path = "/sdcard/tts";
    } tts;
    
    // 按钮
    struct {
        uint32_t double_click_timeout = 300;
        uint32_t long_press_time = 3000;
    } button;
    
    // 电源
    struct {
        uint32_t auto_off_screen = 300;  // 秒
        uint8_t low_battery_threshold = 10;
    } power;
};
```

### 3.2 TTS 音频片段

```cpp
// 导航语音片段
enum class NavAudioClip {
    FRONT,          // "前方"
    DISTANCE_100,   // "100米"
    DISTANCE_200,   // "200米"
    DISTANCE_500,   // "500米"
    DISTANCE_1KM,   // "1公里"
    GO_STRAIGHT,    // "直行"
    TURN_LEFT,      // "左转"
    TURN_RIGHT,     // "右转"
    ARRIVE,         // "到达目的地"
};

// 通知语音片段
enum class NotifyAudioClip {
    BATTERY_LOW,        // "电量低"
    CHARGING,           // "正在充电"
    WIFI_CONNECTED,     // "WiFi已连接"
    WIFI_DISCONNECTED,  // "WiFi已断开"
    HELLO,              // "你好"
    OK,                 // "好的"
    SORRY,              // "抱歉"
};
```

---

## 四、任务分解

### 4.1 任务列表

| 任务 | 工作量 | 依赖 | 优先级 |
|------|--------|------|--------|
| SensorManager 实现 | 4h | 无 | P0 |
| TTSManager 实现 | 6h | 无 | P0 |
| ButtonManager 实现 | 4h | 无 | P0 |
| 时钟页面 UI | 4h | SensorManager | P0 |
| 预录音频准备 | 2h | 无 | P0 |
| 集成测试 | 4h | 全部 | P0 |
| Bug 修复 | 4h | 测试 | P0 |

**总计**: 28h (约 3-4 天)

### 4.2 每日计划

**Day 1: SensorManager + 时钟页面**
```
上午 (4h):
├── SensorManager 接口定义
├── RTC 时间读取实现
├── 电量读取实现
└── IMU 步数读取实现

下午 (4h):
├── 时钟页面 UI 设计
├── 时间显示实现
├── 电量/步数显示实现
└── 编译测试
```

**Day 2: TTSManager**
```
上午 (4h):
├── TTSManager 接口定义
├── I2S DAC 初始化
├── WAV 文件读取实现
└── 音频播放实现

下午 (4h):
├── 文本解析实现
├── 音频拼接实现
├── 预录音频准备
└── 编译测试
```

**Day 3: ButtonManager**
```
上午 (4h):
├── ButtonManager 接口定义
├── GPIO0 按钮读取
├── 按钮状态机实现
└── 双击/三击检测

下午 (4h):
├── 模式管理实现
├── 事件分发实现
├── 快捷菜单实现
└── 编译测试
```

**Day 4: 集成测试 + Bug 修复**
```
上午 (4h):
├── 功能集成
├── 集成测试
├── 问题记录
└── Bug 分析

下午 (4h):
├── Bug 修复
├── 回归测试
├── 性能优化
└── 最终验收
```

---

## 五、验收标准

### 5.1 功能验收

| 功能 | 验收标准 | 测试方法 |
|------|----------|----------|
| 时间显示 | 正确显示当前时间 | 对比 RTC 时间 |
| 日期显示 | 正确显示日期和星期 | 对比 RTC 日期 |
| 电量显示 | 正确显示电量百分比 | 对比实际电量 |
| 步数显示 | 正确显示步数 | 走几步后查看 |
| 自动更新 | 每秒更新时间 | 等待 1 分钟 |
| TTS 播放 | 可以播放音频 | 触发播放 |
| 按钮响应 | 正确识别单击/双击 | 测试按钮 |
| 页面切换 | 可以切换页面 | 滑动/按钮 |
| 自动息屏 | 5 分钟无操作息屏 | 等待 5 分钟 |
| 亮屏 | 按 PWR 亮屏 | 测试按钮 |

### 5.2 性能验收

| 指标 | 标准 | 测试方法 |
|------|------|----------|
| 页面切换延迟 | < 300ms | 计时 |
| 按钮响应延迟 | < 200ms | 计时 |
| TTS 播放延迟 | < 500ms | 计时 |
| 内存使用 | < 80% | 监控 |
| 连续运行 | 24h 无崩溃 | 长时间测试 |

### 5.3 验收流程

```
1. 功能测试
   ├── 按照测试用例逐项测试
   ├── 记录测试结果
   └── 标记通过/失败

2. 性能测试
   ├── 测量各项延迟
   ├── 监控内存使用
   └── 长时间运行测试

3. 问题修复
   ├── 记录发现的问题
   ├── 分析问题原因
   ├── 修复问题
   └── 回归测试

4. 最终验收
   ├── 所有 P0 功能通过
   ├── 无 P0/P1 问题
   ├── 性能达标
   └── 签字确认
```

---

## 六、风险和应对

| 风险 | 影响 | 应对措施 |
|------|------|----------|
| RTC 读取失败 | 时间不显示 | 使用系统时间作为备选 |
| I2S 播放异常 | TTS 无声 | 检查硬件连接，参考 mimiclaw |
| 按钮抖动 | 误触发 | 添加去抖处理 |
| 内存不足 | 崩溃 | 优化缓冲区大小 |
| SD 卡读取慢 | TTS 延迟 | 使用 SPIFFS 存储常用音频 |

---

## 七、参考资料

| 资料 | 说明 |
|------|------|
| mimiclaw 音频实现 | I2S DAC 初始化和播放 |
| PCF85063 数据手册 | RTC 寄存器说明 |
| BQ27220 数据手册 | 电量计寄存器说明 |
| ESP-IDF I2S 文档 | I2S 驱动使用方法 |
| ESP-IDF GPIO 文档 | GPIO 读取方法 |
