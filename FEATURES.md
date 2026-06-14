# ESP32-S3-Touch-LCD-1.85B 项目完整功能清单

## 一、板级硬件适配 (20 files)

路径: `hal/brookesia_hal_boards/boards/waveshare/esp32_s3_touch_lcd_1_85b/`

### 已适配外设

| 外设 | 芯片 | 接口 | 地址 | 驱动来源 |
|------|------|------|------|----------|
| LCD 显示屏 | ST77916 | QSPI | - | espressif/esp_lcd_st77916 |
| 电容触摸 | CST816S | I2C | 0x15 | espressif/esp_lcd_touch_cst816s |
| 音频 DAC | ES8311 | I2C+I2S | 0x30 | ESP-Brookesia 内置 |
| 音频 ADC | ES7210 | I2C+I2S | 0x80 | ESP-Brookesia 内置 |
| 六轴 IMU | QMI8658 | I2C | 0x6B | **自研** |
| 实时时钟 | PCF85063 | I2C | 0x51 | **自研** |
| 电量计 | BQ27220 | I2C | 0x55 | **自研** |
| SD 卡 | SDMMC | 4-bit | - | ESP-IDF 内置 |

### 自研驱动 (983 行 C 代码)

```
components/brookesia_hal_custom/src/
├── power/bq27220_fuel_gauge.c    # 电量计驱动
├── rtc/pcf85063_rtc.c            # 实时时钟驱动
├── sensors/qmi8658_imu.c         # 六轴 IMU 驱动
└── callbacks.cpp                  # 设备初始化回调
```

### 各驱动能力

**BQ27220 电量计**
- 电压读取 (mV)
- 电量百分比 (0-100%)
- 剩余容量 / 满充容量 (mAh)
- 平均电流 (mA，正=充电，负=放电)
- 温度 (0.1K)
- 健康状态 SOH (%)

**QMI8658 IMU**
- 加速度计 (±2g/±4g/±8g/±16g)
- 陀螺仪 (±16~±2048 dps)
- 温度传感器
- 可配置 ODR (7.5Hz~1920Hz)
- 原始数据读取

**PCF85063 RTC**
- 完整日历 (秒~年，2000-2099)
- 自动闰年校正
- 可编程闹钟 (秒/分/时/日/星期)
- 定时器功能
- 电池备份支持
- time_t 互转

### 板级配置文件

| 文件 | 内容 |
|------|------|
| board_info.yaml | 板名、芯片、版本、厂商 |
| board_devices.yaml | 所有设备的类型/芯片/引脚/参数 |
| board_peripherals.yaml | I2C/SPI/I2S/GPIO 引脚映射 |
| sdkconfig.defaults.board | Flash/PSRAM/分区/HAL 配置 |
| CHANGELOG.md | 变更记录 |
| README.md | 硬件规格、引脚表、驱动说明 |

### GPIO 引脚分配

```
LCD:     CS=21  PCLK=40  D0=46 D1=45 D2=42 D3=41  RST=3  BL=5
触摸:    SCL=10 SDA=11  RST=1  INT=4
音频:    MCLK=2 BCLK=48 LRCK=38 DOUT=47 DIN=39  PA=9
I2C总线: SCL=10 SDA=11 (IMU/RTC/电量计/触摸/音频 共用)
SD卡:    CLK=15 CMD=14 D0=16 D1=17 D2=12 D3=13
```

---

## 二、AI 伴侣 + 智能家居面板 (23 files, ~2928 行)

路径: `examples/agent/ai_companion_home_panel/`

### 模块架构

```
main.cpp                 (主程序入口 + 回调注册 + 主循环)
  ├── sensor_manager     (传感器数据采集)
  ├── home_control       (智能家居设备/场景)
  ├── ai_interaction     (大模型对话 + 情感)
  ├── wifi_manager       (WiFi 连接管理)
  └── ui_manager         (界面页面管理)
```

### 1. 传感器管理 (sensor_manager)

| 功能 | 实现 | 说明 |
|------|------|------|
| 电量监控 | BQ27220 | 百分比/电压/电流 |
| 步数检测 | QMI8658 | 加速度峰值检测算法 |
| 抬腕检测 | QMI8658 | Y/Z 轴加速度变化 |
| 运动检测 | QMI8658 | 加速度幅值阈值 |
| 时间读取 | PCF85063 | 时/分/秒/日/月/年/星期 |
| 闹钟触发 | PCF85063 | 定时提醒 |
| 低电量警告 | BQ27220 | <10% 触发回调 |
| 数据更新频率 | 10Hz | 100ms 周期采集 |

### 2. 智能家居控制 (home_control)

**预置设备 (5个)**

| 设备 | ID | 房间 | 类型 |
|------|----|------|------|
| 客厅灯 | light_living_room | 客厅 | LIGHT (亮度 0-100) |
| 空调 | ac_living_room | 客厅 | THERMOSTAT (温度/模式) |
| 卧室灯 | light_bedroom | 卧室 | LIGHT |
| 风扇 | fan_bedroom | 卧室 | FAN (速度 0-100) |
| 书房灯 | light_study | 书房 | LIGHT |

**预置场景 (4个)**

| 场景 | ID | 动作 |
|------|----|------|
| 回家模式 | scene_home | 开客厅灯 100% + 开空调 24°C |
| 睡眠模式 | scene_sleep | 关所有灯 + 空调 26°C 睡眠模式 + 风扇 30% |
| 离家模式 | scene_leave | 关闭所有设备 |
| 观影模式 | scene_movie | 客厅灯 20% + 空调 24°C |

**语音命令**

| 命令 | 动作 |
|------|------|
| 开灯 / 关灯 | 控制灯光 |
| 开空调 / 关空调 | 控制空调 |
| 开风扇 / 关风扇 | 控制风扇 |
| 回家 / 睡觉 / 离家 / 电影 | 激活场景 |

### 3. AI 交互 (ai_interaction)

**支持的大模型提供商**

| 提供商 | 协议 | 配置项 |
|--------|------|--------|
| **OpenAI / 兼容** | Chat Completions | API Key + Model + URL |
| **Anthropic (Claude)** | Messages API | API Key + Model + URL |
| **Coze** | Coze API | API Key + Bot ID + URL |
| **小智** | XiaoZhi API | API Key + URL |
| **本地** | 关键词匹配 | 无需配置 |

**可配置参数**

| 参数 | menuconfig 名 | 默认值 |
|------|---------------|--------|
| API 地址 | `EXAMPLE_xxx_API_URL` | 各提供商官方地址 |
| 模型名称 | `EXAMPLE_xxx_MODEL` | 各提供商推荐模型 |
| API Key | `EXAMPLE_xxx_API_KEY` | 空 |
| 最大 Token | `EXAMPLE_AI_MAX_TOKENS` | 256 |
| 温度 | `EXAMPLE_AI_TEMPERATURE` | 0.7 (7/10) |

**情感系统 (9种)**

| 情感 | Emoji | 触发条件 |
|------|-------|----------|
| 中性 | 😐 | 默认 |
| 开心 | 😊 | 问候、成功操作 |
| 难过 | 😢 | 用户表达难过 |
| 惊讶 | 😮 | 意外回复 |
| 思考 | 🤔 | 处理中 |
| 睡眠 | 😴 | 晚安/夜间 |
| 兴奋 | 🤩 | 运动检测、闹钟 |
| 担心 | 😰 | 低电量 |
| 爱 | ❤️ | 表达喜欢 |

**主动交互**

| 触发条件 | 动作 |
|----------|------|
| 早上 7:00 | 早安问候 |
| 晚上 10:00 | 晚安提醒 |
| 电量 < 15% | 充电提醒 |
| 检测到运动 | 安全提醒 |
| 用户静止 > 10 分钟 | 关心问候 |

**对话历史**
- 保留最近 20 条消息
- 发送给 API 时取最近 10 条
- Anthropic 自动过滤 system 消息（使用顶层 system 字段）

### 4. WiFi 管理 (wifi_manager)

| 功能 | 说明 |
|------|------|
| STA 模式 | 连接路由器 |
| 自动重连 | 断线后自动重试 |
| IP 获取 | 获取到 IP 后通知 |
| 超时处理 | 15 秒连接超时 |

### 5. UI 管理 (ui_manager)

| 页面 | 内容 | 交互 |
|------|------|------|
| 表盘 | 时间/日期/电量/步数 | 左滑→家居 右滑→聊天 |
| 智能家居 | 设备列表/场景按钮 | 点击开关 |
| AI 聊天 | 对话气泡/情感表情 | 语音/文字输入 |
| 状态 | 系统信息 | 上滑进入 |
| 通知 | 弹窗提示 | 自动消失 |

### 6. 主程序 (main.cpp)

```
启动流程:
  1. 初始化 HAL 设备 (LCD/触摸/音频/IMU/RTC/电量计)
  2. 启动 Service Manager
  3. 连接 WiFi (15s 超时)
  4. 初始化传感器管理器
  5. 初始化智能家居控制
  6. 初始化 AI 交互 (配置提供商)
  7. 初始化 UI 管理器
  8. 进入主循环 (100ms 周期)

主循环:
  - 更新传感器数据到 AI 上下文
  - 检查主动交互触发条件
  - 更新 UI 显示
```

---

## 三、menuconfig 完整配置项

```
AI Companion Configuration
├── WiFi Settings
│   ├── WiFi SSID
│   └── WiFi Password
│
├── AI Provider Settings
│   ├── AI Provider                 [Local|OpenAI|Anthropic|Coze|XiaoZhi]
│   ├── Max Tokens                  256 (64-4096)
│   ├── Temperature                 7 (=0.7, 0-20)
│   ├── OpenAI:    Key / Model / URL
│   ├── Anthropic: Key / Model / URL
│   ├── Coze:      Key / BotID / URL
│   └── XiaoZhi:   Key / URL
│
└── AI Personality Settings
    ├── AI Name                     小智
    └── AI Greeting                 你好！我是小智...
```

---

## 四、文档清单

| 文件 | 内容 |
|------|------|
| ESP32-S3-Touch-LCD-1.85B.md | 板子硬件规格原文 |
| ESP32-S3-Touch-LCD-1.85B-SUMMARY.md | 适配总结 + 功能规划 |
| ESP32-S3-Touch-LCD-1.85B-EXTENSIONS.md | 扩展方向指南 |
| hal/.../README.md | 板级驱动文档 |
| hal/.../CHANGELOG.md | 板级变更日志 |
| examples/.../README.md | 应用示例文档 |
| examples/.../README_CN.md | 中文文档 |
| examples/.../LLM_SETUP.md | 大模型接入指南 |
| examples/.../QUICKSTART.md | 快速开始 |
| examples/.../SUMMARY.md | 项目总结 |

---

## 五、技术栈

```
ESP-IDF v5.3+
ESP-Brookesia (HAL/Service/Agent/Expression)
LVGL (预留，待集成)
OpenAI API / Anthropic API / Coze API
cJSON (HTTP 请求/响应解析)
FreeRTOS (任务调度)
```

---

## 六、统计

| 类别 | 数量 |
|------|------|
| 自研驱动 | 3 个 (BQ27220 / QMI8658 / PCF85063) |
| 适配外设 | 8 个 |
| 应用模块 | 5 个 (传感器/家居/AI/WiFi/UI) |
| 大模型提供商 | 5 个 (OpenAI/Anthropic/Coze/小智/本地) |
| 预置设备 | 5 个 |
| 预置场景 | 4 个 |
| 情感类型 | 9 种 |
| menuconfig 项 | ~15 个 |
| 总代码行数 | ~3900 行 (驱动 983 + 应用 2928) |
| 文档文件 | 10 个 |

---

## 七、音乐播放 (新增)

### MusicPlayer 模块

```
main/modules/
├── music_player.hpp/cpp    # 音乐播放器封装
```

### 功能

| 功能 | API | 语音命令 |
|------|-----|----------|
| 播放 SD 卡音乐 | `play_sdcard_music()` | "播放音乐" "放歌" "听歌" |
| 播放指定文件 | `play(path)` | - |
| 播放列表 | `play_list(paths, loop)` | - |
| 暂停 | `pause()` | "暂停" "停音乐" |
| 恢复 | `resume()` | "继续播放" "继续听" |
| 停止 | `stop()` | "停止音乐" "关音乐" |
| 音量调大 | `set_volume(vol+0.2)` | "大声" "音量大" |
| 音量调小 | `set_volume(vol-0.2)` | "小声" "音量小" |
| 设置音量 | `set_volume(0.0~1.0)` | - |
| 静音 | `set_mute(true/false)` | - |

### 音频来源

| 来源 | 路径格式 | 说明 |
|------|----------|------|
| SPIFFS | `file:/spiffs/0.mp3` | 内置测试音频 (10个) |
| SD 卡 | `file:/sdcard/song.mp3` | 自动扫描 .mp3 文件 |
| HTTP | `http://xxx.com/song.mp3` | 网络流媒体 (需 WiFi) |

### 硬件

```
ES8311 DAC → I2S → 扬声器 (GPIO9 功放控制)
```

### 预置音频资源

```
spiffs/
├── 0.mp3 ~ 9.mp3    # 测试音频文件
```

### 使用示例

```cpp
auto& music = MusicPlayer::get_instance();
music.init();
music.set_volume(0.7f);

// 播放 SD 卡音乐（自动扫描 .mp3）
music.play_sdcard_music(true);  // loop=true

// 播放单个文件
music.play("file:/spiffs/0.mp3");

// 播放列表
music.play_list({
    "file:/sdcard/song1.mp3",
    "file:/sdcard/song2.mp3",
}, true);  // 无限循环

// 控制
music.pause();
music.resume();
music.stop();
music.toggle_pause();
```

