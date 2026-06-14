# 构建经验记录

## 环境要求

- ESP-IDF **v5.5.4** (v5.4 不兼容，brookesia 组件要求 idf >=5.5)
- Python 环境: `/home/fanc/.espressif/python_env/idf5.5_py3.12_env`

## 正确的构建命令

```bash
export IDF_PATH=/home/fanc/.espressif/v5.5.4/esp-idf
export IDF_PYTHON_ENV_PATH=/home/fanc/.espressif/python_env/idf5.5_py3.12_env
export PATH=$IDF_PYTHON_ENV_PATH/bin:$PATH
source $IDF_PATH/export.sh

cd examples/agent/ai_companion_home_panel
idf.py set-target esp32s3
idf.py build
```

## IDF v5.5 组件名变更 (踩坑记录)

| v5.4 | v5.5 | 说明 |
|------|------|------|
| `esp_tls` | `esp-tls` | 改名，CMakeLists 中用 `esp-tls` |
| `cJSON` | 移至组件管理器 | 依赖 `espressif__cjson`，不在 PRIV_REQUIRES 中 |

## 组件依赖问题

**brookesia_agent_openai** 缺少 `esp_timer` 依赖：

```bash
# 临时修复
sed -i 's/PRIV_REQUIRES/PRIV_REQUIRES esp_timer/' \
  managed_components/espressif__brookesia_agent_openai/CMakeLists.txt
```

## Kconfig 配置注意事项

CONFIG 宏需要三处对齐：
1. `Kconfig.projbuild` - 定义菜单和默认值
2. `sdkconfig.defaults` - 构建默认值
3. `config.hpp` - `#include "sdkconfig.h"` + `#define` 映射

**常见错误**: `CONFIG_EXAMPLE_WIFI_SSID was not declared`
- 原因: sdkconfig.defaults 中缺少对应配置项
- 解决: 确保 sdkconfig.defaults 包含所有 Kconfig 定义的默认值

## 前向声明技巧

当应用模块需要调用板级驱动函数但不想引入板级组件依赖时：

```cpp
// sensor_manager.hpp 中用前向声明
extern "C" {
typedef struct {
    bool has_percentage; uint8_t percentage;
    // ... 按需列出字段
} bq27220_battery_state_t;
extern int bq27220_get_battery_state(void *handle, bq27220_battery_state_t *state);
}
```

这样主应用无需依赖板级 custom 组件即可编译。

## 今天的成果

- 板级驱动 3 个 (BQ27220/QMI8658/PCF85063)
- 应用模块 6 个 (sensor/home/ai/wifi/ui/music)
- 大模型 5 个提供商 (OpenAI/Anthropic/Coze/小智/本地)
- 文档 12 个
- CMake 配置通过，编译到 2518/2525 (卡在 Kconfig 宏生成)
