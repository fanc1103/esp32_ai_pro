/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "feature_config.hpp"
#include "esp_log.h"
#include "brookesia/service_helper.hpp"

static const char *TAG = "FeatureConfig";

using NVSHelper = esp_brookesia::service::helper::NVS;

namespace esp_brookesia::home_panel {

bool FeatureConfig::is_enabled(const std::string &id, bool default_on) const
{
    if (!NVSHelper::is_available()) {
        ESP_LOGD(TAG, "NVS unavailable, '%s' -> default %d", id.c_str(), default_on);
        return default_on;
    }

    auto result = NVSHelper::get_key_value<bool>(NVS_NAMESPACE, id);
    if (!result) {
        // Absent key is normal on first boot; fall back to the default.
        ESP_LOGD(TAG, "'%s' not in NVS (%s), default %d", id.c_str(), result.error().c_str(), default_on);
        return default_on;
    }

    return result.value();
}

bool FeatureConfig::set_enabled(const std::string &id, bool enabled)
{
    if (!NVSHelper::is_available()) {
        ESP_LOGE(TAG, "NVS unavailable, cannot persist '%s'", id.c_str());
        return false;
    }

    auto result = NVSHelper::save_key_value<bool>(NVS_NAMESPACE, id, enabled);
    if (!result) {
        ESP_LOGE(TAG, "Failed to save '%s': %s", id.c_str(), result.error().c_str());
        return false;
    }

    ESP_LOGI(TAG, "Set '%s' = %d (effective next boot)", id.c_str(), enabled);
    return true;
}

} // namespace esp_brookesia::home_panel
