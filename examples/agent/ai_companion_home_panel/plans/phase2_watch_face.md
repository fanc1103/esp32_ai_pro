# 阶段二：时钟页面

> 预计时间: 1 天
> 前置依赖: 阶段一（基础架构）

---

## 目标

实现时钟表盘页面，显示时间、日期、电量、步数、表情状态。

---

## 任务清单

### 2.1 时钟页面布局

- [ ] 设计时钟页面 UI 布局
```
┌────────────────────────────┐
│                            │
│         12:34              │  ← 大字体时间
│        2026-05-30          │  ← 日期
│         周五               │  ← 星期
│                            │
│    🔋 85%  👟 1234步       │  ← 电量、步数
│                            │
│    😊 happy                │  ← 当前表情
│                            │
│      上滑进入设置           │  ← 提示文字
└────────────────────────────┘
```

- [ ] 实现 WATCH_FACE 页面绘制
- [ ] 实现时间显示（大字体）
- [ ] 实现日期显示
- [ ] 实现星期显示

### 2.2 传感器数据读取

- [ ] 从 RTC PCF85063 读取时间
```cpp
struct DateTime {
    int year;
    int month;
    int day;
    int hour;
    int minute;
    int second;
    int weekday;  // 0=周日, 1=周一, ...
};

DateTime read_rtc_time();
```

- [ ] 从 BQ27220 读取电量
```cpp
struct BatteryInfo {
    int percentage;     // 电量百分比
    int voltage_mv;     // 电压 (mV)
    int current_ma;     // 电流 (mA)
    int temperature;    // 温度 (0.1K)
};

BatteryInfo read_battery();
```

- [ ] 从 QMI8658 读取步数
```cpp
struct IMUData {
    int steps;          // 步数
    float accel_x;      // 加速度 X
    float accel_y;      // 加速度 Y
    float accel_z;      // 加速度 Z
    float gyro_x;       // 陀螺仪 X
    float gyro_y;       // 陀螺仪 Y
    float gyro_z;       // 陀螺仪 Z
};

IMUData read_imu();
```

### 2.3 数据更新

- [ ] 实现定时更新（每秒更新时间，每分钟更新电量/步数）
- [ ] 实现数据变化时自动刷新显示
- [ ] 实现低电量警告（< 10% 显示红色）

### 2.4 表情状态显示

- [ ] 显示当前 AI 表情状态
- [ ] 表情名称显示（happy, sad, thinking 等）
- [ ] 点击表情区域切换表情（测试用）

---

## 文件清单

| 文件 | 操作 | 说明 |
|------|------|------|
| `main/modules/ui_manager.cpp` | 修改 | 实现 WATCH_FACE 页面 |
| `main/modules/sensor_manager.hpp` | 新建 | 传感器管理器头文件 |
| `main/modules/sensor_manager.cpp` | 新建 | 传感器管理器实现 |

---

## 验证标准

- [ ] 时间正确显示（与 RTC 同步）
- [ ] 日期和星期正确显示
- [ ] 电量百分比正确显示
- [ ] 步数正确显示
- [ ] 表情状态正确显示
- [ ] 数据每秒/每分钟自动更新
- [ ] 低电量时显示警告

---

## 参考代码

**RTC 时间读取**:
```cpp
DateTime read_rtc_time() {
    // I2C 读取 PCF85063 寄存器
    uint8_t reg = 0x04;  // 时间寄存器起始地址
    uint8_t data[7];
    i2c_read(PCF85063_ADDR, reg, data, 7);
    
    DateTime dt;
    dt.second = bcd_to_dec(data[0] & 0x7F);
    dt.minute = bcd_to_dec(data[1] & 0x7F);
    dt.hour = bcd_to_dec(data[2] & 0x3F);
    dt.day = bcd_to_dec(data[3] & 0x3F);
    dt.weekday = data[4] & 0x07;
    dt.month = bcd_to_dec(data[5] & 0x1F);
    dt.year = 2000 + bcd_to_dec(data[6]);
    
    return dt;
}
```

**电量读取**:
```cpp
BatteryInfo read_battery() {
    BatteryInfo info;
    info.percentage = bq27220_read_soc();        // 电量百分比
    info.voltage_mv = bq27220_read_voltage();    // 电压
    info.current_ma = bq27220_read_current();    // 电流
    info.temperature = bq27220_read_temperature(); // 温度
    return info;
}
```
