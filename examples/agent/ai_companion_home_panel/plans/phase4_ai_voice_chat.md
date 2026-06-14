# 阶段四：AI 语音对话

> 预计时间: 4-5 天
> 前置依赖: 阶段一（基础架构）

---

## 目标

实现 AI 语音对话功能，参考小智AI 流式架构，支持录音、ASR、AI 对话、TTS 播报、打断机制。

---

## 任务清单

### 4.1 对话页面布局

- [ ] 设计 AI_CHAT 页面 UI 布局
```
┌────────────────────────────┐
│  🤖 AI 助手          ⚙️   │
├────────────────────────────┤
│                            │
│  ┌────────────────────┐   │
│  │ 👤 今天天气怎么样？  │   │  ← 用户消息
│  └────────────────────┘   │
│                            │
│      ┌────────────────┐   │
│      │ 🤖 今天晴天...  │   │  ← AI 回复
│      └────────────────┘   │
│                            │
│  ┌────────────────────┐   │
│  │ 🎙️ 点击说话...      │   │  ← 语音按钮
│  └────────────────────┘   │
│                            │
│  状态: 🎤 录音中 3s...     │  ← 录音状态
│                            │
└────────────────────────────┘
```

- [ ] 实现 AI_CHAT 页面绘制
- [ ] 实现对话气泡布局（用户/AI）
- [ ] 实现语音输入按钮
- [ ] 实现录音状态显示

### 4.2 音频采集

- [ ] 实现 ES7210 麦克风初始化
- [ ] 实现 I2S ADC 录音（16kHz/16bit/Mono）
- [ ] 实现录音缓冲区管理
- [ ] 实现录音开始/停止控制

```cpp
class AudioRecorder {
public:
    bool init();
    void start();
    void stop();
    bool is_recording() const;
    
    // 录音数据回调
    using RecordCallback = std::function<void(const int16_t* data, int samples)>;
    void set_callback(RecordCallback cb);
};
```

### 4.3 VAD 语音活动检测

- [ ] 实现本地 VAD 检测
- [ ] 实现静音检测（2秒无语音自动停止）
- [ ] 实现语音活动状态回调

```cpp
class VAD {
public:
    bool init(int sample_rate, int frame_duration_ms);
    bool detect(const int16_t* audio, int samples);
    // true = 有语音, false = 静音
};
```

### 4.4 Opus 音频编码

- [ ] 集成 Opus 编码库
- [ ] 实现 PCM → Opus 编码
- [ ] 实现 Opus → PCM 解码
- [ ] 优化编码参数（16kbps 语音）

```cpp
class OpusCodec {
public:
    bool init(int sample_rate, int channels, int bitrate);
    int encode(const int16_t* pcm, int frame_size, uint8_t* output, int max_bytes);
    int decode(const uint8_t* data, int len, int16_t* pcm, int max_samples);
};
```

### 4.5 WebSocket 客户端

- [ ] 实现 WebSocket 连接
- [ ] 实现二进制数据发送（音频）
- [ ] 实现文本消息发送
- [ ] 实现消息接收回调
- [ ] 实现断线重连

```cpp
class WebSocketClient {
public:
    bool connect(const std::string& url);
    void disconnect();
    bool send_binary(const uint8_t* data, size_t len);
    bool send_text(const std::string& text);
    bool is_connected() const;
    
    using MessageCallback = std::function<void(const std::string&)>;
    void set_message_callback(MessageCallback cb);
};
```

### 4.6 流式 ASR

- [ ] 实现音频流上传
- [ ] 实现 ASR 结果流式接收
- [ ] 实现识别结果显示

```cpp
// 通信协议
// 客户端 → 服务器: {"type": "audio", "data": "<opus>", "is_final": false}
// 服务器 → 客户端: {"type": "asr", "text": "今天天气怎么样", "is_final": true}
```

### 4.7 流式 LLM

- [ ] 实现文本发送到 AI 模型
- [ ] 实现 AI 回复流式接收
- [ ] 实现回复文本实时显示

```cpp
// 服务器 → 客户端: {"type": "llm", "text": "今天", "is_final": false}
// 服务器 → 客户端: {"type": "llm", "text": "今天上海", "is_final": false}
// 服务器 → 客户端: {"type": "llm", "text": "今天上海晴天", "is_final": true}
```

### 4.8 流式 TTS

- [ ] 实现 TTS 音频流接收
- [ ] 实现音频实时播放
- [ ] 实现播放状态管理

```cpp
// 服务器 → 客户端: {"type": "tts", "audio": "<opus>", "is_final": false}
```

### 4.9 打断机制（Barge-in）

- [ ] 实现全双工音频（同时录音和播放）
- [ ] 实现播放中检测语音活动
- [ ] 实现打断时停止播放
- [ ] 实现打断通知发送

```cpp
// 客户端 → 服务器: {"type": "interrupt"}
```

### 4.10 本地关键词识别

- [ ] 实现本地关键词匹配（离线可用）
- [ ] 预设 16 个常用指令

```cpp
static const KeywordEntry local_keywords[] = {
    {"开灯",     "device_on:light",      0.8},
    {"关灯",     "device_off:light",     0.8},
    {"开空调",   "device_on:ac",         0.8},
    {"关空调",   "device_off:ac",        0.8},
    {"播放音乐", "music:play",           0.7},
    {"暂停音乐", "music:pause",          0.7},
    {"下一首",   "music:next",           0.7},
    {"音量大",   "volume:up",            0.7},
    {"音量小",   "volume:down",          0.7},
    {"回家模式", "scene:home",           0.8},
    {"睡眠模式", "scene:sleep",          0.8},
    {"离家模式", "scene:leave",          0.8},
    {"几点了",   "query:time",           0.8},
    {"天气怎么样","query:weather",       0.7},
    {"导航回家", "nav:go_home",          0.8},
    {"停止导航", "nav:stop",             0.8},
};
```

### 4.11 对话详情页面

- [ ] 设计 CHAT_DETAIL 页面 UI
- [ ] 实现对话历史管理
- [ ] 实现清空对话功能
- [ ] 实现导出对话功能

---

## 文件清单

| 文件 | 操作 | 说明 |
|------|------|------|
| `main/modules/ui_manager.cpp` | 修改 | 实现 AI_CHAT 页面 |
| `main/modules/voice_manager.hpp` | 新建 | 语音管理器头文件 |
| `main/modules/voice_manager.cpp` | 新建 | 语音管理器实现 |
| `main/modules/websocket_client.hpp` | 新建 | WebSocket 客户端头文件 |
| `main/modules/websocket_client.cpp` | 新建 | WebSocket 客户端实现 |
| `main/modules/opus_codec.hpp` | 新建 | Opus 编解码头文件 |
| `main/modules/opus_codec.cpp` | 新建 | Opus 编解码实现 |
| `main/modules/vad_detector.hpp` | 新建 | VAD 检测器头文件 |
| `main/modules/vad_detector.cpp` | 新建 | VAD 检测器实现 |

---

## 验证标准

- [ ] 可以录音并显示波形
- [ ] 可以识别语音并显示文本
- [ ] 可以与 AI 对话并显示回复
- [ ] TTS 可以播报 AI 回复
- [ ] 支持打断机制
- [ ] 本地关键词识别可用
- [ ] 对话历史可以查看

---

## 流式对话时序

```
时间轴: ─────────────────────────────────────────────────→

用户:   [开始说话──────────────────────]
         │
ASR:     │ [流式识别────────────────→]
         │  ├─ "今天"                │
         │  ├─ "今天天气"            │
         │  └─ "今天天气怎么样"      │
         │                           │
LLM:     │    │ [流式生成───────────→│]
         │    │  ├─ "今天"           │
         │    │  ├─ "今天上海"       │
         │    │  └─ "今天上海晴天"   │
         │    │                      │
TTS:     │    │    │ [流式合成+播放─→│]
         │    │    │  ├─ "今天"      │
         │    │    │  ├─ "上海"      │
         │    │    │  └─ "晴天"      │

延迟:    0ms  200ms 400ms 600ms 800ms
         ↑
         用户说完到开始播放: ~600ms
```
