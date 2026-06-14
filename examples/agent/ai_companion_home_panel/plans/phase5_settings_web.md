# 阶段五：设置页面 + Web 配置

> 预计时间: 4-5 天
> 前置依赖: 阶段一（基础架构）

---

## 目标

实现设置页面和 Web 配置功能，支持统一配置文件管理、WiFi 扫描连接、AI 模型配置、Web 配置页面。

---

## 任务清单

### 5.1 统一配置管理器

- [ ] 创建 config_manager.hpp/cpp
- [ ] 定义配置文件结构（JSON 格式）
- [ ] 实现配置加载/保存
- [ ] 实现配置读取/修改
- [ ] 实现配置变更回调

```cpp
class ConfigManager {
public:
    static ConfigManager& get_instance();
    
    // 加载/保存
    bool load();
    bool save();
    bool reset_to_default();
    
    // 读取
    std::string get_string(const std::string& path, const std::string& default_val = "");
    int get_int(const std::string& path, int default_val = 0);
    bool get_bool(const std::string& path, bool default_val = false);
    
    // 修改
    bool set_string(const std::string& path, const std::string& value);
    bool set_int(const std::string& path, int value);
    bool set_bool(const std::string& path, bool value);
    
    // 批量更新
    bool update_from_json(const std::string& json_str);
    std::string export_json();
};
```

### 5.2 配置文件结构

```json
{
  "version": 1,
  "device": {
    "name": "AI_Companion",
    "timezone": "Asia/Shanghai",
    "language": "zh-CN",
    "auto_off_screen": 300,
    "low_battery_threshold": 10
  },
  "wifi": {
    "ssid": "",
    "password": "",
    "auto_connect": true,
    "ap_ssid": "XiaoZhi_XXXX",
    "ap_password": "12345678"
  },
  "bluetooth": {
    "enabled": true,
    "device_name": "AI_Companion_XXXX"
  },
  "ai": {
    "provider": "openai",
    "openai": {
      "api_key": "",
      "model": "gpt-3.5-turbo",
      "base_url": "https://api.openai.com/v1"
    },
    "baidu": { "api_key": "", "secret_key": "" },
    "xunfei": { "app_id": "", "api_key": "", "api_secret": "" },
    "coze": { "bot_id": "", "api_key": "" }
  },
  "voice": {
    "asr": { "engine": "baidu", "baidu": { "app_id": "", "api_key": "", "secret_key": "" } },
    "tts": { "engine": "edge", "edge": { "voice": "zh-CN-XiaoxiaoNeural", "rate": 1.0 } },
    "input_volume": 80,
    "output_volume": 80
  },
  "smart_home": {
    "mqtt": { "broker": "", "port": 1883, "username": "", "password": "" }
  },
  "display": { "brightness": 80 },
  "audio": { "music_volume": 70 }
}
```

### 5.3 设置页面布局

- [ ] 设计 SETTINGS 页面 UI
```
┌────────────────────────────┐
│  ⚙️ 设置            ← 返回 │
├────────────────────────────┤
│  📶 WiFi                  │
│  📡 蓝牙                  │
│  🤖 AI 模型               │
│  🔊 音量                  │
│  💡 亮度                  │
│  🌐 Web 配置              │
│  ℹ️ 关于                  │
└────────────────────────────┘
```

- [ ] 实现 SETTINGS 页面绘制
- [ ] 实现菜单项点击事件
- [ ] 实现滑块控件（音量、亮度）

### 5.4 Web 服务器

- [ ] 创建 web_server.hpp/cpp
- [ ] 实现 HTTP 服务器初始化
- [ ] 实现 RESTful API 端点

```cpp
class WebServer {
public:
    bool init(uint16_t port = 80);
    void start();
    void stop();
    
    // API 端点
    // GET  /api/config          - 获取配置
    // POST /api/config          - 更新配置
    // GET  /api/wifi/scan       - 扫描 WiFi
    // POST /api/wifi/connect    - 连接 WiFi
    // POST /api/wifi/disconnect - 断开 WiFi
    // POST /api/wifi/ap         - 开启/关闭热点
    // GET  /api/status          - 设备状态
    // POST /api/restart         - 重启设备
    // POST /api/reset           - 恢复出厂设置
    // POST /api/ota             - OTA 更新
    // GET  /api/logs            - 获取日志
};
```

### 5.5 Web 前端页面

- [ ] 创建 Web 前端资源（HTML/CSS/JS）
- [ ] 实现响应式设计（适配手机/电脑）
- [ ] 实现 WiFi 配置页面
  - [ ] 扫描附近网络
  - [ ] 连接/断开 WiFi
  - [ ] 开启热点
- [ ] 实现 AI 模型配置页面
  - [ ] OpenAI API Key、模型、API 地址
  - [ ] 百度文心 API Key、Secret Key
  - [ ] 讯飞星火 APP ID、API Key、API Secret
  - [ ] Coze Bot ID、API Key
  - [ ] 测试连接功能
- [ ] 实现语音配置页面
  - [ ] ASR 引擎选择
  - [ ] TTS 引擎选择、语音、语速、音调
  - [ ] 测试语音功能
- [ ] 实现智能家居配置页面
  - [ ] MQTT 服务器配置
  - [ ] 测试连接功能
- [ ] 实现蓝牙配置页面
- [ ] 实现系统配置页面
  - [ ] 设备名称、时区、语言
  - [ ] 自动息屏、低功耗阈值
  - [ ] 保存/恢复默认/重启设备
- [ ] 实现设备信息页面
  - [ ] 版本、IP、电量、运行时间
  - [ ] 导出日志、OTA 更新

### 5.6 热点模式

- [ ] 实现 WiFi AP 模式
- [ ] 实现 Captive Portal（自动弹出配置页面）
- [ ] 实现 DNS 劫持

### 5.7 WiFi 扫描

- [ ] 实现 WiFi 扫描 API
- [ ] 返回网络列表（SSID、信号强度、加密方式）
- [ ] 实现连接/断开功能

---

## 文件清单

| 文件 | 操作 | 说明 |
|------|------|------|
| `main/modules/ui_manager.cpp` | 修改 | 实现 SETTINGS 页面 |
| `main/modules/config_manager.hpp` | 新建 | 配置管理器头文件 |
| `main/modules/config_manager.cpp` | 新建 | 配置管理器实现 |
| `main/modules/web_server.hpp` | 新建 | Web 服务器头文件 |
| `main/modules/web_server.cpp` | 新建 | Web 服务器实现 |
| `web/index.html` | 新建 | Web 配置页面主页 |
| `web/style.css` | 新建 | 样式文件 |
| `web/script.js` | 新建 | 脚本文件 |

---

## 验证标准

- [ ] 配置文件可以正确加载/保存
- [ ] 设置页面菜单项可以点击
- [ ] Web 配置页面可以访问
- [ ] WiFi 扫描可以返回网络列表
- [ ] AI 模型配置可以保存
- [ ] 配置修改后立即生效
- [ ] 热点模式可以自动弹出配置页面

---

## Web 页面截图

```
┌─────────────────────────────────────────────────────────────┐
│                    🤖 AI 伴侣配置                           │
├─────────────────────────────────────────────────────────────┤
│                                                             │
│  📶 WiFi 配置                                              │
│  ├─ 当前状态: 已连接 - MyWiFi (192.168.31.100)             │
│  ├─ [扫描附近网络]                                         │
│  └─ [连接]  [断开]  [开启热点]                             │
│                                                             │
│  🤖 AI 模型配置                                            │
│  ├─ 模型提供商: [OpenAI ▼]                                 │
│  ├─ API Key: [sk-____________________________]             │
│  ├─ 模型: [GPT-3.5-turbo ▼]                               │
│  └─ [测试连接]  [保存]                                     │
│                                                             │
│  🎤 语音配置                                               │
│  ├─ ASR 引擎: [百度 ASR ▼]                                 │
│  ├─ TTS 引擎: [Edge TTS ▼]                                │
│  └─ [测试语音]  [保存]                                     │
│                                                             │
│  ⚙️ 系统配置                                               │
│  ├─ 设备名称: [AI_Companion]                               │
│  ├─ 时区: [Asia/Shanghai ▼]                                │
│  └─ [保存]  [恢复默认]  [重启设备]                         │
│                                                             │
└─────────────────────────────────────────────────────────────┘
```
