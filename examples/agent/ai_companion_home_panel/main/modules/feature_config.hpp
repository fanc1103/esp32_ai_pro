/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include <string>

namespace esp_brookesia::home_panel {

/**
 * @brief Persistent enable/disable flags for pluggable feature modules.
 *
 * Backed by the brookesia NVS service (namespace "features"), one bool per
 * feature id. Reads fall back to the caller-supplied default when the key is
 * absent or NVS is unavailable, so a fresh device behaves like the defaults.
 *
 * Changes are written immediately but take effect on next boot: the UI state
 * machine and module init read this config once at startup (see MASTER_PLAN.md
 * decision C.1 "prompt-to-restart"). Settings UI should hint a restart after
 * toggling.
 */
class FeatureConfig {
public:
    static FeatureConfig &get_instance()
    {
        static FeatureConfig instance;
        return instance;
    }

    /// NVS namespace holding the feature flags.
    static constexpr const char *NVS_NAMESPACE = "features";

    /**
     * @brief Whether a feature is enabled.
     * @param id          Feature id (NVS key), e.g. "music".
     * @param default_on  Value returned when the key is absent / NVS down.
     */
    bool is_enabled(const std::string &id, bool default_on) const;

    /**
     * @brief Persist a feature's enabled flag to NVS.
     * @return true on successful commit. Effective on next boot.
     */
    bool set_enabled(const std::string &id, bool enabled);

private:
    FeatureConfig() = default;
    ~FeatureConfig() = default;
    FeatureConfig(const FeatureConfig &) = delete;
    FeatureConfig &operator=(const FeatureConfig &) = delete;
};

} // namespace esp_brookesia::home_panel
