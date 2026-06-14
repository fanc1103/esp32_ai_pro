# ESP32-S3-Touch-LCD-1.85B 适配总结

## 一、已完成的适配工作

### 1. 板子基础配置
- ✅ board_info.yaml - 板子基本信息
- ✅ board_devices.yaml - 设备配置
- ✅ board_peripherals.yaml - 引脚映射
- ✅ sdkconfig.defaults.board - SDK 配置

### 2. 硬件驱动支持

| 外设 | 芯片 | 状态 | 说明 |
|------|------|------|------|
| LCD 显示 | ST77916 | ✅ 已有驱动 | 360×360 QSPI 接口 |
| 触摸屏 | CST816S | ✅ 已有驱动 | I2C 0x15 |
| 音频 DAC | ES8311 | ✅ 已有驱动 | I2C 0x30 |
| 音频 ADC | ES7210 | ✅ 已有驱动 | I2C 0x80，回声消除 |
| 电量检测 | BQ27220 | ✅ 新建驱动 | I2C 0x55，燃料计 |
| SD 卡 | SDMMC | ✅ 已有支持 | 4-bit 模式 |
| IMU | QMI8658 | ✅ 新建驱动 | I2C 0x6B，六轴传感器 |
| RTC | PCF85063 | ✅ 新建驱动 | I2C 0x51，实时时钟 |

### 3. BQ27220 驱动功能
- 电压读取 (mV)
- 电量百分比 (0-100%)
- 剩余容量 (mAh)
- 满充容量 (mAh)
- 平均电流 (mA)
- 温度 (0.1K)
- 健康状态 (SOH %)

### 4. QMI8658 IMU 驱动功能
- 加速度计 (±2g/±4g/±8g/±16g)
- 陀螺仪 (±16~±2048 dps)
- 温度传感器
- 可配置输出数据率 (7.5Hz~1920Hz)
- 硬件 FIFO 支持
- 运动检测和唤醒

### 5. PCF85063 RTC 驱动功能
- 完整日历功能 (秒到年)
- 可编程闹钟
- 定时器功能
- 时钟输出
- 自动闰年校正
- 电池备份支持
- RAM 字节存储用户数据

---

## 二、项目整体功能框架

### HAL 层（硬件抽象层）
- **Interface**: 定义统一硬件接口（音频、显示、触摸、存储、电源）
- **Adaptor**: 特定开发板的接口实现
- **Boards**: 板级 YAML 配置（外设拓扑、引脚分配、驱动参数）

### Service 层（系统服务）
- **WiFi**: Wi-Fi 连接管理、AP 扫描、SoftAP
- **Audio**: 音频播放、编码解码、音量控制
- **Video**: 视频编解码（H.264, MJPEG）
- **NVS**: 非易失性存储
- **SNTP**: 网络时间同步
- **Device**: HAL 硬件抽象层控制
- **Manager**: 服务生命周期管理、RPC 通信
- **Custom**: 自定义服务扩展

### Agent 层（AI 代理）
- **OpenAI**: OpenAI API 集成
- **Coze**: Coze API 集成
- **XiaoZhi**: 小智 API 集成
- **Manager**: 代理生命周期管理

### Expression 层（表情系统）
- **Emote**: 表情集、动画集、事件消息集

---

## 三、已支持的开发板

| 板子 | 厂商 | 芯片 | 特点 |
|------|------|------|------|
| esp32_s3_touch_lcd_1_85b | Waveshare | ESP32-S3 | LCD 1.85"、BQ27220 电量计、QMI8658 IMU、PCF85063 RTC |
| esp32_s3_touch_amoled_1_75c | Waveshare | ESP32-S3 | AMOLED 1.75"、AXP2101 电源 |
| esp32_s3_touch_amoled_1_8 | Waveshare | ESP32-S3 | AMOLED 1.8"、AXP2101 电源 |
| esp32_s3_touch_amoled_2_16 | Waveshare | ESP32-S3 | AMOLED 2.16"、AXP2101 电源 |
| esp_vocat_board_v1_0 | Espressif | ESP32-S3 | AI 宠物伴侣 |
| esp_vocat_board_v1_2 | Espressif | ESP32-S3 | AI 宠物伴侣 |
| esp_box_3 | Espressif | ESP32-S3 | 智能音箱 |
| esp32_s3_korvo2_v3 | Espressif | ESP32-S3 | 语音开发板 |
| esp32_p4_function_ev | Espressif | ESP32-P4 | 功能评估板 |
| esp_sensair_shuttle | Espressif | ESP32-C5 | 传感器模块 |
| rymcu_bigsmart | RYMCU | ESP32-S3 | 智能开发板 |

---

## 四、后续可做的方向

### 1. 完善当前板子适配
- [x] **IMU 驱动** - QMI8658 六轴传感器
  - 加速度计 XYZ
  - 陀螺仪 XYZ
  - 用于姿态检测、计步等
- [x] **RTC 驱动** - PCF85063 实时时钟
  - 时间读写
  - 闹钟功能
  - 低功耗定时唤醒
- [ ] **电池校准** - BQ27220 参数配置
  - 设计容量
  - 截止电压
  - 循环学习

### 2. 功能扩展
- [ ] **AI 语音交互**
  - 集成 OpenAI/Coze/XiaoZhi 代理
  - 语音唤醒词
  - 实时语音对话
- [ ] **表情动画系统**
  - 基于 Emote 的表情显示
  - 语音驱动表情变化
  - 自定义表情包
- [ ] **传感器融合**
  - IMU + 触摸手势
  - 姿态识别
  - 活动检测

### 3. 应用场景开发
- [ ] **智能手表/手环**
  - 时间显示
  - 运动监测
  - 消息通知
  - 电量管理
- [ ] **AI 伴侣设备**
  - 语音交互
  - 表情反馈
  - 情感计算
- [ ] **智能家居控制面板**
  - 设备控制
  - 场景联动
  - 状态显示

### 4. 性能优化
- [ ] **低功耗模式**
  - BQ27220 电量监测
  - 动态频率调节
  - 外设电源管理
- [ ] **UI 优化**
  - LVGL 集成
  - 流畅动画
  - 触摸反馈

### 5. 开发工具
- [ ] **调试工具**
  - 电量可视化
  - 传感器数据绘图
  - 性能分析
- [ ] **OTA 升级**
  - 固件更新
  - 分区管理
  - 回滚机制

---

## 五、快速开始

### 编译
```bash
cd /home/fanc/Downloads/esp-brookesia-master/esp-brookesia-master
idf.py set-target esp32s3
idf.py build
```

### 烧录
```bash
idf.py -p /dev/ttyUSB0 flash monitor
```

### 验证驱动
烧录后查看串口日志，应能看到：
```
I (xxx) BQ27220_FUEL_GAUGE: Initializing BQ27220 fuel gauge
I (xxx) BQ27220_FUEL_GAUGE: BQ27220 device type: 0x0220
I (xxx) BQ27220_FUEL_GAUGE: BQ27220 fuel gauge initialized successfully

I (xxx) QMI8658_IMU: Initializing QMI8658 IMU sensor
I (xxx) QMI8658_IMU: QMI8658 device ID: 0x05
I (xxx) QMI8658_IMU: QMI8658 IMU sensor initialized successfully

I (xxx) PCF85063_RTC: Initializing PCF85063 RTC
I (xxx) PCF85063_RTC: PCF85063 control register: 0x00
I (xxx) PCF85063_RTC: PCF85063 RTC initialized successfully
```

---

## 六、参考文档

- ESP-Brookesia 文档: https://docs.espressif.com/projects/esp-brookesia
- ESP-IDF 编程指南: https://docs.espressif.com/projects/esp-idf
- BQ27220 数据手册: TI 官网
- ST77916 数据手册: Sitronix 官网
- QMI8658 数据手册: QST 官网
- PCF85063 数据手册: NXP 官网
