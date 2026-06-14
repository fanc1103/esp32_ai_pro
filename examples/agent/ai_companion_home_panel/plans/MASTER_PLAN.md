# AI 伴侣家居面板 — 主计划(权威)

> 板子: Waveshare ESP32-S3-Touch-LCD-1.85B (ST77916 QSPI 360×360 圆屏)
> 架构: **Chatbot**(ServiceManager + LVGL + esp_lv_adapter + esp_board_manager)
> IDF: v5.5.4 (`/home/fanc/.espressif/v5.5.4/esp-idf/export.sh`)
> 更新: 2026-06-14
> 状态: **本文件是唯一权威计划。** plans/ 下其余文档已过时,仅作历史参考(见末尾归档清单)。

---

## 当前进度快照(2026-06-14)

**功能模块化开关框架地基已完成并烧录验证通过:**
- D1 FeatureConfig(NVS 持久化)、D2 FeatureRegistry、D4 设置屏开关 UI 均已实现、编入固件。
- 实测:设置屏出现「音乐播放」开关,拨到开 → 断电重启 → 仍为开(NVS 持久化生效)。
- 新增源文件:`main/modules/feature_config.{hpp,cpp}`、`main/modules/feature_registry.{hpp,cpp}`。

**暂停点(等下次决定首发活模块):**
- D3(状态机动态注册)推迟:首批候选 music 无专属屏,动态注册零作用。
- ⚠ 关键发现:`music_player` 仅被 `ai_interaction` 调用,而 **`ai_interaction`(611行)与 `ui_manager`(685行)都是死代码**(ELF 中零符号,被链接器 GC)。故 music 当前无真实可门控行为。
- 真正能演示"关功能→屏消失"的首发候选是 **emote**(有屏、在跑、非必需),需配套做 D3。下次启动从这里继续。


---

## 〇、为什么重写

旧规划(PROJECT_PLAN / PROJECT_IMPLEMENTATION_PLAN / UI_DEVELOPMENT_PLAN / phase1-8 / stage1*)
全部基于**已废弃的 `ui_manager` 自绘架构 + 7 页设计**
(NAVIGATION/WATCH_FACE/HOME_CONTROL/AI_CHAT/SETTINGS/DEVICE_DETAIL/CHAT_DETAIL),
且状态停在"全部待开始"。

实际代码早已切换到 **Chatbot 架构**:
- 显示走 `Display` 类 + LVGL + `esp_lv_adapter`,UI 状态机管屏,**只有 3 个屏**。
- 外设走 `esp_board_manager`(yaml 配置 + gen_codes 生成),不再手撸 IO。
- `main/modules/ui_manager.cpp`(685 行)是**死代码**:被 GLOB 编译但 main 完全不调用。

旧文档与现实脱节,故以本文件为准重新梳理。

---

## 一、真实架构与启动链路

```
main.cpp app_main
  ├─ GPIO1 (触摸 RST) 提前拉高
  ├─ hal::init_device(display)         # board_manager 初始化 LCD+触摸+外设
  ├─ ServiceManager::start()           # Chatbot 服务层(wifi/audio/agent 等)
  ├─ TaskScheduler 创建
  └─ backend_scheduler->post(setup_task):
       ├─ Display 初始化 + 注册 LVGL + 注册触摸
       │    └─ 黑屏唤醒补丁(reset→init→SleepOut,见 watchface_black_screen_debug.md)
       ├─ UI 状态机: 3 屏 + 手势转移,initial = watch_face
       ├─ SensorManager.init()         # RTC/IMU/Battery
       ├─ HomeControl.init()
       ├─ TTSManager.init()            # ⚠ i2s0 与 audio service 冲突
       └─ ButtonManager.init()         # BOOT + PWR
```

### 1.1 三屏导航(真实状态机,display.cpp:619-738)

```
        watch_face (初始屏)
            ↕  (上滑 watch_face←emote / 下滑 emote←watch_face)
          emote  ←──左右滑/下滑──→  settings
                 (settings 任意边缘滑 → 回 emote)
```

- **watch_face**: LVGL 屏,时间/日期/星期/电量/步数。必须 `set_dummy_draw(false)`。
- **emote**: 表情动画屏(gfx blit,`dummy_draw=true`),9 种表情。
- **settings**: LVGL 屏(SquareLine 生成 UI),WiFi 配网 + 亮度 + 音量(走 ServiceManager helper)。

### 1.2 已有的"能力门控"范式(模块化开关的基础)

settings 屏构造时已经按硬件能力**条件启用**功能(settings.cpp:35-59):

```cpp
DeviceHelper::GetCapabilities → device_capabilities
if (caps 含 DisplayBacklightIface::NAME)  init_brightness();   // 有背光才显示亮度
if (caps 含 AudioCodecPlayerIface::NAME)  init_volume();       // 有音频才显示音量
```

这正是新需求"按开关决定功能展示"的现成范式 —— 把"硬件能力"换成"用户配置开关"即可。

---

## ★ 核心需求:功能模块化 + 设置启用/禁用

> 这是当前最重要的架构方向。目标:每个功能做成**可插拔模块**,
> 用户在设置里勾选启用/禁用,屏幕/入口按启用状态动态出现或隐藏。

### A. 现状缺口

| 缺口 | 现状 | 需要 |
|------|------|------|
| 配置持久化 | **完全没有**(grep 无任何 `nvs_*` 调用) | 新建 NVS 配置层存每模块开关 |
| 屏幕注册 | `DisplayScreen` 枚举 + 转移**硬编码三屏**(display.cpp:619-738) | 按启用集合**动态注册**屏 + 转移 |
| 模块接口 | 各 manager 接口不统一,main 里逐个手动 init | 统一的 Feature 模块接口(注册/启用/init/屏) |
| 设置开关 UI | settings 只有 wifi/亮度/音量,无功能开关 | 每个可插拔模块一个 toggle 项 |

### B. 目标设计

```
┌─────────────────────────────────────────────────────────┐
│  FeatureRegistry (新建)                                  │
│  - 注册表: id / 名称 / 默认开关 / 关联屏 / init 回调     │
│  - 启动时读 FeatureConfig(NVS) 决定哪些模块 enable      │
├─────────────────────────────────────────────────────────┤
│  FeatureConfig (新建, NVS namespace="features")          │
│  - is_enabled(id) / set_enabled(id,bool) / 变更信号      │
├─────────────────────────────────────────────────────────┤
│  Display::start_ui_state_machine() (改造)                │
│  - 遍历"已启用且有屏"的模块 → 动态 add_state + 转移      │
│  - 至少保留 watch_face 兜底,避免空状态机                 │
├─────────────────────────────────────────────────────────┤
│  Settings 屏 (扩展)                                      │
│  - 新增"功能开关"分区: 每模块一个 lv_switch              │
│  - 切换 → FeatureConfig.set_enabled → 提示"重启生效"或   │
│    热重建状态机(二选一,见 C 决策点)                    │
└─────────────────────────────────────────────────────────┘
```

### C. 设计决策(已定稿 2026-06-14)

1. **开关生效方式**:**切换后提示重启**。切开关 → 写 NVS → 弹提示"重启生效",下次启动按新配置注册屏。实现简单稳定,不碰 LVGL 对象生命周期。热重建留作后续可选迭代。
2. **watch_face 常驻**:**强制常驻、不可关**,作为默认首页兼状态机兜底,避免空状态机。其余模块可自由开关。
3. **首批纳入开关的模块**:**仅音乐播放(MusicPlayer)**先跑通整套框架(D1-D6)。验证闭环后再逐步把 emote / AI 对话 / 家居等接入(走同一 Feature 接口)。
4. **配置入口**:先只做设备端设置屏;未来 Web 配置复用同一 FeatureConfig。

### D. 落地步骤(已按定稿决策细化)

> 进度(2026-06-14):D1/D2/D4 已实现并**烧录验证通过**——设置里出现「音乐播放」开关,拨到开→断电重启→仍为开(NVS 持久化生效)。D3 推迟(首批 music 无屏)。
> ⚠ 待解决:music/ai_interaction 当前是死代码(ELF 中 MusicPlayer 零符号,被 GC),D5 门控加在死代码上不生效。下一步需选一个真实活功能首批接入。

- [x] **D1 FeatureConfig**(`main/modules/feature_config.{hpp,cpp}`)— ✅ 已实现并编译通过
  - 复用 `service::helper::NVS`(项目已有 NVS 服务,general_services 统一管理),namespace `"features"`,key=模块 id。
  - `is_enabled(id, default_on)` / `set_enabled(id, bool)`,NVS 不可用或 key 缺失时回退 default。`bool` 原生支持,无需序列化。
- [x] **D2 FeatureRegistry**(`main/modules/feature_registry.{hpp,cpp}`)— ✅ 已实现并编译通过
  - `Feature{ id, name, default_on, always_on, has_screen, screen }`。
  - 首批登记:watch_face/emote/settings 暂 `always_on=true`(行为不变),music `default_on=false,has_screen=false`。
  - `enabled()` = always_on ∪ NVS 开的;`enabled_screens()` = 其中有屏的。
- [ ] **D3 状态机动态注册**(改 `display.cpp:start_ui_state_machine()`)
  - 不再硬编码 add_state/转移;遍历 `enabled_features()` 动态 `add_state`。
  - 转移规则:watch_face 常驻为中心,其余启用屏按固定顺序串成上下/左右相邻链(规则待定但要保证无重复 action、无悬空)。
  - `initial_state = watch_face`。仅 watch_face 时也要能正常起。
- [ ] **D4 Settings 功能开关 UI**
  - settings 屏加"功能"分区,每个**非 always_on** 模块一个 `lv_switch`(SquareLine 加控件或代码动态建)。
  - 初值读 FeatureConfig;切换 → `set_enabled` → 弹"重启生效"提示。
  - 首批只渲染「音乐」一个开关。
- [ ] **D5 main 按 registry 启动**(改 `main.cpp` setup_task)
  - 模块 init 改为:遍历 registry,`enabled` 才 init(音乐先纳入)。watch_face 等常驻照旧。
- [ ] **D6 端到端验证**
  - 设置里关「音乐」→ 重启 → 音乐屏/入口消失、MusicPlayer 不 init、状态机不崩;开回 → 恢复。



---

## 二、模块完成度(对照真实代码)

| 模块 | 文件(行数) | 状态 | 说明 |
|------|-----------|------|------|
| Display / LVGL | display.cpp | ✅ 可用 | 三屏状态机、手势、黑屏已修复 |
| SensorManager | sensor_manager.cpp(252) | ✅ 可用 | QMI8658/PCF85063/BQ27220 真实驱动 |
| Settings 屏 | settings.cpp(678) | ✅ 可用 | WiFi 配网/亮度/音量,走 ServiceManager helper |
| WatchFace 屏 | watch_face.cpp(228) | ✅ 可用 | 时间/日期/电量/步数 |
| Emote 屏 | emote.cpp(83) | ✅ 可用 | 9 种表情动画 |
| ButtonManager | button_manager.cpp(286) | ✅ 可用 | BOOT + PWR 事件 |
| WiFiProvisioning | wifi_provisioning.cpp(177) | ✅ 可用 | Captive Portal + NVS |
| MusicPlayer | music_player.cpp(262) | ✅ 可用 | ESP-GMF 播放/暂停/音量,无歌单 |
| AI Agents | ai_agents.cpp(1052) | 🔧 部分 | coze/openai/xiaozhi 真实对接 |
| AI Interaction | ai_interaction.cpp(611) | 🔧 部分 | 本地回复可用;Coze/XiaoZhi 是 stub(:387-398) |
| HomeControl | home_control.cpp(390) | 🔧 部分 | 设备/场景管理为 demo/mock,无真实 MQTT/HTTP |
| TTSManager | tts_manager.cpp(888) | ⚠ 阻塞 | i2s0 与 audio service 冲突,初始化失败 |
| general_services | general_services.cpp(145) | ✅ 可用 | 服务层胶水 |
| profiler | profiler.cpp(180) | ⬜ 未启用 | Kconfig FREERTOS trace 未开 |
| ~~ui_manager~~ | ui_manager.cpp(685) | ❌ 死代码 | 旧架构遗留,main 不调用,应删 |

---

## 三、已知问题(真实,来自串口日志)

| # | 问题 | 影响 | 根因 | 优先级 |
|---|------|------|------|--------|
| 1 | TTSManager i2s `no available channel found` | TTS 无声 | i2s0 被 audio service 独占,TTS 想再开 i2s0 | P0 |
| 2 | WiFi `ESP_ERR_NO_MEM` | 配网偶发失败 | 内部 RAM 紧张 | P1 |
| 3 | Coze/XiaoZhi 是 stub | AI 仅本地回复 | ai_interaction.cpp:387-398 未实现 | P1 |
| 4 | HomeControl 无真实通信 | 家居控制是假的 | send_device_command 空实现 | P2 |
| 5 | ui_manager.cpp 死代码 | 增大固件、干扰阅读 | 旧架构未清理 | P2 |
| 6 | 黑屏二次 init 是 workaround | 多一次 init | gen 配置 reset_active_high=true | P3 |

---

## 四、下一步计划(按优先级)

### P0 — 功能模块化框架(核心需求,见上方 ★ 节)
- [ ] D1 FeatureConfig(NVS 持久化开关)
- [ ] D2 FeatureRegistry(统一模块登记)
- [ ] D3 状态机动态注册(替换硬编码三屏)
- [ ] D4 Settings 屏功能开关 UI
- [ ] D5 main 按 registry 启动
- [ ] D6 端到端验证(关模块→重启→屏消失,不崩)

> 决策点见 ★ 节 C。建议先用"切换后提示重启"的简单生效方式跑通,再迭代热重建。

### P0 — 让现有核心闭环可用
- [ ] **修 TTS i2s 冲突**: TTSManager 改为复用 audio service 的 codec/i2s 通道,
      不再独立 `i2s_new_channel`。语音播报全哑,与模块化框架并行推进。
- [ ] 验证修复后:开机播报、低电量播报、AI 回复播报。

### P1 — 把规划过的功能做成可插拔模块并入
> 旧规划里的功能(导航/AI对话/家居/音乐)不再按旧 ui_manager 架构实现,
> 而是**按 ★ 节的 Feature 接口**逐个接入,默认禁用,设置里可开。

- [ ] **AI 对接补全**: Coze/XiaoZhi stub(ai_interaction.cpp:387-398)接到 ai_agents 真实实现,
      或统一只走 ai_agents,删重复 stub。作为"AI 对话"可插拔模块。
- [ ] WiFi `ESP_ERR_NO_MEM`: 排查内存,大 buffer 移 PSRAM。
- [ ] **音乐**做成可插拔模块: 歌单管理(SD 卡扫描 + 上/下曲)+ 设置开关。

### P2 — 扩展功能模块(均按 Feature 接口,默认禁用)
- [ ] **家居控制**模块: 接真实 MQTT/HTTP(或明确定位本地 demo)。
- [ ] **导航**模块(远期): 按 Chatbot 架构重做,非旧 BLE 设计照搬。
- [ ] **删除 ui_manager.cpp/.hpp** 死代码(确认无引用后)。

### P3 — 收尾优化
- [ ] 黑屏根因修复: gen 配置 `reset_active_high=false`,
      去掉 display.cpp 二次 init(见 watchface_black_screen_debug.md 第〇节)。
- [ ] 开 profiler(Kconfig FREERTOS trace)按需。

---

## 五、编译烧录备忘

```bash
cd /home/fanc/Downloads/esp-brookesia-master/esp-brookesia-master/examples/agent/ai_companion_home_panel
export IDF_PATH=/home/fanc/.espressif/v5.5.4/esp-idf
source $IDF_PATH/export.sh
idf.py build                      # 增量;首次或改配置用 idf.py reconfigure
# 烧录前进下载模式,烧录后停下等用户抓日志
```

- 固件烧 `0x110000`,emote 资源烧 `0x710000`(只需一次)。
- **改 .cpp 后务必验证编进 bin**: `strings build/*.bin | grep <新日志串>`
  (历史教训:`gpio_set_level(3,1)` C++ 编译报错致烧旧 bin,几轮测试是假象)。
- 规则: 编译前问、烧录前问、烧录后停下等回复。

---

## 六、关键参考(仍有效的历史文档)

| 文档 | 价值 |
|------|------|
| `watchface_black_screen_debug.md` | **唯一反映真实状态**,黑屏根因+修复,P3 根因修复留待 |
| `stage1_design_review.md` | PCF85063/BQ27220/QMI8658 真实 HAL 驱动 API 与寄存器,写传感器代码可查 |
| `PROJECT_PLAN.md` 第 8-10 节 | littlefs 编译阻塞修复日志(已解决,备查) |

---

## 七、已归档(过时,勿据此开发)

下列文档基于废弃的 ui_manager + 7 页架构,**不要按它们实现**:

- `PROJECT_PLAN.md`(第 1-7 节)、`PROJECT_IMPLEMENTATION_PLAN.md`、`UI_DEVELOPMENT_PLAN.md`
- `README.md`(阶段总览)、`phase1`~`phase8_*.md`
- `stage1_design.md`、`stage1_design_review.md`(除驱动 API 部分)、
  `stage1_test_cases.md`、`stage1_integration_test.md`、`stage1_test_checklist.md`、
  `stage1_test_risk_analysis.md`、`day4_integration_plan.md`

其中**导航/BLE/离线 TTS 拼接/Web 配置**等设想未实现,可作为远期 backlog 参考,但接口设计需按 Chatbot 架构重做。
