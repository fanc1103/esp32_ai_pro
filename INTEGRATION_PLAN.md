# ESP32-S3-Touch-LCD-1.85B AI 伴侣项目 — 完整能力规划文档

## 一、项目现状

### 已完成

| 类别 | 内容 | 状态 |
|------|------|------|
| 板级驱动 | ST77916 LCD / CST816S 触摸 / ES8311+ES7210 音频 | ✅ 项目内置 |
| 板级驱动 | QMI8658 IMU / PCF85063 RTC / BQ27220 电量计 | ✅ 自研 |
| 应用模块 | sensor_manager / home_control / ai_interaction | ✅ |
| 应用模块 | wifi_manager / ui_manager / music_player | ✅ |
| 大模型 | OpenAI / Anthropic / Coze / 小智 / 本地 | ✅ |
| 资源 | SPIFFS 10个测试 MP3 | ✅ |

### 代码统计

```
板级驱动:    ~983 行 C
应用模块:    ~3200 行 C++
文档:        12 个文件
总计:        ~4200 行代码
```

---

## 二、可集成能力清单

### P0 — 快速见效 (1天内)

#### 2.1 NVS 持久存储

| 项目 | 说明 |
|------|------|
| 组件 | `brookesia_service_nvs` |
| 功能 | 命名空间键值对存储，数据持久化到 Flash |
| 场景 | 保存 WiFi 配置、用户设置、设备状态、音量、亮度 |
| 依赖 | ESP-IDF NVS 组件 (已内置) |
| 难度 | ⭐ |
| 集成步骤 | 1. 绑定 NVS 服务<br>2. 调用 set/get API<br>3. 启动时读取，变更时写入 |
| 代码量估计 | ~100 行 |

**典型用法:**
```cpp
using NvsHelper = service::helper::Nvs;
auto binding = service_manager.bind(NvsHelper::get_name().data());
// 写入
NvsHelper::call_function_sync(NvsHelper::FunctionId::Set, "audio", "volume", 0.7);
// 读取
auto vol = NvsHelper::call_function_sync<double>(NvsHelper::FunctionId::Get, "audio", "volume");
```

**保存的数据:**
- WiFi SSID / Password
- 音乐音量
- AI 个性设置
- 智能家居设备状态
- 用户偏好

---

#### 2.2 SNTP 网络校时

| 项目 | 说明 |
|------|------|
| 组件 | `brookesia_service_sntp` |
| 功能 | NTP 服务器同步、时区设置、自动校时 |
| 场景 | 开机 WiFi 连接后自动校准 PCF85063 RTC |
| 依赖 | WiFi 连接 |
| 难度 | ⭐ |
| 集成步骤 | 1. 绑定 SNTP 服务<br>2. 配置 NTP 服务器和时区<br>3. WiFi 连接后自动同步<br>4. 同步成功后更新 RTC |
| 代码量估计 | ~80 行 |

**典型用法:**
```cpp
using SntpHelper = service::helper::SNTP;
auto binding = service_manager.bind(SntpHelper::get_name().data());
// 配置
SntpHelper::call_function_sync(SntpHelper::FunctionId::SetConfig, ...);
// 等待同步完成
SntpHelper::subscribe_event(SntpHelper::EventId::TimeSynced, [](auto&, auto&) {
    // 同步 RTC
    time_t now = time(nullptr);
    pcf85063_epoch_to_time(now, &time);
    pcf85063_set_time(rtc_handle, &time);
});
```

**价值:** 保证时间准确，闹钟、定时功能可靠

---

#### 2.3 性能分析器

| 项目 | 说明 |
|------|------|
| 组件 | `brookesia_lib_utils` (ThreadProfiler / MemoryProfiler) |
| 功能 | 线程 CPU 占用监控、栈使用监控、内存监控 |
| 场景 | 调试性能问题、检测内存泄漏、优化任务调度 |
| 难度 | ⭐ |
| 集成步骤 | 1. 创建 Profiler 实例<br>2. 配置阈值<br>3. 启动监控 |
| 代码量估计 | ~60 行 |

**监控指标:**
- 各线程 CPU 占用率
- 各线程栈使用量
- 内部 RAM 空闲量
- 外部 PSRAM 空闲量
- 最大连续空闲块

---

### P1 — 中等价值 (2-3天)

#### 2.4 Emote 表情动画系统

| 项目 | 说明 |
|------|------|
| 组件 | `brookesia_expression_emote` |
| 功能 | 表情集、动画集、事件消息集 |
| 场景 | AI 情感的视觉表达，替代纯文字 emoji |
| 依赖 | 显示驱动 (已有)、LVGL (可选) |
| 难度 | ⭐⭐ |
| 集成步骤 | 1. 绑定 Emote 服务<br>2. 加载表情资源<br>3. AI 情感变化时触发对应动画 |
| 代码量估计 | ~200 行 |

**表情类型 (对应现有 Emotion 枚举):**
```
NEUTRAL   → 😐 默认待机动画
HAPPY     → 😊 开心跳动
SAD       → 😢 难过下垂
THINKING  → 🤔 思考旋转
SLEEPING  → 😴 呼吸灯效果
EXCITED   → 🤩 闪烁特效
WORRIED   → 😰 抖动
LOVE      → ❤️ 爱心飘落
```

**数据流:**
```
AI 情感变化 → Emotion 枚举 → Emote 动画 → LCD 显示
```

---

#### 2.5 MCP 工具协议

| 项目 | 说明 |
|------|------|
| 组件 | `brookesia_mcp_utils` |
| 功能 | 将设备能力注册为 MCP 工具，供 LLM Function Calling |
| 场景 | AI 直接读传感器、控设备，无需关键词匹配 |
| 依赖 | AI 交互模块、设备服务 |
| 难度 | ⭐⭐⭐ |
| 集成步骤 | 1. 注册设备函数为 MCP 工具<br>2. 生成工具描述 JSON<br>3. 发送给 LLM 作为 tools 参数<br>4. LLM 返回 function_call 时执行对应函数 |
| 代码量估计 | ~300 行 |

**注册的工具示例:**
```json
{
  "tools": [
    {"name": "get_battery_state", "description": "获取电池电量、电压"},
    {"name": "get_sensor_data", "description": "获取 IMU 加速度、陀螺仪数据"},
    {"name": "get_current_time", "description": "获取当前时间"},
    {"name": "control_device", "description": "控制智能家居设备", "parameters": {"device_id": "...", "power": true}},
    {"name": "activate_scene", "description": "激活场景", "parameters": {"scene_id": "..."}},
    {"name": "play_music", "description": "播放音乐", "parameters": {"path": "..."}},
    {"name": "set_volume", "description": "设置音量", "parameters": {"level": 0.7}}
  ]
}
```

**价值:** 从 "关键词匹配" 升级到 "AI 自主决策调用设备能力"

---

#### 2.6 BLE 配网

| 项目 | 说明 |
|------|------|
| 组件 | ESP-IDF BLE + WiFi Provisioning |
| 功能 | 通过蓝牙配置 WiFi 参数 |
| 场景 | 首次使用时无需硬编码 WiFi，手机 APP 配网 |
| 依赖 | ESP-IDF WiFi Provisioning 组件 |
| 难度 | ⭐⭐ |
| 集成步骤 | 1. 初始化 BLE Provisioning<br>2. 无 WiFi 配置时进入配网模式<br>3. 手机 APP 发送 WiFi 信息<br>4. 保存到 NVS |
| 代码量估计 | ~150 行 |

**流程:**
```
开机 → 检查 NVS 有无 WiFi 配置
  ├─ 有 → 直连
  └─ 无 → 启动 BLE 配网 → 手机 APP 配置 → 保存 NVS → 连接
```

---

### P2 — 高价值但复杂 (1-2周)

#### 2.7 语音唤醒 (Wake Word)

| 项目 | 说明 |
|------|------|
| 组件 | ESP-SR (AFE + WakeNet) |
| 功能 | 检测唤醒词 ("小智小智") |
| 场景 | 语音交互入口，无需按键 |
| 依赖 | 麦克风 (已有 ES7210)、唤醒词模型 |
| 难度 | ⭐⭐⭐ |
| 集成步骤 | 1. 集成 ESP-SR 库<br>2. 配置 AFE (AEC/NS/VAD)<br>3. 加载唤醒词模型<br>4. 检测到唤醒词后进入语音识别 |
| 代码量估计 | ~400 行 |
| 限制 | ESP32-S3 内存有限，唤醒词模型需裁剪 |

**音频处理链:**
```
麦克风 → ES7210 → I2S → AFE(AEC+NS+VAD+WakeNet) → 唤醒事件
                                ↑
扬声器 → ES8311 → I2S → AEC参考信号
```

---

#### 2.8 语音识别 (ASR)

| 项目 | 说明 |
|------|------|
| 组件 | ESP-SR 或外部 ASR 服务 |
| 功能 | 语音转文字 |
| 场景 | 语音输入替代文字输入 |
| 依赖 | 唤醒后录音、网络 (云端 ASR) 或本地模型 |
| 难度 | ⭐⭐⭐ |
| 集成步骤 | 1. 唤醒后开始录音<br>2. VAD 检测说话结束<br>3. 发送音频到 ASR 服务<br>4. 获取文字结果<br>5. 送入 AI 交互模块 |
| 代码量估计 | ~300 行 |

**方案选择:**
| 方案 | 优点 | 缺点 |
|------|------|------|
| ESP-SR 本地 | 无需网络、低延迟 | 词汇量有限、占内存 |
| 云端 ASR (百度/讯飞) | 识别率高、词汇量大 | 需要网络、有延迟 |
| Whisper 本地 | 多语言 | ESP32 跑不动 |
| Whisper API | 多语言、识别率高 | 需要网络 |

---

#### 2.9 语音合成 (TTS)

| 项目 | 说明 |
|------|------|
| 组件 | 云端 TTS API 或本地 |
| 功能 | 文字转语音 |
| 场景 | AI 回复用语音朗读，而非纯文字 |
| 依赖 | 音频播放 (已有)、网络 (云端) |
| 难度 | ⭐⭐⭐ |
| 集成步骤 | 1. AI 回复文字<br>2. 调用 TTS API 生成音频<br>3. 通过音频服务播放 |
| 代码量估计 | ~200 行 |

**数据流:**
```
用户语音 → ASR → 文字 → LLM → 回复文字 → TTS → 语音播放
```

---

### P3 — 按需集成

#### 2.10 Video 视频服务

| 项目 | 说明 |
|------|------|
| 组件 | `brookesia_service_video` |
| 功能 | H.264/MJPEG 编码、视频解码 |
| 场景 | 摄像头监控、视频通话 |
| 依赖 | 摄像头硬件 (需外接) |
| 难度 | ⭐⭐⭐ |
| 限制 | ESP32-S3 性能有限，需评估 |
| 状态 | 暂不集成，待硬件就绪 |

---

#### 2.11 OTA 固件升级

| 项目 | 说明 |
|------|------|
| 组件 | ESP-IDF OTA + 自定义 |
| 功能 | 远程固件更新 |
| 场景 | 产品发布后远程升级 |
| 依赖 | WiFi、分区表支持 |
| 难度 | ⭐⭐ |
| 集成步骤 | 1. 检查更新 (HTTP)<br>2. 下载固件<br>3. 写入 OTA 分区<br>4. 重启切换 |
| 代码量估计 | ~200 行 |
| 状态 | 产品化时集成 |

---

#### 2.12 自定义服务扩展

| 项目 | 说明 |
|------|------|
| 组件 | `brookesia_service_custom` |
| 功能 | 注册自定义函数和事件 |
| 场景 | 添加项目特有功能 |
| 难度 | ⭐⭐ |
| 状态 | 按需使用 |

---

#### 2.13 RPC 远程调用

| 项目 | 说明 |
|------|------|
| 组件 | `brookesia_service_manager` (TCP RPC) |
| 功能 | 跨设备 WiFi 服务调用 |
| 场景 | 多设备协同、中控面板控制子设备 |
| 依赖 | WiFi、网络配置 |
| 难度 | ⭐⭐ |
| 状态 | 多设备场景时集成 |

---

## 三、集成路线图

### 阶段 1: 基础完善 (1-2天)

```
NVS 持久存储     → 保存 WiFi / 音量 / 设置
SNTP 网络校时    → 开机自动校准 RTC
性能分析器       → 开发调试
```

产出: 系统稳定性提升，数据持久化

### 阶段 2: 体验提升 (3-5天)

```
Emote 表情动画   → AI 情感视觉化
BLE 配网         → 首次使用无需硬编码 WiFi
```

产出: 用户体验质的飞跃

### 阶段 3: AI 能力升级 (1-2周)

```
MCP 工具协议     → AI 自主调用设备能力
语音唤醒         → "小智小智" 唤醒
语音识别         → 语音替代文字输入
```

产出: 从 "文字对话" 升级到 "语音交互 + AI 自主决策"

### 阶段 4: 产品化 (按需)

```
OTA 升级         → 远程固件更新
Video 服务       → 摄像头支持
RPC 远程调用     → 多设备协同
TTS 语音合成     → AI 语音回复
```

产出: 可发布的产品

---

## 四、完整架构图 (目标)

```
┌─────────────────────────────────────────────────────────────────┐
│                        应用层 (Application)                      │
│  ┌──────────┐ ┌──────────┐ ┌──────────┐ ┌──────────┐           │
│  │  语音    │ │  表情    │ │  智能    │ │  音乐    │           │
│  │  交互    │ │  动画    │ │  家居    │ │  播放    │           │
│  └────┬─────┘ └────┬─────┘ └────┬─────┘ └────┬─────┘           │
│       │            │            │            │                  │
│  ┌────┴────────────┴────────────┴────────────┴─────┐            │
│  │              AI 交互 (MCP 工具)                  │            │
│  │     OpenAI / Anthropic / Coze / 小智 / 本地      │            │
│  └──────────────────────┬──────────────────────────┘            │
│                         │                                       │
├─────────────────────────┼───────────────────────────────────────┤
│                    服务层 (Services)                             │
│  ┌──────┐ ┌──────┐ ┌──────┐ ┌──────┐ ┌──────┐ ┌──────┐        │
│  │ WiFi │ │ Audio│ │ NVS  │ │ SNTP │ │Video │ │Device│        │
│  └──────┘ └──────┘ └──────┘ └──────┘ └──────┘ └──────┘        │
│  ┌──────────────────────────────────────────────┐               │
│  │          Service Manager (RPC)               │               │
│  └──────────────────────────────────────────────┘               │
│                                                                  │
├──────────────────────────────────────────────────────────────────┤
│                    HAL 层 (Hardware Abstraction)                 │
│  ┌──────┐ ┌──────┐ ┌──────┐ ┌──────┐ ┌──────┐ ┌──────┐        │
│  │ LCD  │ │Touch │ │Audio │ │ IMU  │ │ RTC  │ │Battery│       │
│  │ST77916│CST816S│ES8311 │QMI8658│PCF85063│BQ27220│       │
│  └──────┘ └──────┘ └──────┘ └──────┘ └──────┘ └──────┘        │
│  ┌──────┐ ┌──────┐                                              │
│  │ SD卡 │ │ SPIFFS│                                             │
│  └──────┘ └──────┘                                              │
└──────────────────────────────────────────────────────────────────┘
```

---

## 五、技术栈总览

| 层级 | 技术 |
|------|------|
| 芯片 | ESP32-S3R8 (240MHz, 8MB PSRAM, 16MB Flash) |
| 框架 | ESP-IDF v5.3+ / ESP-Brookesia |
| AI | OpenAI API / Anthropic API / MCP Protocol |
| 语音 | ESP-SR (WakeNet + AFE) / 云端 ASR |
| 显示 | ST77916 LCD + LVGL (待集成) |
| 音频 | ES8311 + ES7210 / ESP-Brookesia Audio Service |
| 存储 | NVS / SPIFFS / SD MMC |
| 通信 | WiFi / BLE (配网) |

---

## 六、风险和限制

| 风险 | 影响 | 缓解措施 |
|------|------|----------|
| ESP32-S3 内存有限 | 语音唤醒模型占内存 | 裁剪模型、使用 PSRAM |
| LCD 无 LVGL | UI 只能文字/简单图形 | 优先集成 LVGL |
| 无摄像头 | Video 服务无法使用 | 等待硬件或外接 |
| 网络延迟 | AI 响应慢 | 本地 fallback + 流式响应 |
| SPIFFS 空间有限 | 音频资源少 | 优先用 SD 卡存储 |

---

## 七、参考资源

| 资源 | 链接 |
|------|------|
| ESP-Brookesia 文档 | https://docs.espressif.com/projects/esp-brookesia |
| ESP-IDF 文档 | https://docs.espressif.com/projects/esp-idf |
| ESP-SR 文档 | https://github.com/espressif/esp-sr |
| MCP 协议 | https://modelcontextprotocol.io |
| OpenAI API | https://platform.openai.com/docs |
| Anthropic API | https://docs.anthropic.com |
| LVGL 文档 | https://docs.lvgl.io |
