---
name: esp-idf-build
description: ESP-IDF build and flash workflow with error filtering and logging. Automates environment sourcing, clean/incremental builds, and flash to device.
---

# ESP-IDF Build & Flash Skill

Standardized workflow for ESP-IDF development. Reduces repeated boilerplate and ensures consistent error handling.

## Environment Setup

ESP-IDF v5.5.4 at `/home/fanc/.espressif/v5.5.4/esp-idf`:

```bash
export IDF_PATH=/home/fanc/.espressif/v5.5.4/esp-idf
source $IDF_PATH/export.sh > /tmp/idf_export.log 2>&1
```

Always verify export succeeded before proceeding.

## Build Commands

### Full Rebuild (recommended when sdkconfig changes)

```bash
cd <PROJECT_DIR> && rm -rf build && \
export IDF_PATH=/home/fanc/.espressif/v5.5.4/esp-idf && \
source $IDF_PATH/export.sh > /dev/null 2>&1 && \
idf.py build 2>&1 | tail -20
```

### Incremental Build

```bash
cd <PROJECT_DIR> && \
export IDF_PATH=/home/fanc/.espressif/v5.5.4/esp-idf && \
source $IDF_PATH/export.sh > /dev/null 2>&1 && \
idf.py build 2>&1 | tail -10
```

### Build with Error Filtering (RTK)

```bash
cd <PROJECT_DIR> && \
source /home/fanc/.espressif/v5.5.4/esp-idf/export.sh > /dev/null 2>&1 && \
rtk err idf.py build 2>&1 | tail -15
```

## Flash Commands

### Standard Flash

```bash
source /home/fanc/.espressif/v5.5.4/esp-idf/export.sh > /dev/null 2>&1 && \
idf.py -p /dev/ttyACM0 flash 2>&1 | tail -10
```

### Build + Flash Combo

```bash
cd <PROJECT_DIR> && \
source /home/fanc/.espressif/v5.5.4/esp-idf/export.sh > /dev/null 2>&1 && \
idf.py build 2>&1 | tail -5 && \
idf.py -p /dev/ttyACM0 flash 2>&1 | tail -5
```

## Error Diagnosis

Common build errors and fixes:

1. **"Missing required kconfig option"** — Remove invalid CONFIG_ entries from sdkconfig.defaults. IDF v5.5 validates ALL options against Kconfig files. Error message is generic; check which options lack a `config` definition.

2. **Incremental build misses sdkconfig changes** — Use `rm -rf build && idf.py build` for full rebuild.

3. **Flash fails with idf.py** — Use esptool directly for more reliable flashing:
   ```bash
   esptool.py -p /dev/ttyACM0 -b 460800 write_flash 0x110000 build/bootloader/bootloader.bin 0x8000 build/partition_table/partition-table.bin 0x10000 build/<project>.bin
   ```

## Project Paths

- **esp-brookesia**: `/home/fanc/Downloads/esp-brookesia-master/esp-brookesia-master/examples/agent/ai_companion_home_panel`
- **esp-claw**: `/home/fanc/code_dir/esp-claw/application/edge_agent`

## Board Manager Generation

Generate board configuration files:

```bash
cd <PROJECT_DIR> && \
source /home/fanc/.espressif/v5.5.4/esp-idf/export.sh >/dev/null 2>&1 && \
export IDF_EXTRA_ACTIONS_PATH="$PWD/managed_components/espressif__esp_board_manager" && \
idf.py bmgr -b <BOARD_NAME> -c boards
```

Example for Waveshare ESP32-S3-Touch-LCD-1.85B:
```bash
cd /home/fanc/code_dir/esp-claw/application/edge_agent && \
source /home/fanc/.espressif/v5.5.4/esp-idf/export.sh >/dev/null 2>&1 && \
export IDF_EXTRA_ACTIONS_PATH="$PWD/managed_components/espressif__esp_board_manager" && \
idf.py bmgr -b waveshare_esp32_s3_touch_lcd_1_85B -c boards
```

## Notes

- Always ask user before building/flashing (project rule)
- Use `tail -N` to limit output (N=5 for flash, N=10-20 for build)
- Log to `/tmp/idf_export.log` for environment setup verification
- Device port is typically `/dev/ttyACM0`
