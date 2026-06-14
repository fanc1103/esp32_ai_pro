# 阶段七：离线 TTS

> 预计时间: 2-3 天
> 前置依赖: 阶段一（基础架构）

---

## 目标

实现离线 TTS 语音合成功能，支持预录音频拼接，用于导航播报、AI 回复、系统通知。

---

## 任务清单

### 7.1 TTS 管理器

- [ ] 创建 tts_manager.hpp/cpp
- [ ] 实现 TTSManager 类

```cpp
class TTSManager {
public:
    bool init(const std::string& audio_base_path);
    
    // 播放文本（自动解析并拼接音频）
    bool speak(const std::string& text);
    
    // 播放导航提示
    bool speak_navigation(uint16_t distance, uint8_t action);
    
    // 播放 AI 回复
    bool speak_ai_reply(const std::string& reply);
    
    // 播放系统通知
    bool speak_notification(const std::string& type);
    
    // 停止播放
    void stop();
    
    // 设置音量 (0-100)
    void set_volume(uint8_t volume);
    
    // 检查是否正在播放
    bool is_playing() const;
};
```

### 7.2 预录音频库

- [ ] 准备导航语音片段

```
/sdcard/tts/navigation/
├── go_straight.wav     # "直行"
├── turn_left.wav       # "左转"
├── turn_right.wav      # "右转"
├── arrive.wav          # "到达目的地"
├── distance_100.wav    # "100米"
├── distance_200.wav    # "200米"
├── distance_500.wav    # "500米"
├── distance_1km.wav    # "1公里"
├── front.wav           # "前方"
├── after.wav           # "经过"
└── ...
```

- [ ] 准备通用语音片段

```
/sdcard/tts/common/
├── hello.wav           # "你好"
├── ok.wav              # "好的"
├── sorry.wav           # "抱歉"
├── battery_low.wav     # "电量低"
├── charging.wav        # "正在充电"
├── wifi_connected.wav  # "WiFi已连接"
├── wifi_disconnected.wav # "WiFi已断开"
└── ...
```

- [ ] 准备 AI 回复语音片段

```
/sdcard/tts/ai_reply/
├── thinking.wav        # "让我想想"
├── done.wav            # "完成了"
├── error.wav           # "出错了"
├── not_understand.wav  # "抱歉，我没听清"
├── please_repeat.wav   # "请再说一遍"
└── ...
```

### 7.3 音频格式

- [ ] 定义音频格式标准

```
格式: WAV (PCM)
采样率: 16000 Hz
位深: 16-bit
声道: 单声道 (Mono)
文件大小: 约 10-50 KB/条（1-3秒）
```

### 7.4 文本解析

- [ ] 实现文本解析（将文本拆分为音频片段）
- [ ] 实现数字解析（"500" → "五百" 或 "500米"）
- [ ] 实现单位解析（"km" → "公里"）

```cpp
// 文本解析示例
"前方 500 米左转" → ["front.wav", "distance_500.wav", "turn_left.wav"]
"电量低，请充电" → ["battery_low.wav"]
"好的，已为您开启客厅灯" → ["ok.wav", "light_on.wav"]
```

### 7.5 音频拼接

- [ ] 实现多个 WAV 文件拼接
- [ ] 实现拼接时的间隔处理
- [ ] 实现拼接后的音频播放

```cpp
// 音频拼接
std::vector<uint8_t> concat_audio(const std::vector<std::string>& files) {
    std::vector<uint8_t> result;
    for (const auto& file : files) {
        auto data = read_wav_file(file);
        result.insert(result.end(), data.begin(), data.end());
        // 添加 50ms 间隔
        result.insert(result.end(), 800, 0);  // 16kHz * 0.05s * 16bit/8 = 800 bytes
    }
    return result;
}
```

### 7.6 音频播放

- [ ] 实现 I2S DAC 播放
- [ ] 实现 ES8311 初始化
- [ ] 实现功放控制（GPIO9）
- [ ] 实现播放队列管理

```cpp
class AudioPlayer {
public:
    bool init();
    void play(const int16_t* data, int samples);
    void stop();
    bool is_playing() const;
    
    // 播放回调
    using PlayCallback = std::function<void()>;
    void set_complete_callback(PlayCallback cb);
};
```

### 7.7 导航播报集成

- [ ] 实现导航语音播报
- [ ] 实现自动播报逻辑（距离路口 500 米、100 米时）

```cpp
void speak_navigation(uint16_t distance, uint8_t action) {
    std::vector<std::string> clips;
    
    clips.push_back("front.wav");
    
    if (distance >= 1000) {
        clips.push_back("distance_1km.wav");
    } else if (distance >= 500) {
        clips.push_back("distance_500.wav");
    } else if (distance >= 200) {
        clips.push_back("distance_200.wav");
    } else if (distance >= 100) {
        clips.push_back("distance_100.wav");
    }
    
    switch (action) {
        case 0: clips.push_back("go_straight.wav"); break;
        case 1: clips.push_back("turn_left.wav"); break;
        case 2: clips.push_back("turn_right.wav"); break;
        case 3: clips.push_back("arrive.wav"); break;
    }
    
    speak(clips);
}
```

### 7.8 AI 回复播报集成

- [ ] 实现 AI 回复语音播报
- [ ] 实现常用回复预录音频

### 7.9 系统通知播报

- [ ] 实现系统通知语音播报
- [ ] 预设通知语音

```cpp
void speak_notification(const std::string& type) {
    if (type == "battery_low") {
        speak("battery_low.wav");
    } else if (type == "wifi_connected") {
        speak("wifi_connected.wav");
    } else if (type == "charging") {
        speak("charging.wav");
    }
}
```

---

## 文件清单

| 文件 | 操作 | 说明 |
|------|------|------|
| `main/modules/tts_manager.hpp` | 新建 | TTS 管理器头文件 |
| `main/modules/tts_manager.cpp` | 新建 | TTS 管理器实现 |
| `/sdcard/tts/navigation/` | 新建 | 导航语音片段 |
| `/sdcard/tts/common/` | 新建 | 通用语音片段 |
| `/sdcard/tts/ai_reply/` | 新建 | AI 回复语音片段 |

---

## 验证标准

- [ ] TTS 管理器初始化成功
- [ ] 预录音频文件可以加载
- [ ] 文本解析正确
- [ ] 音频拼接正确
- [ ] 音频播放正常
- [ ] 导航播报可以播放
- [ ] AI 回复可以播报
- [ ] 系统通知可以播报

---

## 音频录制建议

```
录音环境: 安静环境
录音设备: 专业麦克风或高质量手机
录音格式: WAV, 16kHz, 16bit, Mono
录音时长: 每条 1-3 秒
录音音量: 适中，不要过大或过小
```
