# AI 伴侣 + 智能家居面板

## 功能特性

- **AI 语音对话**：支持 OpenAI、Coze、小智 等大模型
- **智能家居控制**：灯光、空调、风扇等设备控制
- **情感表达**：9种情感状态的动画显示
- **传感器集成**：IMU计步、RTC时间、电池监控
- **WiFi 连接**：自动连接网络，支持云端AI

## 快速开始

### 1. 配置 WiFi 和 AI

运行 `idf.py menuconfig` 进入配置菜单：

```
idf.py menuconfig
```

找到 `AI Companion Configuration` 菜单：

#### WiFi 设置
- `WiFi SSID`: 你的 WiFi 名称
- `WiFi Password`: 你的 WiFi 密码

#### AI 提供商设置
选择 AI 提供商：
- **Local**: 本地简单回复（无需网络）
- **OpenAI**: 使用 OpenAI API（需要 API Key）
- **Coze**: 使用 Coze API（需要 API Key）
- **XiaoZhi**: 使用小智 API（需要 API Key）

如果选择 OpenAI：
- `OpenAI API Key`: 输入你的 API Key
- `OpenAI Model`: 选择模型（默认 gpt-3.5-turbo）
- `OpenAI API URL`: API 地址（默认官方地址）

### 2. 编译

```bash
idf.py set-target esp32s3
idf.py build
```

### 3. 烧录运行

```bash
idf.py -p /dev/ttyUSB0 flash monitor
```

## 获取 OpenAI API Key

1. 访问 https://platform.openai.com/
2. 注册/登录账号
3. 进入 API Keys 页面
4. 创建新的 API Key
5. 复制 Key 并在 menuconfig 中配置

## 使用兼容 API

如果无法访问 OpenAI 官方 API，可以使用兼容的第三方 API：

### 修改 API URL
在 menuconfig 中将 `OpenAI API URL` 修改为：
- 国内代理：`https://your-proxy.com/v1/chat/completions`
- 其他兼容服务

### 修改模型名称
根据服务商支持的模型修改 `OpenAI Model`

## 语音命令

| 命令 | 功能 |
|------|------|
| 你好/嗨 | 打招呼 |
| 开灯/关灯 | 控制灯光 |
| 开空调/关空调 | 控制空调 |
| 回家模式 | 启动回家场景 |
| 睡觉 | 启动睡眠场景 |
| 几点 | 查询时间 |
| 电量 | 查询电量 |

## 项目结构

```
main/
├── main.cpp                # 主程序
├── config.hpp              # 配置文件
├── Kconfig.projbuild       # 菜单配置
└── modules/
    ├── sensor_manager      # 传感器管理
    ├── home_control        # 智能家居控制
    ├── ai_interaction      # AI 交互（支持大模型）
    ├── ui_manager          # UI 管理
    └── wifi_manager        # WiFi 管理
```

## AI 对话示例

配置好 OpenAI 后，可以进行自然对话：

```
用户: 今天天气怎么样？
小智: 抱歉，我暂时无法获取实时天气信息。建议你查看手机天气应用哦！

用户: 给我讲个笑话
小智: 好的！为什么程序员总是分不清万圣节和圣诞节？因为 Oct 31 = Dec 25 😄

用户: 我有点难过
小智: 别难过，我会一直陪着你的。有什么想聊的吗？❤️

用户: 开灯
小智: 好的，已经帮你开灯啦！
```

## 配置示例

### 使用 OpenAI 官方 API
```
AI Provider: OpenAI
API Key: sk-xxxxxxxxxxxxxxxxxxxx
Model: gpt-3.5-turbo
API URL: https://api.openai.com/v1/chat/completions
```

### 使用国内代理
```
AI Provider: OpenAI
API Key: your-proxy-key
Model: gpt-3.5-turbo
API URL: https://api.your-proxy.com/v1/chat/completions
```

### 使用本地模式（无需网络）
```
AI Provider: Local
```

## 故障排除

### WiFi 连接失败
- 检查 SSID 和密码是否正确
- 确认 WiFi 信号强度
- 查看日志中的错误信息

### AI 无响应
- 检查 API Key 是否正确
- 确认网络连接正常
- 检查 API URL 是否可访问
- 查看日志中的 HTTP 错误

### 编译错误
- 确保 ESP-IDF 版本 >= 5.3
- 运行 `idf.py fullclean` 后重新编译
- 检查依赖组件是否完整

## 扩展功能

### 添加新设备
编辑 `modules/home_control.cpp`：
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

### 修改 AI 性格
编辑 `main.cpp`：
```cpp
personality.name = "小助手";
personality.greeting = "嗨！我是你的智能助手！";
```

### 添加自定义命令
在 `ai_interaction.cpp` 的 `process_with_local_ai()` 中添加：
```cpp
if (input.find("你的命令") != std::string::npos) {
    return "你的回复";
}
```

## 技术支持

- ESP-Brookesia 文档: https://docs.espressif.com/projects/esp-brookesia
- OpenAI API 文档: https://platform.openai.com/docs
- ESP-IDF 文档: https://docs.espressif.com/projects/esp-idf

## 许可证

Apache-2.0
