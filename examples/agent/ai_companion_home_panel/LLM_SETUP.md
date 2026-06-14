# 大模型接入指南

## 所有可配置项一览

运行 `idf.py menuconfig` 后进入 `AI Companion Configuration`：

```
AI Companion Configuration
├── WiFi Settings
│   ├── WiFi SSID                          string  (默认 your_wifi_ssid)
│   └── WiFi Password                      string  (默认 your_wifi_password)
│
├── AI Provider Settings
│   ├── AI Provider                        choice   [Local|OpenAI|Anthropic|Coze|XiaoZhi]
│   │
│   │  ── 通用 ──
│   ├── Max Tokens (response length)       int      (默认 256, 范围 64-4096)
│   └── Temperature (x10)                  int      (默认 7 = 0.7, 范围 0-20)
│   │
│   │  ── OpenAI / 兼容接口 ──
│   ├── API Key                            string   (sk-xxx)
│   ├── Model                              string   (默认 gpt-3.5-turbo)
│   └── API URL                            string   ← 可配置
│       (默认 https://api.openai.com/v1/chat/completions)
│   │
│   │  ── Anthropic (Claude) ──
│   ├── API Key                            string   (sk-ant-xxx)
│   ├── Model                              string   (默认 claude-sonnet-4-20250514)
│   └── API URL                            string   ← 可配置
│       (默认 https://api.anthropic.com/v1/messages)
│   │
│   │  ── Coze ──
│   ├── API Key                            string
│   ├── Bot ID                             string
│   └── API URL                            string   ← 可配置
│       (默认 https://api.coze.cn/v3/chat)
│   │
│   │  ── XiaoZhi ──
│   ├── API Key                            string
│   └── API URL                            string   ← 可配置
│       (默认 https://api.xiaozhi.me/v1/chat)
│
└── AI Personality Settings
    ├── AI Name                            string   (默认 小智)
    └── AI Greeting                        string   (默认 你好！我是小智...)
```

## 为什么需要自定义 API URL？

| 场景 | 说明 |
|------|------|
| **国内代理** | 无法直连 OpenAI/Anthropic 官方 API |
| **企业网关** | 公司统一管理 API Key，通过内部网关转发 |
| **自建服务** | 使用 LocalAI / Ollama / vLLM 等自建推理服务 |
| **兼容服务** | DeepSeek、智谱、通义等使用相同协议的服务 |
| **测试环境** | 指向 mock server 进行调试 |

## 各提供商配置示例

### OpenAI 官方
```
AI Provider: OpenAI / Compatible
API Key:    sk-xxxxxxxxxxxxxxxx
Model:      gpt-3.5-turbo
API URL:    https://api.openai.com/v1/chat/completions
```

### OpenAI 兼容 - DeepSeek
```
AI Provider: OpenAI / Compatible
API Key:    sk-xxxxxxxxxxxxxxxx
Model:      deepseek-chat
API URL:    https://api.deepseek.com/v1/chat/completions
```

### OpenAI 兼容 - 智谱 AI (GLM)
```
AI Provider: OpenAI / Compatible
API Key:    xxxxxxxxxxxxxxxx
Model:      glm-4-flash
API URL:    https://open.bigmodel.cn/api/paas/v4/chat/completions
```

### OpenAI 兼容 - 通义千问
```
AI Provider: OpenAI / Compatible
API Key:    sk-xxxxxxxxxxxxxxxx
Model:      qwen-turbo
API URL:    https://dashscope.aliyuncs.com/compatible-mode/v1/chat/completions
```

### OpenAI 兼容 - Ollama (本地部署)
```
AI Provider: OpenAI / Compatible
API Key:    ollama
Model:      qwen2.5:7b
API URL:    http://192.168.1.100:11434/v1/chat/completions
```

### Anthropic 官方
```
AI Provider: Anthropic (Claude)
API Key:    sk-ant-xxxxxxxxxxxxxxxx
Model:      claude-sonnet-4-20250514
API URL:    https://api.anthropic.com/v1/messages
```

### Anthropic - 通过代理
```
AI Provider: Anthropic (Claude)
API Key:    sk-ant-xxxxxxxxxxxxxxxx
Model:      claude-3-5-sonnet-20241022
API URL:    https://your-proxy.com/v1/messages
```

### Coze
```
AI Provider: Coze
API Key:    pat-xxxxxxxxxxxxxxxx
Bot ID:     xxxxxxxxxxxxxxxx
API URL:    https://api.coze.cn/v3/chat
```

### 本地模式（无需网络）
```
AI Provider: Local (no network)
```

## API 协议差异对照

### OpenAI Chat Completions

```
POST {API_URL}
Headers:
  Authorization: Bearer <api_key>
  Content-Type: application/json

Body:
{
  "model": "gpt-3.5-turbo",
  "max_tokens": 256,
  "temperature": 0.7,
  "messages": [
    {"role": "system", "content": "你是..."},
    {"role": "user", "content": "你好"},
    {"role": "assistant", "content": "你好！"},
    {"role": "user", "content": "讲个笑话"}
  ]
}

Response:
{
  "choices": [{
    "message": {
      "role": "assistant",
      "content": "好的！为什么程序员..."
    }
  }]
}
```

### Anthropic Messages

```
POST {API_URL}
Headers:
  x-api-key: <api_key>
  anthropic-version: 2023-06-01
  Content-Type: application/json

Body:
{
  "model": "claude-sonnet-4-20250514",
  "max_tokens": 256,
  "temperature": 0.7,
  "system": "你是...",            ← 系统提示在这里
  "messages": [
    {"role": "user", "content": "你好"},
    {"role": "assistant", "content": "你好！"},
    {"role": "user", "content": "讲个笑话"}
  ]
}

Response:
{
  "content": [{
    "type": "text",
    "text": "好的！为什么程序员..."
  }],
  "stop_reason": "end_turn"
}
```

## Claude 可用模型

| 模型 ID | 说明 | 速度 | 价格 |
|---------|------|------|------|
| `claude-sonnet-4-20250514` | Claude Sonnet 4 | 中 | 中 |
| `claude-3-5-sonnet-20241022` | Claude 3.5 Sonnet v2 | 中 | 中 |
| `claude-3-5-haiku-20241022` | Claude 3.5 Haiku | 快 | 低 |

## 编译运行

```bash
idf.py set-target esp32s3
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor
```

## 启动日志示例

```
I (xxx) Main: AI Provider: Anthropic (Claude)
I (xxx) Main: Model: claude-sonnet-4-20250514
I (xxx) Main: API URL: https://api.anthropic.com/v1/messages
I (xxx) Main: Max tokens: 256, Temperature: 0.7
I (xxx) AIInteract: Configuring AI provider: Anthropic
I (xxx) AIInteract:   Model: claude-sonnet-4-20250514
I (xxx) AIInteract:   URL  : https://api.anthropic.com/v1/messages
```

## 常见问题

| 问题 | 解决 |
|------|------|
| HTTP 401 | API Key 错误 |
| HTTP 403 | 账户欠费或无权限 |
| HTTP 404 | API URL 路径错误 |
| HTTP 429 | 频率限制，降低请求频率 |
| 超时 | 网络问题，检查 WiFi 和 URL |
| 响应慢 | 换更快的模型（如 haiku） |
