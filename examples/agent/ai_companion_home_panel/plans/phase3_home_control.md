# 阶段三：家居控制

> 预计时间: 1-2 天
> 前置依赖: 阶段一（基础架构）

---

## 目标

实现家居控制页面，支持设备卡片显示、开/关切换、设备详情查看。

---

## 任务清单

### 3.1 家居控制页面布局

- [ ] 设计 HOME_CONTROL 页面 UI 布局
```
┌────────────────────────────┐
│  🏠 智能家居          🔧   │
├────────────────────────────┤
│                            │
│  ┌────────┐  ┌────────┐   │
│  │ 💡     │  │ ❄️     │   │
│  │ 客厅灯  │  │  空调   │   │
│  │  开启   │  │  26°C  │   │
│  └────────┘  └────────┘   │
│                            │
│  ┌────────┐  ┌────────┐   │
│  │ 💡     │  │ 🌀     │   │
│  │ 卧室灯  │  │  风扇   │   │
│  │  关闭   │  │  关闭   │   │
│  └────────┘  └────────┘   │
│                            │
│  ┌────────────────────┐   │
│  │ 🎬 场景模式         │   │
│  └────────────────────┘   │
│                            │
└────────────────────────────┘
```

- [ ] 实现 HOME_CONTROL 页面绘制
- [ ] 实现设备卡片布局（2x2 网格）
- [ ] 实现设备图标显示
- [ ] 实现设备名称显示
- [ ] 实现设备状态显示（开/关、温度等）

### 3.2 设备管理

- [ ] 创建 home_control.hpp/cpp
- [ ] 定义设备数据结构
```cpp
struct SmartDevice {
    std::string id;           // 设备 ID
    std::string name;         // 设备名称
    std::string type;         // 设备类型 (light, ac, fan, ...)
    bool is_on;               // 开关状态
    int brightness;           // 亮度 (0-100)
    int temperature;          // 温度 (空调)
    int speed;                // 风速 (风扇)
    std::string icon;         // 图标
};
```

- [ ] 实现设备列表管理
- [ ] 实现设备状态更新
- [ ] 实现设备开/关切换

### 3.3 设备控制

- [ ] 点击设备卡片 → 切换开/关
- [ ] 长按设备卡片 → 进入设备详情
- [ ] 实现设备控制命令发送（MQTT/HTTP）

### 3.4 设备详情页面

- [ ] 设计 DEVICE_DETAIL 页面 UI 布局
```
┌────────────────────────────┐
│  💡 客厅灯          ← 返回 │
├────────────────────────────┤
│                            │
│         ┌─────┐            │
│         │ 💡  │            │
│         └─────┘            │
│          已开启             │
│                            │
│  亮度                      │
│  ████████████░░░ 75%       │
│                            │
│  ┌────────────────────┐   │
│  │     关 闭 灯 光     │   │
│  └────────────────────┘   │
│                            │
└────────────────────────────┘
```

- [ ] 实现 DEVICE_DETAIL 页面绘制
- [ ] 实现设备图标和状态显示
- [ ] 实现亮度滑块调节
- [ ] 实现色温滑块调节（如果支持）
- [ ] 实现开/关按钮

### 3.5 场景管理

- [ ] 定义场景数据结构
```cpp
struct Scene {
    std::string id;
    std::string name;
    std::string icon;
    std::vector<std::string> device_actions;  // 设备动作列表
};
```

- [ ] 实现场景列表显示
- [ ] 实现场景执行
- [ ] 预设场景：回家模式、睡眠模式、离家模式、观影模式

---

## 文件清单

| 文件 | 操作 | 说明 |
|------|------|------|
| `main/modules/ui_manager.cpp` | 修改 | 实现 HOME_CONTROL 页面 |
| `main/modules/home_control.hpp` | 新建 | 家居控制头文件 |
| `main/modules/home_control.cpp` | 新建 | 家居控制实现 |

---

## 验证标准

- [ ] 设备卡片正确显示（图标、名称、状态）
- [ ] 点击设备卡片可以切换开/关
- [ ] 长按设备卡片可以进入详情
- [ ] 设备详情页面显示正确
- [ ] 亮度滑块可以调节
- [ ] 场景可以执行

---

## 参考代码

**设备卡片绘制**:
```cpp
void draw_device_card(int x, int y, const SmartDevice& device) {
    // 绘制卡片背景
    draw_rounded_rect(x, y, CARD_WIDTH, CARD_HEIGHT, 10, COLOR_BG);
    
    // 绘制设备图标
    draw_icon(x + 20, y + 20, device.icon, device.is_on ? COLOR_ON : COLOR_OFF);
    
    // 绘制设备名称
    draw_text(x + 20, y + 60, device.name, COLOR_TEXT);
    
    // 绘制状态
    std::string status = device.is_on ? "开启" : "关闭";
    draw_text(x + 20, y + 80, status, device.is_on ? COLOR_ON : COLOR_OFF);
}
```

**设备开/关切换**:
```cpp
void toggle_device(const std::string& device_id) {
    SmartDevice& device = get_device(device_id);
    device.is_on = !device.is_on;
    
    // 发送控制命令
    if (mqtt_client.is_connected()) {
        std::string topic = "home/" + device.id + "/set";
        std::string payload = device.is_on ? "ON" : "OFF";
        mqtt_client.publish(topic, payload);
    }
    
    // 更新显示
    refresh_ui();
}
```
