/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "feature_registry.hpp"
#include "feature_config.hpp"

namespace esp_brookesia::home_panel {

FeatureRegistry::FeatureRegistry()
{
    // Canonical feature list. Order here drives settings-toggle order and the
    // screen adjacency chain in the UI state machine (D3).
    //
    // First batch (per MASTER_PLAN.md decision C.3): only "music" is a real
    // user toggle; watch_face/emote/settings stay always-on so behaviour is
    // unchanged until the toggle framework is fully wired. Flip always_on=false
    // + give a default as each module is migrated to the pluggable interface.
    features_ = {
        // id           name        default_on  always_on  has_screen  screen
        { "watch_face",  "表盘",      true,       true,      true,       DisplayScreen::WatchFace },
        { "emote",       "表情",      true,       true,      true,       DisplayScreen::Emote     },
        { "settings",    "设置",      true,       true,      true,       DisplayScreen::Settings  },
        { "music",       "音乐播放",  false,      false,     false,      DisplayScreen::Max       },
    };
}

std::vector<Feature> FeatureRegistry::enabled() const
{
    auto &cfg = FeatureConfig::get_instance();
    std::vector<Feature> result;
    for (const auto &f : features_) {
        if (f.always_on || cfg.is_enabled(f.id, f.default_on)) {
            result.push_back(f);
        }
    }
    return result;
}

std::vector<Feature> FeatureRegistry::enabled_screens() const
{
    std::vector<Feature> result;
    for (const auto &f : enabled()) {
        if (f.has_screen) {
            result.push_back(f);
        }
    }
    return result;
}

} // namespace esp_brookesia::home_panel
