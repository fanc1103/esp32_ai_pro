cmake_minimum_required(VERSION 3.16)

# esp_board_manager 的板级设备/外设使能符号（ESP_BOARD_DEV_*_SUPPORT 等）定义在
# components/gen_bmgr_codes/board_manager.defaults。正常由其 idf.py 扩展（idf_ext.py）在
# sdkconfig 缺失时自动注入 SDKCONFIG_DEFAULTS；但只要 sdkconfig 已存在，扩展就只做
# warn-only 一致性检查、不再注入，设备符号便停留在默认 n —— 于是 gen_bmgr_codes 编译报
# "dev_audio_codec.h: No such file"（设备 include 路径在 devices/CMakeLists.txt 里按这些符号
# 条件性添加）。命令行 idf.py 实测并不会加载该扩展，故这里显式把 board_manager.defaults
# 接入 SDKCONFIG_DEFAULTS（放最后、优先级最高，与 idf_ext.py 注入顺序一致）。
set(SDKCONFIG_DEFAULTS "sdkconfig.defaults;components/gen_bmgr_codes/board_manager.defaults")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(ai_companion_home_panel)
