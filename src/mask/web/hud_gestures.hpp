/**
 * @file hud_gestures.hpp
 * Opt-in head-gesture setting persistence and JSON field (WP13).
 *
 * One owner for the NVS key, JSON key and boolean decode used by the ESP32 web
 * API and the native persistence test. Default is off. Must NOT include
 * Arduino.h or TFT_eSPI.h.
 */
#pragma once

#include <cstdint>
#include <cstdio>

#include "hud/hud_types.hpp"

namespace hud_gestures {

constexpr const char *kNvsKey = "hudges";
constexpr const char *kJsonKey = "gestures";

inline bool decode(uint8_t raw, bool &out)
{
    if (raw > 1U) return false;
    out = (raw != 0U);
    return true;
}

inline uint8_t encode(bool enabled)
{
    return enabled ? 1U : 0U;
}

inline int json_field(char *out, size_t size, bool enabled)
{
    return std::snprintf(out, size, ",\"%s\":%s", kJsonKey, enabled ? "true" : "false");
}

template <typename Prefs>
void load(Prefs &prefs, hud_ui::HudSettings &cfg)
{
    bool enabled = false;
    decode(prefs.getUChar(kNvsKey, 0), enabled);
    cfg.gestures = enabled;
}

template <typename Prefs>
void save(Prefs &prefs, const hud_ui::HudSettings &cfg)
{
    prefs.putUChar(kNvsKey, encode(cfg.gestures));
}

} // namespace hud_gestures
