/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include <string>
#include <vector>
#include "display/screens/common.hpp"

namespace esp_brookesia::home_panel {

/**
 * @brief Descriptor for one pluggable feature module.
 *
 * A feature ties a user-facing toggle to a screen and/or a backend module.
 * `always_on` features (e.g. the watch face) ignore config and are always
 * present — they act as the state-machine fallback so it is never empty.
 */
struct Feature {
    std::string id;          ///< Stable NVS key, e.g. "music". Lowercase, no spaces.
    std::string name;        ///< Human-readable label for the settings toggle.
    bool default_on;         ///< Enabled state on a fresh device (no NVS key yet).
    bool always_on;          ///< If true: forced on, hidden from toggles, cannot be disabled.
    bool has_screen;         ///< If true: contributes a screen to the UI state machine.
    DisplayScreen screen;    ///< The screen this feature owns (valid only when has_screen).
};

/**
 * @brief Central registry of all pluggable features.
 *
 * Single source of truth for "what features exist". The UI state machine
 * (D3), settings toggles (D4), and module init (D5) all consult this plus
 * FeatureConfig instead of hardcoding screen/module lists.
 */
class FeatureRegistry {
public:
    static FeatureRegistry &get_instance()
    {
        static FeatureRegistry instance;
        return instance;
    }

    /// All registered features, in canonical display order.
    const std::vector<Feature> &all() const { return features_; }

    /**
     * @brief Features that should be active this boot.
     * @return always_on features ∪ features whose FeatureConfig flag is on.
     *         Order matches all().
     */
    std::vector<Feature> enabled() const;

    /**
     * @brief Subset of enabled() that own a screen, for state-machine registration.
     */
    std::vector<Feature> enabled_screens() const;

private:
    FeatureRegistry();
    ~FeatureRegistry() = default;
    FeatureRegistry(const FeatureRegistry &) = delete;
    FeatureRegistry &operator=(const FeatureRegistry &) = delete;

    std::vector<Feature> features_;
};

} // namespace esp_brookesia::home_panel
