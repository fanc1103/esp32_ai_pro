# plans/ 目录索引

> 更新: 2026-06-14

## 👉 当前权威计划

**[MASTER_PLAN.md](MASTER_PLAN.md)** — 唯一权威。反映真实 Chatbot 架构、模块完成度、
已知问题、下一步优先级。开发请只看这一份。

## 仍有效的参考

| 文档 | 价值 |
|------|------|
| [watchface_black_screen_debug.md](watchface_black_screen_debug.md) | 黑屏根因+修复(已解决),P3 根因优化留待 |
| [stage1_design_review.md](stage1_design_review.md) | PCF85063/BQ27220/QMI8658 真实 HAL 驱动 API、寄存器(写传感器代码可查) |
| [PROJECT_PLAN.md](PROJECT_PLAN.md) §8-10 | littlefs 编译阻塞修复日志(已解决,备查) |

## ⚠ 已归档(过时,基于废弃的 ui_manager + 7 页架构,勿据此开发)

- PROJECT_PLAN.md(§1-7)、PROJECT_IMPLEMENTATION_PLAN.md、UI_DEVELOPMENT_PLAN.md
- phase1_basic_architecture.md ~ phase8_button_control.md(8 份)
- stage1_design.md、stage1_test_cases.md、stage1_integration_test.md、
  stage1_test_checklist.md、stage1_test_risk_analysis.md、day4_integration_plan.md

这些文档中的导航/BLE/离线 TTS 拼接/Web 配置等设想尚未实现,可作远期 backlog,
但接口需按 Chatbot 架构重新设计。详见 MASTER_PLAN.md 第七节。
