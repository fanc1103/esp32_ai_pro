# Watch Face 黑屏问题排查记录

> 板子: Waveshare ESP32-S3-Touch-LCD-1.85B (ST77916 QSPI 360x360)
> 架构: Chatbot (ServiceManager + LVGL + esp_lv_adapter)
> 更新时间: 2026-06-14
> 状态: **已解决**

---

## 〇、结论(2026-06-14 已解决)

**根因**: 工厂函数 `setup_device.c lcd_panel_factory_entry_t` 调 `esp_lcd_panel_reset()`,因 gen 配置
`reset_active_high=true`(实际 ST77916 RESX 低有效)使该函数结束把复位脚 GPIO3 留在**复位态**。
板配置 `need_reset=false` → board manager 不再 reset,直接 `esp_lcd_panel_init()` 跑 vendor 表,
但此刻面板状态不对,**vendor 表(含 Sleep Out 0x11 / Display On 0x29)没真正吃进**,面板停在 **Sleep-In**。
命令/ID 单线 tx 不校验应答都"成功",disp_on/draw 全 ESP_OK,但显示输出被 blank → 背光亮却全黑;
"闪一下"是 disp_on 的瞬态。

**铁证**: 读回 `RDDPM(0x0A)=0x8C` = Display ON + Booster ON 但 **D4 Sleep-Out=0**;`RDID(0x04)=00 03 3F BF` 通信完美。

**修复(已落地、已验证)**: `main/modules/display/display.cpp` 在 `esp_lv_adapter_register_display` 之后补一段
干净唤醒序列:`esp_lcd_panel_reset(panel)` → `gpio_set_level(GPIO_NUM_3,1)` 释放复位 → delay 120ms →
`esp_lcd_panel_init(panel)` 重跑 vendor 表 → `disp_on_off(true)` → 再显式 `io_tx_param` Sleep Out(0x11)+
delay 150ms + Display On(0x29)。**只补单发 Sleep Out 不够,必须重跑完整 init。**

**关键教训**:
- C++ 文件 `gpio_set_level(3,1)` 编译报错 `invalid conversion int→gpio_num_t`,必须 `GPIO_NUM_3`。
  此错误曾致 display.cpp 没编进、烧旧 bin,几轮测试是旧代码假象。**改完务必 `strings build/*.bin | grep <新串>` 验证。**
- RDDPM 读 0x8C 看似 Sleep-In,但修复后即使 RDDPM 仍报 0x8C 屏也能显示 —— 以肉眼为准。
- ~~推翻所有早期假说~~:dummy_draw 时序、disp_on 丢失、颜色 swap、quad 线序、max_transfer 截断,逐一被硬数据排除。

**更优根因修复(未做,留待)**: 把 gen 配置/yaml 的 `reset_active_high` 改 false,或工厂函数去掉那次反极性的
`esp_lcd_panel_reset`,让 board manager 单次 init 即成功,省掉 display.cpp 二次 init。
文件 `components/gen_bmgr_codes/gen_board_device_config.c` 的 `panel_config.flags.reset_active_high`(gen,改后同步 yaml/重生成)。

**已清理的临时诊断**: lvgl_bridge_v9.c 的 "DBG flush real paint" 与 "DBG draw bytes";watch_face.cpp 红底已还原 COLOR_BG;
display.cpp 画红循环/寄存器打印已删。

---

## 一、问题现象(原始)

烧录后开机进入 watch_face（初始屏），**背光亮但屏幕全黑**，无任何显示内容。

---

## 二、已收集的硬数据（串口日志）

### 2.1 LCD 初始化日志

```
I (1773) lcd_panel_factory_entry_t: LCD ID: 00 03 3F BF       ← SPI 通信正常，能读 ID
I (1773) st77916: version: 2.0.2
I (1773) st77916_spi: LCD panel create success, version: 2.0.2
I (1904) lcd_panel_factory_entry_t: ST77916 panel created + reset  ← 只做了 create + reset
I (2033) DEV_DISPLAY_LCD: Successfully initialized LCD display     ← board manager 接管 init
```

### 2.2 背光日志

```
I (2039) HalAdpt: set_brightness_internal: Set brightness: 0      ← 初始 0
I (2681) HalAdpt: set_brightness_internal: Set brightness: 100    ← 后被拉到 100（背光亮）
```

### 2.3 LVGL flush 日志（关键）

```
W (2809) esp_lvgl:bridge_v9: DBG flush real paint area=(0,0)-(359,19)
W (2811) esp_lvgl:bridge_v9: DBG flush real paint area=(0,20)-(359,39)
...
W (2875) esp_lvgl:bridge_v9: DBG flush real paint area=(0,340)-(359,359)  ← 全屏 18 条带 real-paint
```

watch_face on_enter 后 LVGL **确实在全屏 real-paint**，dummy_draw=false 分支，
像素送进了 `display_lcd_blit_area`。后续还能看到局部脏区刷新（文字/电量/步数区域）。

**结论：背光亮 + LVGL flush 通路完全正常 + 像素送进面板 GRAM，但屏幕黑。**

---

## 三、当前代码状态

### 3.1 工厂函数 (setup_device.c:211)

```c
esp_err_t lcd_panel_factory_entry_t(...) {
    // 1. GPIO3 硬件复位
    // 2. 读 LCD ID（验证 SPI 通信）
    // 3. esp_lcd_new_panel_st77916()  → 创建 panel
    // 4. esp_lcd_panel_reset(*ret_panel)  → 复位
    // 注释: "Reset panel, init by board manager, then display on"
    // ★ 没有 init / disp_on_off，交给 board manager 的 dev_display_lcd.c
}
```

### 3.2 vendor init 表 (setup_device.c:199-201)

```c
{0x21, {}, 0, 0},       // Display Inversion On
{0x11, {}, 0, 120},     // Sleep Out + 120ms delay
{0x29, {}, 0, 0},       // Display ON   ← 表里有 0x29
```

vendor init 表由 `esp_lcd_panel_init()` 执行。board manager 的 dev_display_lcd 会调 init。

### 3.3 对照：旧自建方案（已验证能正常显示）

旧 `ui_manager.cpp`（架构切换前，屏幕能亮）的做法：
- 在工厂函数**外部**手动重建 panel IO（3MHz 读 ID → 40MHz 重建）
- 手动完整执行 `esp_lcd_panel_reset()` + `esp_lcd_panel_init()` + `esp_lcd_panel_disp_on_off(true)`
- emote config 设 `.swap = true`

架构切到 chatbot 后，ui_manager 不再被主流程调用，**手动 disp_on_off 这一步丢了**，
现在依赖 board manager 的 init 流程。

---

## 四、根因假说

### 假说 A：Display ON / init 时序问题（当前首选）

**依据**：
- 背光亮 + 数据进 GRAM + 全黑，是经典的"面板处于 Display OFF 状态、GRAM 有数据但不输出"症状。
- 工厂函数只做 created + reset，把 init + disp_on 交给 board manager，可能：
  - board manager 的 init 没真正执行 vendor 表，或
  - 0x29 发了但被后续操作覆盖，或
  - reset 在 init 之后某处又被触发，把 Display ON 状态清掉
- 旧方案在工厂函数外手动 disp_on_off 能亮，强烈指向这一步是关键。

**颜色不匹配通常表现为花屏/反色/错位，不是全黑** → 因此颜色 swap 假说优先级降低。

### 假说 B：颜色字节序 swap 不匹配（次选）

**依据**：
- 面板 `data_endian = BIG`（gen_board_device_config.c）。
- emote 路径设 `flag_swap_color_bytes = (bus_type==Generic) = true`。
- LVGL 路径走 `ESP_LV_ADAPTER_DISPLAY_SPI_WITHOUT_PSRAM_DEFAULT_CONFIG`，
  其 color swap 由 panel 层与 LVGL buffer 间决定，未确认是否与面板对齐。

**反驳**：颜色问题一般不会全黑。除非 swap 导致所有像素恰好映射成黑，概率低。

### 已推翻的假说

- ~~dummy_draw 时序假说~~：硬数据证明 LVGL 确实全屏 real-paint，dummy_draw=false，
  invalidate/flush 通路正常。问题不在 on_enter/dummy_draw/invalidate 层。

---

## 五、排查计划（二分法，先小后大）

### 步骤 1：验证 Display ON（假说 A）★ 当前执行

**改动**：在 `setup_device.c` 工厂函数的 `esp_lcd_panel_reset()` 之后，
手动补 `esp_lcd_panel_init()` + `esp_lcd_panel_disp_on_off(*ret_panel, true)`，
照搬旧方案验证过能亮的序列。

**判据**：
- 屏幕亮 → 确认是 Display ON / init 时序问题，根因锁定，收尾。
- 仍黑 → 排除假说 A，进入步骤 2。

**改动范围**：1 个文件（setup_device.c），需编译烧录。

### 步骤 2：二分 emote vs LVGL 路径（如步骤 1 无效）

**操作**：开机后手动下滑切到 emote 屏，看 emote 动画是否显示。

**判据**：
- emote 显示、watch_face 黑 → 问题是 LVGL 路径特有（颜色 swap / buffer 格式），进步骤 3。
- emote 也黑 → 整个面板 blit / init 有问题，回到面板层排查（步骤 1 的 init 序列更可疑）。

### 步骤 3：对齐 LVGL 颜色格式（假说 B，如步骤 2 指向 LVGL）

**操作**：对比 emote 路径的 `flag_swap_color_bytes=true`，
检查 LVGL display config 的颜色字节序设置，对齐面板 `data_endian=BIG`。
待读：`display_bridge_v9_flush_default` 实际调用的 panel draw + display_config 颜色字段。

---

## 六、关键代码位置

| 文件 | 说明 |
|------|------|
| `hal/.../waveshare/esp32_s3_touch_lcd_1_85b/setup_device.c:211` | LCD 工厂函数（当前只 create+reset） |
| `hal/.../setup_device.c:199-201` | vendor init 表（含 0x21/0x11/0x29） |
| `examples/.../components/gen_bmgr_codes/gen_board_device_config.c` | LCD 配置（data_endian=BIG, dc_gpio=-1, quad_mode） |
| `managed_components/espressif__esp_board_manager/devices/dev_display_lcd/dev_display_lcd_sub_spi.c` | board manager 的 LCD init 流程 |
| `main/modules/display/display.cpp:159` | LVGL display config（SPI_WITHOUT_PSRAM） |
| `main/modules/display/display.cpp:273` | emote config（flag_swap_color_bytes=true，能正常显示的对照） |
| `main/modules/display/screens/watch_face.cpp` | watch_face LVGL 屏（代码层无明显问题） |
| `managed_components/espressif__esp_lvgl_adapter/src/display/bridge/v9/lvgl_bridge_v9.c:654` | 临时诊断 log（DBG flush real paint），调查完要删 |

---

## 七、待清理项

- `lvgl_bridge_v9.c:654` 的临时 `ESP_LOGW("DBG flush real paint area=...")` —— 调查完删除。

---

## 八、遗留无关问题（不影响黑屏）

- WiFi `ESP_ERR_NO_MEM`：内部 RAM 紧张。
- TTSManager i2s `no available channel found`：i2s0 被 audio service 占用，
  TTSManager 想独立再开 i2s0 冲突。需改为复用 audio service 的 codec，而非独立初始化 I2S。
- Profiler thread profiler 未启用（Kconfig 未开 FREERTOS trace）。
