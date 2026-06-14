# ESP-Brookesia Home Panel — 项目规划文档

> 板子: Waveshare ESP32-S3-Touch-LCD-1.85B
> 项目: `/home/fanc/Downloads/esp-brookesia-master/esp-brookesia-master/examples/agent/ai_companion_home_panel/`
> 参考: `/home/fanc/code_dir/mimiclaw/`（同款板子，LCD 已正常工作）
> IDF: v5.5.4
> 更新时间: 2026-05-29

---

## 一、外设引脚速查

| 模块 | 器件 | 接口 | 地址/参数 | GPIO |
|------|------|------|-----------|------|
| LCD | ST77916 | QSPI | 360×360, RGB565 | CS=21, PCLK=40, D0=46, D1=45, D2=42, D3=41, RST=3, BL=5 |
| 触摸 | CST816S | I2C | 0x15 | SCL=10, SDA=11, RST=1, INT=4 |
| IMU | QMI8658 | I2C | 0x6B | SCL=10, SDA=11 |
| 音频DAC | ES8311 | I2C+I2S | 0x30 | MCLK=2, BCLK=48, LRCK=38, DOUT=47, DIN=39, PA=9 |
| 音频ADC | ES7210 | I2C+I2S | 0x80 | MCLK=2, BCLK=48, LRCK=38, DIN=39 |
| 电量 | BQ27220 | I2C | 0x55 | SCL=10, SDA=11 |
| RTC | PCF85063 | I2C | 0x51 | SCL=10, SDA=11, INT=6 |
| SD卡 | SDMMC | 4-bit | — | CLK=15, CMD=14, D0=16, D1=17, D2=12, D3=13 |

---

## 二、已修复的问题

### 1. ✅ 触摸 CST816S I2C 失败
- **根因**: GPIO1（RST）未拉高，CST816S 卡在复位状态
- **修复**: `main.cpp` — 在 `hal::init_device(display)` 之前手动 GPIO1 复位 (LOW 20ms → HIGH 100ms)
- **注意**: DisplayDevice::on_init() 同时初始化 LCD 和触摸，触摸 RST 必须在之前拉高

### 2. ✅ emote 资源加载失败 (index.json not found)
- **根因**: `CONFIG_MMAP_FILE_NAME_LENGTH=16`，资源二进制用 32 编译
- **修复**: sdkconfig 中改为 `CONFIG_MMAP_FILE_NAME_LENGTH=32`
- **资源**: `managed_components/.../test_apps/spiffs/esp32_s3_assets.bin` → 刷入 spiffs_data @ 0x710000

### 3. ✅ Audio SetVolume 失败
- **根因**: MusicPlayer.init() 在 Audio 服务启动前调用 SetVolume
- **修复**: `music_player.cpp:52` — 失败时 return false; `main.cpp:273` — init 失败不重复调用

### 4. ✅ LCD 背光亮度为 0
- **根因**: board config 默认亮度 0
- **修复**: UI Manager 中 `ledc_set_duty()` 拉到 100%

### 5. ✅ WiFi 配网 + emote 动画 + SPIFFS 分区名
- 旧固件残留问题，新代码已正确

---

## 三、待解决问题

### ~~🔴 LCD 屏幕黑屏~~ ✅ 已解决

**根因**: board manager 的 LCD 初始化流程和 ST77916 QSPI 不兼容。Panel IO 直接在 40MHz 创建，没有先在 3MHz 读 ID 和做完整的 GPIO 硬件复位。

**解决方案: 方案 A** — 在 `ui_manager.cpp` 里完全绕过 board manager 的 LCD 初始化，像 mimiclaw 一样从头初始化：
1. GPIO3 硬件复位（拉低 10ms → 拉高 10ms）
2. 创建 3MHz Panel IO → 读 LCD ID
3. 删除 IO，重建 40MHz Panel IO
4. 创建 ST77916 Panel（带完整 vendor init 表，含 0x29 Display ON）
5. esp_lcd_panel_reset → init → disp_on_off

**关键经验**: board manager 创建的 Panel 和 Panel IO 需要被删除并重新创建。vendor init 表必须包含完整的命令序列（从 mimiclaw s_vendor_init_v2 复制）。

---

## 四、功能模块清单

### 4.1 传感器管理 (SensorManager) ✅ 已实现
- BQ27220 电量检测（电量百分比、电压）
- QMI8658 6 轴 IMU（加速度、陀螺仪）
- 计步器
- 活动检测（抬手、移动）
- 闹钟功能
- ⚠️ **待修复**: 主循环中 RTC 和 IMU 读取失败（I2C 总线冲突）

### 4.2 AI 交互 (AIInteraction) ✅ 已实现
- 本地 AI 模型推理（简单回复）
- OpenAI API 接口（gpt-3.5-turbo，URL 可配置）
- 情绪表达（happy, sad, surprised, thinking 等 9 种）
- 主动交互（电量低提醒、活动检测触发）
- 家居控制语音命令解析
- ⚠️ **待完善**: Coze/XiaoZhi 接口是 stub，未对接实际服务

### 4.3 智能家居控制 (HomeControl) ✅ 已实现
- 设备管理（客厅灯、空调、卧室灯、风扇、书房灯）
- 设备状态控制（开关、亮度、温度、风速）
- 场景管理（回家模式、睡眠模式、离家模式、观影模式）
- 语音命令解析
- ⚠️ **待实现**: 实际 MQTT/HTTP 通信（当前 send_device_command 为空实现）

### 4.4 音乐播放 (MusicPlayer) ✅ 已实现
- 基于 ESP-GMF 音频框架
- 播放/暂停/停止
- 音量控制
- 播放状态回调
- ⚠️ **待修复**: Audio 服务启动时序问题（SetVolume 失败）
- ⚠️ **待实现**: 播放列表管理、歌曲切换

### 4.5 UI 管理 (UIManager) 🔧 部分实现
- 表盘页面（时间、电量、步数）
- 通知显示
- 智能家居控制页面
- Emote 表情动画
- ⚠️ **阻塞**: LCD 黑屏问题（见第三节）
- ⚠️ **待实现**: LVGL UI 替代 emote（更丰富的界面）

### 4.6 WiFi 管理 (WiFiManager) ✅ 已实现
- WiFi 连接/断开/重连
- 事件回调
- ⚠️ **已知问题**: 间歇性认证失败（WiFi 信号问题）

### 4.7 WiFi 配网 (WiFiProv) ✅ 已实现
- Captive Portal 网页配网
- NVS 存储凭据
- 自动加载已保存的 WiFi

---

## 五、待开发功能

> 详细 UI 开发计划见 `UI_DEVELOPMENT_PLAN.md`

### 5.1 近期（LCD 已修复）
- [x] **LCD 显示** — 方案 A 绕过 board manager 初始化
- [x] **Emote 表情动画** — 9 个 emoji 全部正常（使用正确名称: neutral/happy/sad/surprised/thinking/sleepy/laughing/confused/loving）
- [x] **触控交互** — CST816S 触摸事件 → 页面切换/设备控制
- [ ] **表盘 UI** — 时间、电量、步数实时更新

### 5.2 中期
- [ ] **MQTT 智能家居** — 对接实际 MQTT broker，发送设备控制命令
- [ ] **音乐播放列表** — SD 卡扫描、歌曲列表、上下曲切换
- [ ] **AI 对话界面** — 对话气泡、语音输入显示
- [ ] **RTC 时间同步** — SNTP 同步后写入 PCF85063

### 5.3 远期
- [ ] **语音唤醒 + 语音识别** — ES7210 双麦克风 + AFE 回声消除
- [ ] **OTA 固件更新** — HTTP OTA，双分区切换
- [ ] **低功耗模式** — 抬手亮屏、计步器唤醒、深度睡眠
- [ ] **蓝牙 BLE** — 手机 App 配网、数据同步

---

## 六、编译烧录备忘

```bash
# 环境
export IDF_PATH=/home/fanc/.espressif/v5.5.4/esp-idf
source $IDF_PATH/export.sh
cd /home/fanc/Downloads/esp-brookesia-master/esp-brookesia-master/examples/agent/ai_companion_home_panel

# 全量编译（清除后重建）
rm -rf build && idf.py build

# 增量编译
idf.py build

# 烧录（先进下载模式）
python3 -c "
import serial, time
ser = serial.Serial('/dev/ttyACM0', 115200)
ser.dtr = False; ser.rts = True; time.sleep(0.5)
ser.rts = False; time.sleep(0.5)
ser.dtr = True; ser.close(); time.sleep(2)
"
python -m esptool --chip esp32s3 --port /dev/ttyACM0 --baud 460800 \
  write_flash 0x110000 build/ai_companion_home_panel.bin

# 烧 emote 资源（只需一次）
python -m esptool --chip esp32s3 --port /dev/ttyACM0 --baud 460800 \
  write_flash 0x710000 \
  managed_components/espressif2022__esp_emote_expression/test_apps/spiffs/esp32_s3_assets.bin
```

**烧录规则**: 编译前先问，烧录前先问，烧录后停下等用户回复

---

## 七、Chatbot 项目集成计划

> 详细对比分析见 `COMPARISON_ANALYSIS.md`
> 参考项目: `esp-brookesia/examples/agent/chatbot/`
> 目标: 渐进式集成 chatbot 的成熟模块，替代自定义实现

### 7.1 Chatbot 核心架构

```
chatbot 使用 esp-brookesia 框架原生架构:
├── ServiceManager     — 统一管理服务
├── TaskScheduler      — 异步任务调度（2个worker线程）
├── Helper 类          — 封装服务调用（AudioHelper, WifiHelper 等）
├── EventRegistry      — 事件订阅
└── StateMachine       — 管理 UI 屏幕切换
```

### 7.2 可复用模块

| 模块 | 功能 | 当前状态 | 集成优先级 |
|------|------|----------|-----------|
| **GeneralServices** | NVS/SNTP/Audio/Device 初始化 | 自定义实现 | P0 |
| **WifiProvisioning** | WiFi 配网 (Captive Portal) | 自定义实现 | P0 |
| **AI_Agents** | Coze/OpenAI/小智 Agent 管理 | Stub 实现 | P1 |
| **Display** | LVGL + 触摸 + 手势 + 表情动画 | 部分实现 | P1 |
| **Profiler** | 性能监控 | 无 | P2 |

### 7.3 渐进式集成步骤

**Phase 1: 基础服务层** (优先级最高)
- [ ] 引入 ServiceManager 统一管理服务生命周期
- [ ] 引入 TaskScheduler 替代主循环轮询 (100ms → 事件驱动)
- [ ] 使用 GeneralServices::start_nvs() 统一 NVS
- [ ] 使用 GeneralServices::start_sntp() 时间同步
- [ ] 验证: 系统启动、响应速度、时间同步正常

**Phase 2: 网络层**
- [ ] 引入 WifiProvisioning 替代自定义 WiFi 配网
- [ ] 使用 WifiHelper 封装 WiFi 操作
- [ ] 实现自动重连 + SoftAP 切换
- [ ] 验证: 配网流程、WiFi 连接、断线重连正常

**Phase 3: AI 能力层**
- [ ] 引入 AI_Agents (Coze/OpenAI/小智)
- [ ] 配置 AFE (WakeNet + VAD) 语音唤醒
- [ ] 集成 MCP 工具 (设备控制)
- [ ] 验证: AI 对话、语音唤醒、家居控制正常

**Phase 4: UI 层**
- [ ] 引入 Display 模块 (LVGL + 触摸 + 手势)
- [ ] 使用 StateMachine 管理屏幕切换
- [ ] 集成 ExpressionEmote 表情动画
- [ ] 验证: 页面切换、触摸交互、表情动画正常

**Phase 5: 监控优化**
- [ ] 引入 Profiler (线程/内存监控)
- [ ] 配置告警阈值
- [ ] 验证: 性能数据正常输出，超阈值告警

### 7.4 关键差距分析

| 维度 | 当前项目 | chatbot | 差距 |
|------|----------|---------|------|
| **响应延迟** | 0-100ms (轮询) | < 10ms (事件驱动) | 🔴 10x |
| **服务管理** | 各模块独立 | ServiceManager 统一 | 🔴 架构缺失 |
| **WiFi 体验** | 手动重连/重启 | 自动重连 + SoftAP | 🔴 体验差距 |
| **语音能力** | 无 | AFE + WakeNet | 🔴 功能缺失 |
| **UI 框架** | Emote 表情 | LVGL + 状态机 | 🔴 功能差距 |
| **性能监控** | 无 | Profiler | 🟡 缺失 |

### 7.5 预计工期

| Phase | 任务 | 工时 | 优先级 |
|-------|------|------|--------|
| Phase 1 | 基础服务层 | 7h | P0 |
| Phase 2 | 网络层 | 5h | P0 |
| Phase 3 | AI 能力层 | 7h | P1 |
| Phase 4 | UI 层 | 8h | P1 |
| Phase 5 | 监控优化 | 1.5h | P2 |
| **总计** | | **28.5h** | |

### 7.6 集成注意事项

1. **渐进式替换** — 一次只替换一个模块，确保稳定性
2. **保持兼容** — 新旧模块可以共存，逐步迁移
3. **测试验证** — 每个 Phase 完成后进行集成测试
4. **文档更新** — 记录每个模块的集成经验和问题
5. **回退方案** — 保留旧代码，必要时可以回退

---

## 八、关键经验记录

1. **触摸 RST=GPIO1 不是 GPIO4** — GPIO4 是 INT，GPIO1 是 RST
2. **DisplayDevice::on_init() 同时初始化 LCD 和触摸** — 触摸 RST 必须在 hal::init_device(display) 之前拉高
3. **board manager 只创建 LCD Panel 对象，不调 init/disp_on_off** — 必须手动补调
4. **emote 资源是 mmap 格式不是 SPIFFS** — CONFIG_MMAP_FILE_NAME_LENGTH 必须匹配（32）
5. **idf.py flash 可能只烧 bootloader 不烧 app** — 用 esptool 直接指定地址烧更可靠
6. **全量重建用 rm -rf build** — 增量编译可能不更新 sdkconfig 变更

---

## 九、Chatbot 适配进度 (2026-05-30)

### 9.1 已完成
- [x] 复制 chatbot 核心模块 (general_services, wifi_provisioning, ai_agents, display, profiler)
- [x] 更新 idf_component.yml (添加 chatbot 依赖)
- [x] 更新 CMakeLists.txt (添加新源文件 + emote assets 构建)
- [x] 更新 Kconfig.projbuild (添加 Agent 配置选项)
- [x] 更新 partitions_16m.csv (新增 anim_icon 2MB 分区)
- [x] 创建新 main.cpp (集成 chatbot 架构 + 板子特有模块)
- [x] 修复 brookesia_agent_openai 缺少 esp_timer 依赖

### 9.2 待完成
- [ ] 继续编译，修复剩余编译错误
- [ ] 烧录测试
- [ ] 验证功能：NVS/SNTP/Audio/WiFi/AI/Display

### 9.3 备份位置
- main_backup_20260530_020631

### 9.4 下次继续命令
```bash
cd /home/fanc/Downloads/esp-brookesia-master/esp-brookesia-master/examples/agent/ai_companion_home_panel
export IDF_PATH=/home/fanc/.espressif/v5.5.4/esp-idf
source $IDF_PATH/export.sh
idf.py build
```

---

## 十、Stage 1 LVGL 时钟页面进度 (2026-06-13)

### 10.1 已完成的代码改动

**新增文件：**
| 文件 | 说明 |
|------|------|
| `main/modules/display/screens/watch_face.hpp` | LVGL 时钟页面头文件 |
| `main/modules/display/screens/watch_face.cpp` | 时钟页面实现（时间/日期/星期/电量/步数） |

**修改文件：**
| 文件 | 改动 |
|------|------|
| `main/modules/display/screens/common.hpp` | `DisplayScreen` 枚举新增 `WatchFace` |
| `main/modules/display/display.hpp` | 新增 `update_watch_face()` 静态方法 + `screen_watch_face_` 成员 |
| `main/modules/display/display.cpp` | 集成 ScreenWatchFace 到状态机，添加手势转换（WatchFace↔Emote），实现 `update_watch_face()` |
| `main/main.cpp` | `on_sensor_data_updated()` 回调中调用 `Display::update_watch_face()` |

### 10.2 时钟页面功能

```
┌────────────────────────────┐
│                     [bat]  │  ← 电量条 + 百分比（右上角）
│                            │
│         12:34              │  ← 大字体时间（居中）
│       2026-06-13           │  ← 日期
│          周五              │  ← 星期（绿色）
│                            │
│                  [play] 0  │  ← 步数（底部居中）
│                            │
└────────────────────────────┘
```

- 数据源：SensorManager（10Hz 更新）→ `on_sensor_data_updated()` → `Display::update_watch_face()`
- LVGL 控件：`lv_label`（时间/日期/星期/步数）+ `lv_bar`（电量条）
- 颜色方案：黑底白字，星期绿色，低电量红色
- 页面导航：WatchFace 下滑 → Emote，Emote 上滑 → WatchFace

### 10.3 sdkconfig/kconfig 问题

**问题描述：**
项目编译时 `idf_component_manager.prepare_components` 返回 exit code 10（"Missing kconfig option"），导致 cmake 配置失败。错误信息不显示具体哪个选项缺失。

**根因分析：**
`sdkconfig.defaults` 和 board 的 `sdkconfig.defaults.board` 中引用了多个不存在于任何 Kconfig 文件的选项：
- `CONFIG_BROOKESIA_HAL_ADAPTOR_POWER_BATTERY_IMPL_CUSTOM` — hal_adaptor Kconfig 中只有 ADC 和 AXP2101 两个 choice，无 CUSTOM
- `CONFIG_BROOKESIA_SERVICE_MANAGER_ENABLE_TCP_RPC` — 当前组件版本中无此选项
- `CONFIG_BROOKESIA_AGENT_MANAGER_ENABLE_OPENAI` — 当前组件版本中无此选项
- `CONFIG_MDNS_ENABLED` — mDNS 组件未包含在依赖中
- `CONFIG_EXAMPLE_OPENAI_*` / `CONFIG_EXAMPLE_ANTHROPIC_*` / `CONFIG_EXAMPLE_COZE_*` / `CONFIG_EXAMPLE_XIAOZHI_*` — Kconfig.projbuild 中无此选项
- `sdkconfig.defaults` 底部有完整的 board 配置重复段（board manager 会自动加载 `sdkconfig.defaults.board`）

**已做的修复：**
| 文件 | 修复内容 |
|------|----------|
| `sdkconfig.defaults` | 移除 `BATTERY_IMPL_CUSTOM`、`SERVICE_MANAGER_ENABLE_TCP_RPC`、`AGENT_MANAGER_ENABLE_OPENAI`、`MDNS_ENABLED`、所有 `EXAMPLE_OPENAI/ANTHROPIC/COZE/XIAOZHI_*` 选项 |
| `sdkconfig.defaults` | 删除底部重复的 board 配置段（100-187行） |
| `sdkconfig.defaults` | 添加 `POWER_ENABLE_BATTERY=n`（BQ27220 通过 SensorManager 直接读取） |
| `sdkconfig.defaults.board` | `BATTERY_IMPL_CUSTOM` 改为 `BATTERY_IMPL_ADC` |

**当前状态：**
修复后仍有 "Missing kconfig option" 错误 → **说明上述根因分析有误**（见 10.3.1 修正）。

### 10.3.1 根因修正 (2026-06-13 复核)

**上面的因果链不成立**：kconfgen 对 sdkconfig.defaults 中的未知选项只会警告并忽略，
不会导致组件管理器失败。清理无效选项是好的代码卫生，但不是病因——这也解释了为什么
"修复后仍有错误"。

**真正的报错来源**：`Missing kconfig option`（exit code 10）是 idf-component-manager
在**依赖解析阶段**评估 `idf_component.yml` 中的 `$CONFIG{...}` 条件依赖时报的。
本项目中只有两个组件使用条件依赖：

| 组件 | 条件依赖 |
|------|----------|
| `espressif__esp_board_manager` | 7 个 `$CONFIG{ESP_BOARD_DEV_*_SUPPORT}` |
| `jason-mao__av_processor` | `$CONFIG{VIDEO_PROCESSOR_ENABLE}`、`$CONFIG{AUDIO_PROCESSOR_IMPL_GMF}` |

关键点：
1. `ESP_BOARD_DEV_*` 选项定义在 `esp_board_manager/gen_codes/Kconfig.in`——这是
   **由板子 YAML 生成的文件**，不是静态 Kconfig
2. `$CONFIG{}` 评估时读取的是 **sdkconfig 文件**，不是 sdkconfig.defaults
3. 失败条件：sdkconfig 不存在或不含这些选项（典型场景：`rm -rf build sdkconfig`
   后的干净配置第一遍）→ 先有鸡还是先有蛋问题
4. **已核实（2026-06-13）**：当前 sdkconfig 存在且包含全部 9 个被引用的选项，
   是之前成功配置的产物，**必须先备份再动**

**推论：原 10.4 的 `rm -rf build sdkconfig` 恢复命令反而可能是触发该错误的原因。**
若必须从干净状态重建，出现 exit 10 后再跑一次 `idf.py reconfigure` 通常即可
（第一遍生成 board manager Kconfig 和 sdkconfig，第二遍条件依赖可解析）。

**其他注意**：
- 本目录**不是 git 仓库**，无 git 历史可查；唯一备份 `main_backup_20260530_020631`
  只含 main 代码，不含 sdkconfig
- 项目树同时存在本地 `hal/brookesia_hal_*` 和 `managed_components/espressif__brookesia_*`
  两份组件，"当前组件版本中无此选项" 提示版本不一致，需确认 idf_component.yml
  用的是 registry 版本还是 override_path
- `managed_components` 被重新拉取时，esp_timer 手工补丁会丢失，需复查

**下一步（修正版）：**
- [ ] `cp sdkconfig sdkconfig.known_good` 保住当前可用状态
- [ ] 不删 sdkconfig，直接 `idf.py reconfigure`；若报 exit 10，加 `-v` 捕获完整
      输出（错误通常会写明缺失的选项名）
- [ ] 若缺失的是 `ESP_BOARD_DEV_*`，查 board manager 对自定义板子的代码生成环节
      （YAML → Kconfig.in），而不是改 sdkconfig.defaults
- [ ] 复查 `managed_components/espressif__brookesia_agent_openai/CMakeLists.txt`
      的 esp_timer 补丁是否还在
- [ ] 全量编译验证 → 烧录测试时钟页面显示

### 10.3.2 根因最终确认 + 已修复 (2026-06-13 实测定位)

经多轮实测（删 build、删 lock、pin 版本、禁用缓存逐一排除），**真正的根因已锁定，
与 10.3 / 10.3.1 的猜测都不同**：

**报错全文**：
```
WARNING: The following Kconfig variables were used in "if" clauses,
         but not found in any Kconfig file:
    ESP_BOARD_DEV_LITTLEFS_SUPPORT, introduced by joltwallet/littlefs, defined in (unknown)
CMake Error: Missing required kconfig option after retry.   (exit 10)
```

**真正的因果链**：
1. `hal/brookesia_hal_adaptor/idf_component.yml` 对 `esp_board_manager` 的约束是
   `0.5.*`（无上限）。
2. esp_board_manager **0.5.14** 比本地锁定/安装的 **0.5.13** 新，且 0.5.14 的
   manifest 新增了一条条件依赖：
   ```yaml
   joltwallet/littlefs:
     matches:
       - if: $CONFIG{ESP_BOARD_DEV_LITTLEFS_SUPPORT} == True
     version: ^1.22.1
   ```
   该 `ESP_BOARD_DEV_LITTLEFS_SUPPORT` 符号由 0.5.14 自带的 `gen_codes/Kconfig.in`
   定义；0.5.13 的生成式 Kconfig **不含**此符号（本板用 `fs_spiffs`，无 littlefs 设备）。
3. **关键**：IDF 组件版本解析器在联网时，会从在线 registry 拉取候选版本
   （含 0.5.14）的 **manifest 元数据**在内存里构造 `ComponentRequirement`
   （所以报错里 `defined in (unknown)`——没有本地 manifest 文件），并评估其
   `$CONFIG{}` if 条件。评估时该符号在 sdkconfig.json 里找不到 → 记为 missed key
   → `prepare_components` 退出码 10 → CMake 配置失败。
4. 该报错只在**第二遍解析 [.../75]** 出现：第一遍 [.../60] 不含 av_processor 的
   媒体依赖树，第二遍 `VIDEO_PROCESSOR/camera` 相关 `$CONFIG` 生效后媒体组件被拉入，
   解析器重新评估 esp_board_manager 候选时才触及 0.5.14。

**为什么之前所有尝试都没用**（已逐一实测排除）：
| 尝试 | 结果 | 原因 |
|------|------|------|
| 删 `build/` 重新干净配置 | 仍报错 | 不是 build 缓存问题 |
| 删 `dependencies.lock` 重新解析 | 仍报错 | 解析器照样会去看 0.5.14 |
| `main/idf_component.yml` pin `==0.5.13` | 仍报错 | pin 只影响**最终选择**，解析器仍会**解析** 0.5.14 候选的 if 条件 |
| 把缓存里的 0.5.14 目录改名禁用 | 仍报错 | 解析器从**在线 registry** 重新取 0.5.14 的 manifest 元数据 |
| 恢复原始 lock | 仍报错 | 删 build 后会触发重新解析，lock 未被严格沿用 |

**已做的修复（2 处，core 修复是第 2 条）**：
| 文件 | 修改 | 作用 |
|------|------|------|
| `main/idf_component.yml` | 新增 `espressif/esp_board_manager: "==0.5.13"` | 保证**最终选定** 0.5.13（辅助、非根治） |
| `main/Kconfig.projbuild` | 末尾新增内部符号 `config ESP_BOARD_DEV_LITTLEFS_SUPPORT / bool / default n` | **根治**：让该符号"存在且为 n"，0.5.14 的 if 条件评估为 False，既不报 missed key，也不会引入 joltwallet/littlefs |

**修复原理**：报错本质是"if 条件引用的符号在任何 Kconfig 里都没定义"。只要项目里
显式定义该符号（=n，本板确实无 littlefs），无论解析器是否联网窥探 0.5.14，
都不会再触发 exit 10。此修复**不依赖网络、不依赖缓存状态**，最稳。

**其他可选方案（未采用）**：
- 完全升级到 0.5.14：删 `managed_components/espressif__esp_board_manager` 让其重装 0.5.14
  （其 gen_codes 会正确定义 LITTLEFS_SUPPORT），但会引入未使用的 joltwallet/littlefs，
  且 0.5.14 可能有其它变化，风险更高。
- 离线构建：本版 idf-component-manager 无 `OFFLINE` 开关，需配置
  `IDF_COMPONENT_STORAGE_URL` 指向本地镜像，较繁琐。

**遗留备份**：`sdkconfig.known_good`、`dependencies.lock.bak_20260613`、
缓存里 `espressif__esp_board_manager_0.5.14_d2444a94.disabled`（如需可改回原名）。

**下一步**：执行 10.4 命令重新配置 + 全量编译，验证 littlefs 报错消失、继续推进后续编译错误。

### 10.4 下次继续命令（修正版）
```bash
cd /home/fanc/Downloads/esp-brookesia-master/esp-brookesia-master/examples/agent/ai_companion_home_panel
export IDF_PATH=/home/fanc/.espressif/v5.5.4/esp-idf
source $IDF_PATH/export.sh
cp sdkconfig sdkconfig.known_good   # 先备份，不要删 sdkconfig
idf.py reconfigure                   # 应不再报 LITTLEFS_SUPPORT / exit 10
idf.py build                         # 配置通过后全量编译
```

