# 阶段八：按钮控制

> 预计时间: 1-2 天
> 前置依赖: 阶段一（基础架构）

---

## 目标

实现两个物理按钮的控制逻辑，支持 PWR 按钮电源管理、BOOT 按钮页面特定操作、快捷菜单。

---

## 任务清单

### 8.1 PWR 按钮控制

- [ ] 实现 PWR 按钮读取
- [ ] 实现短按亮屏/息屏切换
- [ ] 实现长按 3 秒显示快捷菜单
- [ ] 实现长按 5 秒强制关机

```cpp
// PWR 按钮操作
enum class PWRButtonEvent {
    SHORT_PRESS,    // 短按 - 亮屏/息屏
    LONG_PRESS_3S,  // 长按 3 秒 - 快捷菜单
    LONG_PRESS_5S,  // 长按 5 秒 - 强制关机
};

void handle_pwr_button(PWRButtonEvent event) {
    switch (event) {
        case PWRButtonEvent::SHORT_PRESS:
            if (screen_on_) {
                screen_off();
            } else {
                screen_on();
            }
            break;
        case PWRButtonEvent::LONG_PRESS_3S:
            show_quick_menu();
            break;
        case PWRButtonEvent::LONG_PRESS_5S:
            force_power_off();
            break;
    }
}
```

### 8.2 BOOT 按钮控制

- [ ] 实现 BOOT 按钮读取（GPIO0）
- [ ] 实现按钮状态机
- [ ] 实现单击、双击、三击检测
- [ ] 实现中按、长按检测

```cpp
// BOOT 按钮状态机
enum class ButtonState {
    IDLE,
    PRESSED,
    WAIT_DOUBLE_CLICK,
    WAIT_TRIPLE_CLICK,
    HELD_1,      // 1-2 秒
    HELD_2,      // 3-5 秒
    HELD_3,      // > 5 秒
};

// 按钮事件
enum class ButtonEvent {
    SINGLE_CLICK,
    DOUBLE_CLICK,
    TRIPLE_CLICK,
    MEDIUM_PRESS,    // 1-2 秒
    LONG_PRESS,      // 3-5 秒
    EXTRA_LONG_PRESS // > 5 秒
};
```

### 8.3 按钮模式管理

- [ ] 实现 ButtonMode 枚举
- [ ] 实现页面切换时自动切换按钮模式
- [ ] 实现按钮事件分发

```cpp
// 按钮模式
enum class ButtonMode {
    DEFAULT,         // 通用模式
    AI_CHAT,         // AI 对话模式
    NAVIGATION,      // 导航模式
    MUSIC_PLAYER,    // 音乐播放模式
};

// 模式切换
void switch_page(UIPage page) {
    current_page_ = page;
    
    // 根据页面设置按钮模式
    switch (page) {
        case UIPage::AI_CHAT:
        case UIPage::CHAT_DETAIL:
            button_mode_ = ButtonMode::AI_CHAT;
            break;
        case UIPage::NAVIGATION:
            button_mode_ = ButtonMode::NAVIGATION;
            break;
        default:
            button_mode_ = ButtonMode::DEFAULT;
            break;
    }
}
```

### 8.4 通用模式操作

- [ ] 实现短按确认/进入
- [ ] 实现中按返回首页
- [ ] 实现长按显示快捷菜单
- [ ] 实现超长按关机/重启

```cpp
void handle_default_button(ButtonEvent event) {
    switch (event) {
        case ButtonEvent::SINGLE_CLICK:
            // 确认/进入
            handle_confirm();
            break;
        case ButtonEvent::MEDIUM_PRESS:
            // 返回首页
            switch_page(UIPage::WATCH_FACE);
            break;
        case ButtonEvent::LONG_PRESS:
            // 快捷菜单
            show_quick_menu();
            break;
        case ButtonEvent::EXTRA_LONG_PRESS:
            // 关机/重启
            show_power_menu();
            break;
    }
}
```

### 8.5 AI 对话模式操作

- [ ] 实现短按开始/停止语音对话
- [ ] 实现双击停止当前播报
- [ ] 实现中按返回首页
- [ ] 实现长按显示快捷菜单

```cpp
void handle_ai_chat_button(ButtonEvent event) {
    switch (event) {
        case ButtonEvent::SINGLE_CLICK:
            // 开始/停止语音对话
            if (voice_manager.is_recording()) {
                voice_manager.stop_recording();
            } else {
                voice_manager.start_recording();
            }
            break;
        case ButtonEvent::DOUBLE_CLICK:
            // 停止当前播报
            voice_manager.stop_speaking();
            break;
        case ButtonEvent::MEDIUM_PRESS:
            // 返回首页
            switch_page(UIPage::WATCH_FACE);
            break;
        case ButtonEvent::LONG_PRESS:
            // 快捷菜单
            show_quick_menu();
            break;
    }
}
```

### 8.6 导航模式操作

- [ ] 实现短按重复播报导航提示
- [ ] 实现双击结束导航
- [ ] 实现中按返回首页
- [ ] 实现长按显示快捷菜单

```cpp
void handle_navigation_button(ButtonEvent event) {
    switch (event) {
        case ButtonEvent::SINGLE_CLICK:
            // 重复播报导航提示
            navigation.repeat_last_announcement();
            break;
        case ButtonEvent::DOUBLE_CLICK:
            // 结束导航
            navigation.stop();
            switch_page(UIPage::WATCH_FACE);
            break;
        case ButtonEvent::MEDIUM_PRESS:
            // 返回首页
            switch_page(UIPage::WATCH_FACE);
            break;
        case ButtonEvent::LONG_PRESS:
            // 快捷菜单
            show_quick_menu();
            break;
    }
}
```

### 8.7 音乐播放模式操作

- [ ] 实现短按暂停/继续播放
- [ ] 实现双击下一曲
- [ ] 实现三击上一曲
- [ ] 实现中按返回首页

```cpp
void handle_music_button(ButtonEvent event) {
    switch (event) {
        case ButtonEvent::SINGLE_CLICK:
            // 暂停/继续播放
            if (music_player.is_playing()) {
                music_player.pause();
            } else {
                music_player.resume();
            }
            break;
        case ButtonEvent::DOUBLE_CLICK:
            // 下一曲
            music_player.next();
            break;
        case ButtonEvent::TRIPLE_CLICK:
            // 上一曲
            music_player.prev();
            break;
        case ButtonEvent::MEDIUM_PRESS:
            // 返回首页
            switch_page(UIPage::WATCH_FACE);
            break;
    }
}
```

### 8.8 快捷菜单

- [ ] 设计快捷菜单 UI
- [ ] 实现菜单项显示
- [ ] 实现菜单项选择

```
┌────────────────────────────┐
│                            │
│       快捷操作菜单          │
│                            │
│   ┌──────────────────┐    │
│   │ 🔄 重启设备       │    │
│   └──────────────────┘    │
│                            │
│   ┌──────────────────┐    │
│   │ ⏻ 关机           │    │
│   └──────────────────┘    │
│                            │
│   ┌──────────────────┐    │
│   │ 🔧 恢复出厂设置   │    │
│   └──────────────────┘    │
│                            │
│   ┌──────────────────┐    │
│   │ ❌ 取消           │    │
│   └──────────────────┘    │
│                            │
└────────────────────────────┘
```

- [ ] 实现重启设备
- [ ] 实现关机（深度睡眠）
- [ ] 实现恢复出厂设置（清除配置文件）

### 8.9 电源管理

- [ ] 实现亮屏/息屏控制
- [ ] 实现自动息屏（5 分钟无操作）
- [ ] 实现深度睡眠（关机）
- [ ] 实现唤醒（PWR 按钮）

```cpp
// 电源管理
void screen_on() {
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, brightness_);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
    screen_on_ = true;
    last_activity_time_ = millis();
}

void screen_off() {
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 0);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
    screen_on_ = false;
}

void enter_deep_sleep() {
    // 配置唤醒源
    esp_sleep_enable_ext0_wakeup(GPIO_NUM_0, 0);  // BOOT 按钮唤醒
    
    // 进入深度睡眠
    esp_deep_sleep_start();
}
```

---

## 文件清单

| 文件 | 操作 | 说明 |
|------|------|------|
| `main/modules/button_manager.hpp` | 新建 | 按钮管理器头文件 |
| `main/modules/button_manager.cpp` | 新建 | 按钮管理器实现 |

---

## 验证标准

- [ ] PWR 按钮短按可以亮屏/息屏
- [ ] PWR 按钮长按 3 秒显示快捷菜单
- [ ] PWR 按钮长按 5 秒强制关机
- [ ] BOOT 按钮单击、双击、三击可以识别
- [ ] BOOT 按钮中按、长按可以识别
- [ ] 按钮模式随页面自动切换
- [ ] AI 对话模式：短按开始/停止对话，双击停止播报
- [ ] 导航模式：短按重复播报，双击结束导航
- [ ] 音乐模式：短按暂停/继续，双击下一曲，三击上一曲
- [ ] 快捷菜单可以显示和操作
- [ ] 自动息屏功能正常
- [ ] 深度睡眠和唤醒正常

---

## 按钮操作汇总

```
PWR 按钮:
├─ 短按: 亮屏/息屏
├─ 长按 3 秒: 快捷菜单
└─ 长按 5 秒: 强制关机

BOOT 按钮（通用模式）:
├─ 短按: 确认/进入
├─ 中按: 返回首页
├─ 长按: 快捷菜单
└─ 超长按: 关机/重启

BOOT 按钮（AI 对话模式）:
├─ 短按: 开始/停止语音对话
├─ 双击: 停止当前播报
├─ 中按: 返回首页
└─ 长按: 快捷菜单

BOOT 按钮（导航模式）:
├─ 短按: 重复播报导航提示
├─ 双击: 结束导航
├─ 中按: 返回首页
└─ 长按: 快捷菜单

BOOT 按钮（音乐模式）:
├─ 短按: 暂停/继续播放
├─ 双击: 下一曲
├─ 三击: 上一曲
└─ 中按: 返回首页
```
