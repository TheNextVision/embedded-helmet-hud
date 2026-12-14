/**
 * @file hud_aa_lines.hpp
 * Anti-aliased strokes persistence and JSON field.
 *
 * One owner for the NVS key, JSON key and boolean decode used by the ESP32 web
 * API and the native AA test. Must NOT include Arduino.h or TFT_eSPI.h.
 */
#pragma once

#include <cstdint>
#include <cstdio>

#include "hud/hud_types.hpp"

namespace hud_aa_lines {

constexpr const char *kNvsKey = "hudaa";
constexpr const char *kJsonKey = "aaLines";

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
    bool enabled = true;
    decode(prefs.getUChar(kNvsKey, 1), enabled);
    cfg.aa_lines = enabled;
}

template <typename Prefs>
void save(Prefs &prefs, const hud_ui::HudSettings &cfg)
{
    prefs.putUChar(kNvsKey, encode(cfg.aa_lines));
}

} // namespace hud_aa_lines
