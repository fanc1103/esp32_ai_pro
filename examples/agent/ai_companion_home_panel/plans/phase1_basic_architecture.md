# 阶段一：基础架构

> 预计时间: 1-2 天
> 前置依赖: 无

---

## 目标

搭建 UI 页面导航、手势识别、按钮管理的基础架构，为后续页面开发做准备。

---

## 任务清单

### 1.1 页面导航架构

- [ ] 更新 UIPage 枚举，添加所有页面类型
```cpp
enum class UIPage {
    NAVIGATION,      // 0 - 导航信息
    WATCH_FACE,      // 1 - 时钟表盘（默认首页）
    HOME_CONTROL,    // 2 - 家居控制
    AI_CHAT,         // 3 - AI 对话
    SETTINGS,        // 4 - 设置页面
    DEVICE_DETAIL,   // 5 - 设备详情
    CHAT_DETAIL,     // 6 - AI 对话详情
};
```

- [ ] 实现页面导航状态机
- [ ] 实现 switch_page() 方法，支持页面切换动画
- [ ] 实现页面切换时的回调通知

### 1.2 手势识别优化

- [ ] 优化触摸坐标获取
- [ ] 实现滑动方向识别（上/下/左/右）
- [ ] 实现滑动距离阈值（> 50px）
- [ ] 实现滑动速度检测（> 100px/s）
- [ ] 实现长按检测（> 500ms）
- [ ] 实现双击检测（间隔 < 300ms）
- [ ] 实现防抖（间隔 < 50ms 忽略）

### 1.3 按钮管理器框架

- [ ] 创建 button_manager.hpp/cpp
- [ ] 实现 ButtonMode 枚举
```cpp
enum class ButtonMode {
    DEFAULT,         // 通用模式
    AI_CHAT,         // AI 对话模式
    NAVIGATION,      // 导航模式
    MUSIC_PLAYER,    // 音乐播放模式
};
```

- [ ] 实现 ButtonEvent 枚举
```cpp
enum class ButtonEvent {
    SINGLE_CLICK,
    DOUBLE_CLICK,
    TRIPLE_CLICK,
    MEDIUM_PRESS,
    LONG_PRESS,
    EXTRA_LONG_PRESS,
};
```

- [ ] 实现 GPIO0 按钮读取
- [ ] 实现按钮状态机（IDLE → PRESSED → 等待 → 事件）
- [ ] 实现页面切换时自动切换按钮模式

### 1.4 基础 UI 框架

- [ ] 实现 UIManager::init() 初始化流程
- [ ] 实现 UIManager::start() 启动更新
- [ ] 实现 UIManager::stop() 停止更新
- [ ] 实现页面切换动画框架

---

## 文件清单

| 文件 | 操作 | 说明 |
|------|------|------|
| `main/modules/ui_manager.hpp` | 修改 | 更新 UIPage 枚举 |
| `main/modules/ui_manager.cpp` | 修改 | 实现页面导航、手势识别 |
| `main/modules/button_manager.hpp` | 新建 | 按钮管理器头文件 |
| `main/modules/button_manager.cpp` | 新建 | 按钮管理器实现 |

---

## 验证标准

- [ ] 可以通过滑动切换 7 个页面
- [ ] 可以识别上/下/左/右滑动
- [ ] 可以识别长按和双击
- [ ] 按钮模式随页面自动切换
- [ ] 页面切换有动画效果

---

## 参考代码

**手势识别参考**:
```cpp
void UIManager::handle_touch(int x, int y) {
    static int start_x = -1, start_y = -1;
    static uint32_t start_time = 0;
    
    if (start_x == -1) {
        // 触摸开始
        start_x = x;
        start_y = y;
        start_time = millis();
    } else {
        // 触摸结束
        int dx = x - start_x;
        int dy = y - start_y;
        uint32_t duration = millis() - start_time;
        
        if (abs(dx) > SWIPE_THRESHOLD || abs(dy) > SWIPE_THRESHOLD) {
            // 滑动
            if (abs(dx) > abs(dy)) {
                handle_swipe(dx > 0 ? 3 : 2);  // 右:左
            } else {
                handle_swipe(dy > 0 ? 1 : 0);  // 下:上
            }
        } else if (duration > LONG_PRESS_THRESHOLD) {
            // 长按
            handle_long_press(x, y);
        } else {
            // 点击
            handle_click(x, y);
        }
        
        start_x = -1;
        start_y = -1;
    }
}
```
