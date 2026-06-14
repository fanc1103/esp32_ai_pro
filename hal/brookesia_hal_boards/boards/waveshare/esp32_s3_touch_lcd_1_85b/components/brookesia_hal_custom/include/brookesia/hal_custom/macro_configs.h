/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include "brookesia/hal_interface/macro_configs.h"

#if !BROOKESIA_HAL_CUSTOM_ENABLE_DEBUG_LOG
#   define BROOKESIA_LOG_DISABLE_DEBUG_TRACE 1
#endif

#define BROOKESIA_LOG_TAG "HAL_CUSTOM"
#define BROOKESIA_LOG_ENABLE_INFO 1
#define BROOKESIA_LOG_ENABLE_ERROR 1
