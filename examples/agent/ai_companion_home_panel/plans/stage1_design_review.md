# 第一阶段设计评审报告

> 评审日期: 2026-05-30
> 评审范围: SensorManager 接口定义、时钟页面数据流、模块依赖关系
> 基于: stage1_design.md + HAL 驱动源码分析

---

## 一、SensorManager 接口定义（基于 HAL 驱动实际 API）

### 1.1 HAL 驱动层 API 总结

通过分析三个底层驱动源码，得出以下实际可用的 API：

#### PCF85063 RTC 驱动
```
地址: 0x51 (7-bit)
I2C 总线: 通过 esp_board_periph 框架管理
寄存器布局:
  0x00 CONTROL_1    - 控制寄存器1 (STOP位/12_24模式)
  0x01 CONTROL_2    - 控制寄存器2 (闹钟/定时器标志)
  0x04-0x0A         - 时间寄存器 (秒/分/时/日/星期/月/年)
  0x0B-0x0F         - 闹钟寄存器
  0x10-0x11         - 定时器寄存器

公开 API:
  pcf85063_get_time(handle, &time)     -> 读取时间 (BCD解码)
  pcf85063_set_time(handle, &time)     -> 设置时间 (先STOP后START)
  pcf85063_set_alarm(handle, &alarm)   -> 设置闹钟
  pcf85063_clear_alarm_flag(handle)    -> 清除闹钟标志
  pcf85063_is_alarm_triggered(handle)  -> 查询闹钟触发状态
  pcf85063_time_to_epoch(&time)        -> 时间转时间戳
  pcf85063_epoch_to_time(epoch, &time) -> 时间戳转时间

数据结构:
  pcf85063_time_t {
    uint8_t seconds, minutes, hours;
    uint8_t days, weekdays, months;
    uint8_t years;  // 0-99 (2000+years)
  }
  pcf85063_alarm_t {
    uint8_t seconds, minutes, hours, days, weekdays;
    bool enable_seconds/minutes/hours/days/weekdays;
  }
```

#### BQ27220 电量计驱动
```
地址: 0x55 (7-bit)
I2C 总线: 通过 esp_board_periph 框架管理

标准命令 (Standard Commands):
  0x00 CONTROL            - 控制命令 (子命令方式)
  0x06 TEMPERATURE        - 温度 (0.1K)
  0x08 VOLTAGE            - 电压 (mV)
  0x0C CURRENT            - 瞬时电流 (mA, signed)
  0x10 REMAINING_CAPACITY - 剩余容量 (mAh)
  0x12 FULL_CHARGE_CAPACITY - 满充容量 (mAh)
  0x14 AVERAGE_CURRENT    - 平均电流 (mA, signed)
  0x2C STATE_OF_CHARGE    - 电量百分比 (0-100)
  0x2E STATE_OF_HEALTH    - 健康度百分比
  0x3C DESIGN_CAPACITY    - 设计容量 (mAh)

公开 API:
  bq27220_get_battery_state(handle, &state) -> 一次性读取所有电池状态

数据结构:
  bq27220_battery_state_t {
    bool is_present;                      // 电池是否存在
    bool has_voltage_mv;  uint16_t voltage_mv;
    bool has_percentage;  uint8_t percentage;        // 0-100
    bool has_temperature_k; uint16_t temperature_k;  // 0.1K
    bool has_remaining_capacity_mah; uint16_t remaining_capacity_mah;
    bool has_full_charge_capacity_mah; uint16_t full_charge_capacity_mah;
    bool has_average_current_ma; int16_t average_current_ma;  // signed
    bool has_state_of_health; uint8_t state_of_health;
  }
```

#### QMI8658 IMU 驱动
```
地址: 0x6B (7-bit)
I2C 总线: 通过 esp_board_periph 框架管理

寄存器布局:
  0x00 WHO_AM_I      - 设备ID (应为 0x05)
  0x02-0x08          - CTRL1~CTRL7 控制寄存器
  0x2E STATUS0       - 数据就绪状态位
  0x30-0x32          - 时间戳 (24-bit)
  0x33-0x38          - 加速度 X/Y/Z (16-bit, little-endian)
  0x39-0x3E          - 陀螺仪 X/Y/Z (16-bit, little-endian)
  0x40-0x41          - 温度 (16-bit, /256 得到摄氏度)

默认配置:
  加速度量程: ±8G (scale = 8.0/32768.0 g/LSB)
  陀螺仪量程: ±2048dps (scale = 2048.0/32768.0 dps/LSB)
  采样率: ODR 480Hz
  启用: 加速度+陀螺仪+温度

公开 API:
  qmi8658_read_sensor_data(handle, &data) -> 读取全部传感器数据
  qmi8658_get_device_id(handle, &id)      -> 读取设备ID

数据结构:
  qmi8658_sensor_data_t {
    bool has_accel;   float accel_x/y/z;    // 单位: g
    bool has_gyro;    float gyro_x/y/z;     // 单位: dps
    bool has_temperature; float temperature; // 单位: °C
    uint64_t timestamp_us;                   // 24-bit硬件时间戳
  }
```

### 1.2 SensorManager 更新后的接口定义

基于 HAL 驱动实际 API，更新 SensorManager 接口：

```cpp
// sensor_manager.hpp - 更新版

#pragma once

#include <cstdint>
#include <string>
#include <mutex>
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// ---- 数据结构 ----

struct DateTime {
    int year;       // 2000+
    int month;      // 1-12
    int day;        // 1-31
    int hour;       // 0-23
    int minute;     // 0-59
    int second;     // 0-59
    int weekday;    // 0=周日, 1=周一, ..., 6=周六
};

struct BatteryInfo {
    int percentage;         // 0-100
    int voltage_mv;         // 电压 mV
    int current_ma;         // 平均电流 mA (正=放电, 负=充电)
    int remaining_mah;      // 剩余容量 mAh
    int full_capacity_mah;  // 满充容量 mAh
    int temperature_c;      // 温度 °C (从0.1K转换)
    int health_percent;     // 健康度 0-100
    bool is_present;        // 电池是否存在
};

struct IMUData {
    float accel_x;      // 加速度 X (g)
    float accel_y;      // 加速度 Y (g)
    float accel_z;      // 加速度 Z (g)
    float gyro_x;       // 陀螺仪 X (dps)
    float gyro_y;       // 陀螺仪 Y (dps)
    float gyro_z;       // 陀螺仪 Z (dps)
    float temperature;  // 芯片温度 °C
    bool has_data;      // 数据是否有效
};

// 步数计数器状态
struct StepCounter {
    int total_steps;        // 总步数
    int today_steps;        // 今日步数
    uint32_t last_reset_day;// 上次重置的日期 (epoch天数)
};

// ---- 更新优先级枚举 ----
enum class SensorPriority {
    REALTIME,   // 实时更新 (1s): 时间
    NORMAL,     // 常规更新 (5s): 电量
    LOW,        // 低频更新 (30s): IMU原始数据
    LAZY,       // 懒更新: 步数 (内部算法驱动)
};

// ---- 传感器更新回调 ----
using SensorUpdateCallback = std::function<void(SensorPriority priority)>;

class SensorManager {
public:
    static SensorManager& get_instance();

    // ===== 初始化 =====
    bool init();
    void deinit();

    // ===== 时间接口 (PCF85063 RTC) =====
    DateTime get_time();
    bool set_time(const DateTime& dt);
    std::string get_time_string();         // "12:34"
    std::string get_time_string_full();    // "12:34:56"
    std::string get_date_string();         // "2026-05-30"
    std::string get_weekday_string();      // "周五"
    int get_weekday_index();               // 0-6

    // ===== 电池接口 (BQ27220 电量计) =====
    BatteryInfo get_battery();
    int get_battery_percentage();          // 0-100
    bool is_battery_low();                 // < 10%
    bool is_battery_charging();            // current < 0
    std::string get_battery_string();      // "85%"

    // ===== IMU接口 (QMI8658) =====
    IMUData get_imu_data();
    StepCounter get_step_counter();
    int get_steps();
    void reset_steps();

    // ===== 更新控制 =====
    void update();                          // 主循环调用
    void register_callback(SensorUpdateCallback cb);
    void set_update_interval(SensorPriority prio, uint32_t interval_ms);

    // ===== 内部实现 =====
private:
    SensorManager() = default;
    ~SensorManager();
    SensorManager(const SensorManager&) = delete;
    SensorManager& operator=(const SensorManager&) = delete;

    // HAL 设备句柄
    void* rtc_handle_ = nullptr;
    void* fuel_gauge_handle_ = nullptr;
    void* imu_handle_ = nullptr;

    // 缓存数据 (减少I2C访问)
    DateTime cached_time_;
    BatteryInfo cached_battery_;
    IMUData cached_imu_;
    StepCounter cached_steps_;

    // 更新时间戳
    uint32_t last_time_update_ = 0;
    uint32_t last_battery_update_ = 0;
    uint32_t last_imu_update_ = 0;

    // 更新间隔 (ms)
    uint32_t time_interval_ = 1000;        // 1秒
    uint32_t battery_interval_ = 5000;     // 5秒
    uint32_t imu_interval_ = 30000;        // 30秒

    // 回调
    SensorUpdateCallback callback_;
    std::mutex mutex_;

    // 内部方法
    bool init_rtc();
    bool init_fuel_gauge();
    bool init_imu();
    void update_time();
    void update_battery();
    void update_imu();
    void update_step_counter();
    std::string format_weekday(int weekday);
};
```

### 1.3 SensorManager 详细实现步骤

```
Step 1: init() 初始化流程
├── 1.1 初始化 I2C 总线 (通过 esp_board_periph 框架)
│   ├── 调用 esp_board_periph_init("i2c0") 获取总线句柄
│   └── 总线参数: SCL频率由板级配置决定
├── 1.2 初始化 RTC (init_rtc)
│   ├── 调用 pcf85063_rtc_init() 注册到 I2C 总线
│   ├── 读取 CONTROL_1 验证通信
│   ├── 确保 RTC 运行 (清除 STOP 位)
│   └── 清除所有挂起的闹钟标志
├── 1.3 初始化电量计 (init_fuel_gauge)
│   ├── 调用 bq27220_fuel_gauge_init() 注册到 I2C 总线
│   ├── 发送 CONTROL 命令读取设备类型验证通信
│   └── 首次读取电池状态填充缓存
├── 1.4 初始化 IMU (init_imu)
│   ├── 调用 qmi8658_imu_init() 注册到 I2C 总线
│   ├── 读取 WHO_AM_I 验证设备ID (0x05)
│   ├── 配置加速度量程 ±8G, 陀螺仪量程 ±2048dps
│   ├── 配置 ODR 480Hz
│   └── 启用加速度+陀螺仪+温度传感器
└── 1.5 初始化步数计数器
    ├── 从 NVS 恢复今日步数
    └── 检查日期是否跨天 (跨天则重置)

Step 2: update() 周期更新流程
├── 2.1 检查时间更新 (每1000ms)
│   ├── 调用 pcf85063_get_time() 读取RTC
│   ├── BCD解码 -> DateTime结构
│   └── 触发 REALTIME 回调
├── 2.2 检查电池更新 (每5000ms)
│   ├── 调用 bq27220_get_battery_state()
│   ├── 读取: SOC%, 电压, 电流, 温度, 容量
│   ├── 温度转换: temp_K/10 - 273.15 -> °C
│   └── 触发 NORMAL 回调
├── 2.3 检查IMU更新 (每30000ms)
│   ├── 调用 qmi8658_read_sensor_data()
│   ├── 检查 STATUS0 数据就绪位
│   ├── 读取加速度/陀螺仪/温度原始值
│   ├── 应用 scale 因子转换物理单位
│   └── 触发 LOW 回调
└── 2.4 步数更新
    ├── 调用加速度数据进行步态检测
    ├── 简单阈值法: |accel_z| > 1.2g 且前后差值 > 0.3g
    └── 更新缓存 + 持久化到NVS (每100步)
```

---

## 二、I2C 通信细节分析

### 2.1 I2C 总线架构

```
ESP32-S3 I2C Master Bus
├── SCL: GPIO (板级配置)
├── SDA: GPIO (板级配置)
└── 设备列表:
    ├── PCF85063 RTC     @ 0x51  (频率: 板级配置)
    ├── BQ27220 电量计   @ 0x55  (频率: 板级配置)
    └── QMI8658 IMU      @ 0x6B  (频率: 板级配置)
```

三个设备共享同一个 I2C 总线，通过不同的设备地址区分。HAL 层使用
`esp_board_periph` 框架统一管理 I2C 总线初始化和设备注册。

### 2.2 通信模式对比

| 项目           | PCF85063 RTC       | BQ27220 电量计      | QMI8658 IMU         |
|---------------|--------------------|--------------------|---------------------|
| I2C 地址       | 0x51               | 0x55               | 0x6B                |
| 数据格式       | BCD 编码            | Little-endian 16-bit | Little-endian 16-bit |
| 单次读取字节   | 7字节 (连续寄存器)   | 2字节/命令          | 6字节 (X/Y/Z)       |
| 超时设置       | 1000ms             | 1000ms             | 1000ms              |
| 写入模式       | 寄存器+值 (2字节)   | 命令+值 (3字节)     | 寄存器+值 (2字节)    |
| 读取模式       | 先写寄存器地址再读   | 先写命令再读2字节   | 先写寄存器地址再读   |

### 2.3 I2C 通信时序估算

```
PCF85063 时间读取:
  写阶段: START + ADDR(W) + REG(0x04) = 3 bytes
  读阶段: RESTART + ADDR(R) + 7 bytes data + NACK + STOP
  总传输: ~12 bytes @ 400kHz = ~240us + 开销 ≈ 300us

BQ27220 完整状态读取 (7次命令):
  每次: 写1字节命令 + 读2字节数据 ≈ 100us
  总计: 7 × 100us + 间隔 ≈ 1ms

QMI8658 传感器数据读取:
  状态读取: 1次 × 100us
  时间戳读取: 1次 × 200us (3字节)
  加速度读取: 1次 × 300us (6字节)
  陀螺仪读取: 1次 × 300us (6字节)
  温度读取: 1次 × 200us (2字节)
  总计: ≈ 1.1ms
```

### 2.4 I2C 总线冲突处理

由于三个传感器共享 I2C 总线，需要注意：
1. HAL 层的 `i2c_master_transmit_receive()` 是原子操作，内含互斥锁
2. SensorManager 的 `update()` 方法在单任务中顺序调用，不会并发访问
3. 如果后续需要多任务访问，需在 SensorManager 加 mutex 保护
4. BQ27220 的多次读取建议使用缓存避免频繁总线访问

---

## 三、时钟页面数据更新策略

### 3.1 更新频率定义

```
┌──────────────────────────────────────────────────────────────────┐
│                    时钟页面数据更新策略                              │
├──────────────┬──────────┬──────────┬─────────────────────────────┤
│ 数据项        │ 更新频率  │ 优先级   │ 触发方式                     │
├──────────────┼──────────┼──────────┼─────────────────────────────┤
│ 时间 (时:分)  │ 1s       │ REALTIME │ 定时器轮询 RTC               │
│ 时间 (秒)     │ 1s       │ REALTIME │ 同上 (可选显示)              │
│ 日期          │ 60s      │ REALTIME │ 分钟变化时更新               │
│ 星期          │ 60s      │ REALTIME │ 分钟变化时更新               │
│ 电量百分比    │ 30s      │ NORMAL   │ 定时器轮询 BQ27220           │
│ 充电状态      │ 5s       │ NORMAL   │ 电流方向变化时更新            │
│ 步数          │ 事件触发  │ LAZY     │ 步态检测算法回调             │
│ 低电警告      │ 30s      │ HIGH     │ 电量 < 10% 时触发           │
└──────────────┴──────────┴──────────┴─────────────────────────────┘
```

### 3.2 UI 更新流程

```
SensorManager.update() 被 LVGL timer 或 FreeRTOS task 周期调用
  │
  ├── [每1s] 读取 RTC -> 缓存时间
  │   └── 触发回调 -> UIManager 判断:
  │       ├── 分钟变化? -> 更新时间显示 + 日期/星期
  │       └── 仅秒变化? -> 如果显示秒则更新秒数
  │
  ├── [每5s] 读取 BQ27220 -> 缓存电池状态
  │   └── 触发回调 -> UIManager 判断:
  │       ├── 电量变化? -> 更新电量图标/百分比
  │       ├── 充电状态变化? -> 更新充电图标
  │       └── 电量 < 10%? -> 显示低电警告
  │
  └── [每30s] 读取 QMI8658 -> 缓存 IMU 数据
      └── 触发回调 -> UIManager 判断:
          └── 步数变化? -> 更新步数显示
```

### 3.3 数据优先级队列

```
优先级从高到低:
1. [CRITICAL] 低电警告 (< 5%) -> 强制显示警告页面
2. [HIGH]     充电状态变化 -> 更新充电图标
3. [REALTIME] 时间更新 -> 每秒刷新时间
4. [NORMAL]   电量更新 -> 每30秒刷新电量
5. [LOW]      步数更新 -> 事件驱动
```

### 3.4 节能策略

```
屏幕亮时:
  - RTC: 1s 轮询 (显示实时时间)
  - BQ27220: 30s 轮询 (节省I2C带宽)
  - QMI8658: 步态检测保持运行, 原始数据30s缓存

屏幕灭时:
  - RTC: 停止轮询 (用esp_timer在亮屏时恢复)
  - BQ27220: 60s 轮询 (仅检测充电插入)
  - QMI8658: 保持运行 (步数持续计数)
  - 可选: 通过 CTRL7 寄存器禁用陀螺仪节省功耗
```

---

## 四、模块依赖关系分析

### 4.1 依赖关系图

```
┌─────────────────────────────────────────────────────────────────┐
│                      模块依赖关系图                               │
├─────────────────────────────────────────────────────────────────┤
│                                                                 │
│  应用层                                                          │
│  ┌──────────────┐  ┌──────────────┐  ┌──────────────┐          │
│  │  UIManager   │  │  TTSManager  │  │ ButtonManager│          │
│  └──────┬───────┘  └──────┬───────┘  └──────┬───────┘          │
│         │                 │                  │                   │
│         │ 读取数据         │ 无直接依赖        │ 无直接依赖        │
│         ▼                 │                  │                   │
│  ┌──────────────┐         │                  │                   │
│  │SensorManager │         │                  │                   │
│  └──────┬───────┘         │                  │                   │
│         │                 │                  │                   │
│  ───────┼─────────────────┼──────────────────┼─────────────     │
│         │                 │                  │                   │
│  服务层  │                 │                  │                   │
│         │          ┌──────┴───────┐   ┌──────┴───────┐          │
│         │          │ AudioPlayer  │   │ GPIO Reader  │          │
│         │          └──────┬───────┘   └──────┬───────┘          │
│         │                 │                  │                   │
│  ───────┼─────────────────┼──────────────────┼─────────────     │
│         │                 │                  │                   │
│  HAL层   │                 │                  │                   │
│  ┌──────┴───────┐  ┌──────┴───────┐   ┌──────┴───────┐          │
│  │ PCF85063     │  │ ES8311/I2S   │   │ GPIO0        │          │
│  │ BQ27220      │  │              │   │              │          │
│  │ QMI8658      │  │              │   │              │          │
│  └──────┬───────┘  └──────────────┘   └──────────────┘          │
│         │                                                        │
│  ───────┼───────────────────────────────────────────────────    │
│         │                                                        │
│  系统层  │                                                        │
│  ┌──────┴───────┐  ┌──────────────┐  ┌──────────────┐          │
│  │ I2C Master   │  │ I2S Driver   │  │ GPIO Driver  │          │
│  │ Bus (esp_    │  │              │  │              │          │
│  │ board_periph)│  │              │  │              │          │
│  └──────────────┘  └──────────────┘  └──────────────┘          │
│                                                                 │
└─────────────────────────────────────────────────────────────────┘
```

### 4.2 依赖矩阵

| 模块            | 依赖项                                    | 被依赖项            |
|----------------|------------------------------------------|-------------------|
| SensorManager  | PCF85063, BQ27220, QMI8658 HAL drivers    | UIManager          |
|                | esp_board_periph (I2C 总线)               |                    |
|                | NVS (步数持久化)                           |                    |
| UIManager      | SensorManager, LVGL                      | 无 (顶层)          |
| TTSManager     | I2S Driver, ES8311, SD Card / SPIFFS      | 无 (独立)          |
| ButtonManager  | GPIO Driver                              | UIManager (回调)   |
| AudioPlayer    | I2S Driver, ES8311 Codec                  | TTSManager         |

### 4.3 初始化顺序

```
Phase 1: 系统初始化 (ESP-IDF 自动完成)
├── I2C Master Bus 初始化 (esp_board_periph)
├── I2S Driver 初始化
└── GPIO Driver 初始化

Phase 2: HAL 设备注册
├── PCF85063 RTC 注册到 I2C Bus
├── BQ27220 电量计注册到 I2C Bus
├── QMI8658 IMU 注册到 I2C Bus
└── ES8311 Codec 初始化

Phase 3: 服务层初始化
├── SensorManager.init()
│   ├── 验证所有传感器通信
│   ├── 读取初始数据填充缓存
│   └── 创建更新定时器/任务
├── AudioPlayer.init()
│   └── I2S 配置 + 功放 GPIO
└── GPIO Reader 初始化

Phase 4: 应用层初始化
├── UIManager.init() (创建 LVGL 页面)
├── TTSManager.init() (注册到 AudioPlayer)
├── ButtonManager.init() (注册 GPIO 中断)
└── 注册回调:
    ├── SensorManager -> UIManager (数据更新)
    ├── ButtonManager -> UIManager (页面切换)
    └── ButtonManager -> PowerManager (息屏/亮屏)
```

### 4.4 关键依赖路径分析

```
时钟页面显示的关键路径 (Critical Path):

  [I2C Bus] -> PCF85063.read_time() -> SensorManager.cache
    -> UIManager.update_watch_face() -> LVGL label update
    -> LVGL render -> LCD framebuffer -> Display

  最大延迟估算:
    I2C 读取: ~300us
    数据处理: ~100us
    LVGL 更新: ~1ms
    LCD 刷新: ~16ms (60fps)
    总计: ~17.5ms (远小于1s更新周期, 满足要求)

电池状态更新的关键路径:

  [I2C Bus] -> BQ27220.get_battery_state() (7次读取 ~1ms)
    -> SensorManager.cache -> UIManager.update_battery_icon()
    -> LVGL image update -> Display

  最大延迟: ~2ms + 16ms ≈ 18ms (远小于30s更新周期)

TTS 播放的关键路径 (与传感器无关):

  SD Card -> WAV read -> AudioPlayer.buffer -> I2S write
    -> ES8311 DAC -> Speaker

  注意: TTS 播放期间 I2S DMA 传输, 不阻塞 I2C 总线
```

---

## 五、风险评估与建议

### 5.1 已识别风险

| 风险                    | 影响    | 缓解措施                                  |
|------------------------|--------|----------------------------------------|
| I2C 总线竞争            | 低     | HAL层已内置互斥, 单任务顺序读取即可        |
| BQ27220 首次读取慢      | 低     | init()中预读一次填充缓存                  |
| QMI8658 步数算法精度    | 中     | 第一阶段使用简单阈值法, 后续可优化          |
| RTC 时间精度漂移        | 低     | PCF85063 精度 ±3ppm (约 ±1.6min/年)       |
| 电量百分比跳变           | 低     | BQ27220 内置平滑算法, SOC直接读取即可       |
| NVS 写入频繁磨损         | 低     | 每100步写一次, Flash 擦写寿命足够          |

### 5.2 设计建议

1. **SensorManager 应使用 FreeRTOS Task 而非 LVGL Timer**
   - 原因: I2C 读取可能阻塞, 不应在 LVGL timer (主UI线程) 中执行
   - 建议: 创建独立 task, 通过消息队列通知 UI 更新

2. **缓存策略应区分"脏数据"和"新鲜数据"**
   - 时间: 每秒从 RTC 读取, 缓存有效期 1s
   - 电量: 每30s读取, 缓存有效期 30s
   - IMU: 每30s读取, 步数在读取时内部计算

3. **错误处理策略**
   - I2C 读取失败: 重试1次, 失败则使用缓存数据
   - 连续3次失败: 标记传感器离线, 使用备选数据源
   - RTC 失败: 使用 ESP32 系统时间 (SNTP同步后)
   - BQ27220 失败: 显示"--%" 表示未知
   - QMI8658 失败: 步数暂停计数, 不清零

4. **第一阶段可简化项**
   - 步数算法: 先不做, 在UI上显示"功能开发中"
   - 温度显示: 第一阶段不在时钟页面显示
   - 闹钟功能: 第一阶段不实现

---

## 六、评审结论

### 6.1 接口完整性检查

| 检查项                    | 状态  | 说明                           |
|--------------------------|------|-------------------------------|
| SensorManager 接口定义    | ✅  | 基于实际HAL API, 接口完整       |
| 数据结构定义              | ✅  | DateTime/BatteryInfo/IMUData   |
| I2C 通信分析              | ✅  | 三个设备通信细节已梳理           |
| 更新策略定义              | ✅  | 频率/优先级/节能策略已明确       |
| 模块依赖分析              | ✅  | 依赖矩阵和初始化顺序已确定       |
| 风险评估                  | ✅  | 6项风险已识别并有缓解措施        |

### 6.2 待确认事项

1. I2C 总线 SCL/SDA 的具体 GPIO 引脚号 (需查看板级 Kconfig)
2. BQ27220 的 Design Capacity 是否需要写入校准值
3. QMI8658 的步态检测算法是否使用官方 pedometer 库
4. NVS 命名空间和键名规范

### 6.3 下一步行动

1. 基于本报告更新 stage1_design.md 中的 SensorManager 实现
2. 实现 SensorManager 核心代码并编译验证
3. 准备 TTSManager 的类似设计评审
4. 准备 ButtonManager 的类似设计评审

---

报告生成时间: 2026-05-30
