# 阶段六：导航页面

> 预计时间: 2-3 天
> 前置依赖: 阶段一（基础架构）

---

## 目标

实现导航信息页面，支持从手机同步导航路线，显示方向箭头、距离、预计到达时间。

---

## 任务清单

### 6.1 导航页面布局

- [ ] 设计 NAVIGATION 页面 UI
```
┌────────────────────────────┐
│  🧭 导航              ←    │
├────────────────────────────┤
│                            │
│         ↗️                 │  ← 方向箭头（旋转）
│        45°                 │  ← 当前朝向
│                            │
│  ┌────────────────────┐   │
│  │  📍 目的地名称      │   │  ← 目的地名称
│  │  距离: 1.2 km       │   │  ← 剩余距离
│  │  预计: 5 分钟        │   │  ← 预计到达时间
│  └────────────────────┘   │
│                            │
│  ┌────────────────────┐   │
│  │     ➡️ 右转         │   │  ← 下一步动作
│  │   进入 XX 路        │   │  ← 道路名称
│  └────────────────────┘   │
│                            │
│  ──────────────────────── │
│  当前: 31.23°N 121.47°E   │  ← 经纬度
│  速度: 3.2 km/h            │  ← 当前速度
│  海拔: 12 m                │  ← 海拔高度
│                            │
│  ┌────────────────────┐   │
│  │     结束导航        │   │  ← 结束按钮
│  └────────────────────┘   │
│                            │
└────────────────────────────┘
```

- [ ] 实现 NAVIGATION 页面绘制
- [ ] 实现方向箭头旋转（基于 IMU）
- [ ] 实现目的地信息显示
- [ ] 实现转弯指示显示
- [ ] 实现位置信息显示

### 6.2 导航数据管理

- [ ] 创建 navigation.hpp/cpp
- [ ] 定义导航数据结构

```cpp
struct NavigationData {
    std::string destination;    // 目的地名称
    uint16_t distance;          // 剩余距离 (米)
    uint16_t eta;               // 预计到达时间 (秒)
    uint8_t next_action;        // 下一步动作 (0=直行, 1=左转, 2=右转, 3=到达)
    std::string next_road;      // 下一条道路名称
    int16_t bearing;            // 目标方向 (0-359°)
    float latitude;             // 当前纬度
    float longitude;            // 当前经度
    float speed;                // 当前速度 (km/h)
    float altitude;             // 海拔高度 (m)
};
```

- [ ] 实现导航数据更新
- [ ] 实现导航状态管理

### 6.3 BLE 通信

- [ ] 实现 BLE GATT 服务
- [ ] 定义 Navigation Service UUID
- [ ] 实现 Navigation Data Characteristic (Notify)
- [ ] 实现 Navigation Command Characteristic (Write)
- [ ] 实现数据接收和解析

```cpp
// BLE GATT 服务
// Service UUID: 0x1820 (Navigation Service)
// Characteristic: 0x2A37 (Navigation Data) - Notify
// Characteristic: 0x2A38 (Navigation Command) - Write

class NavigationBLE {
public:
    bool init();
    void start();
    void stop();
    
    using DataCallback = std::function<void(const NavigationData&)>;
    void set_data_callback(DataCallback cb);
};
```

### 6.4 方向箭头旋转

- [ ] 从 QMI8658 IMU 读取方向数据
- [ ] 计算当前朝向（陀螺仪/磁力计）
- [ ] 实现箭头旋转绘制

```cpp
// 方向计算
float calculate_heading(float accel_x, float accel_y, float accel_z,
                       float mag_x, float mag_y, float mag_z) {
    // 计算俯仰角和横滚角
    float pitch = atan2(accel_y, sqrt(accel_x * accel_x + accel_z * accel_z));
    float roll = atan2(-accel_x, accel_z);
    
    // 补偿磁力计数据
    float mag_x_comp = mag_x * cos(pitch) + mag_z * sin(pitch);
    float mag_y_comp = mag_x * sin(roll) * sin(pitch) + mag_y * cos(roll) - mag_z * sin(roll) * cos(pitch);
    
    // 计算航向角
    float heading = atan2(mag_y_comp, mag_x_comp) * 180.0 / M_PI;
    if (heading < 0) heading += 360.0;
    
    return heading;
}
```

### 6.5 导航播报

- [ ] 实现导航语音提示
- [ ] 预设导航语音片段
- [ ] 实现自动播报（距离路口 500 米、100 米时）

```
导航语音片段:
├─ front.wav        # "前方"
├─ distance_100.wav # "100米"
├─ distance_200.wav # "200米"
├─ distance_500.wav # "500米"
├─ distance_1km.wav # "1公里"
├─ go_straight.wav  # "直行"
├─ turn_left.wav    # "左转"
├─ turn_right.wav   # "右转"
└─ arrive.wav       # "到达目的地"
```

### 6.6 结束导航

- [ ] 实现"结束导航"按钮
- [ ] 清除导航数据
- [ ] 返回时钟页面

---

## 文件清单

| 文件 | 操作 | 说明 |
|------|------|------|
| `main/modules/ui_manager.cpp` | 修改 | 实现 NAVIGATION 页面 |
| `main/modules/navigation.hpp` | 新建 | 导航管理器头文件 |
| `main/modules/navigation.cpp` | 新建 | 导航管理器实现 |

---

## 验证标准

- [ ] 导航页面正确显示
- [ ] 方向箭头正确旋转
- [ ] 目的地信息正确显示
- [ ] 转弯指示正确显示
- [ ] 位置信息正确显示
- [ ] BLE 可以接收导航数据
- [ ] 导航播报可以播放
- [ ] 结束导航可以清除数据

---

## 通信协议

```json
// 手机 App → ESP32 (BLE Notify)
{
  "type": "navigation",
  "action": "update",
  "data": {
    "destination": "家",
    "distance": 1200,
    "eta": 300,
    "next_action": "turn_right",
    "next_road": "南京西路",
    "bearing": 45,
    "latitude": 31.2304,
    "longitude": 121.4737,
    "speed": 3.2,
    "altitude": 12
  }
}

// 手机 App → ESP32 (BLE Notify)
{
  "type": "navigation",
  "action": "stop"
}
```
