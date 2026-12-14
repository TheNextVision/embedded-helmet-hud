/**
 * @file hud_center_offset.hpp
 * Optical centre correction persistence, range and JSON fields.
 *
 * One owner for the NVS keys, valid bounds and JSON keys used by the ESP32 web
 * API and the native centre-offset test. Must NOT include Arduino.h or TFT_eSPI.h.
 */
#pragma once

#include <cstdint>
#include <cstdio>

#include "hud/hud_types.hpp"

namespace hud_center_offset {

constexpr const char *kNvsKeyX = "hudcdx";
constexpr const char *kNvsKeyY = "hudcdy";
constexpr const char *kJsonKeyX = "centerDx";
constexpr const char *kJsonKeyY = "centerDy";

// The panel is glued to the visor by hand, so the allowed correction stays
// small: +-20 px horizontally and +-12 px vertically.
constexpr int kMaxX = 20;
constexpr int kMaxY = 12;

inline int clamp_x(int value)
{
    return value < -kMaxX ? -kMaxX : (value > kMaxX ? kMaxX : value);
}

inline int clamp_y(int value)
{
    return value < -kMaxY ? -kMaxY : (value > kMaxY ? kMaxY : value);
}

inline bool decode_x(int raw, int &out)
{
    if (raw < -kMaxX || raw > kMaxX) return false;
    out = raw;
    return true;
}

inline bool decode_y(int raw, int &out)
{
    if (raw < -kMaxY || raw > kMaxY) return false;
    out = raw;
    return true;
}

inline int json_field(char *out, size_t size, const hud_ui::HudSettings &cfg)
{
    return std::snprintf(out, size, ",\"%s\":%d,\"%s\":%d",
                         kJsonKeyX, static_cast<int>(cfg.center_dx),
                         kJsonKeyY, static_cast<int>(cfg.center_dy));
}

template <typename Prefs>
void load(Prefs &prefs, hud_ui::HudSettings &cfg)
{
    cfg.center_dx = static_cast<int8_t>(clamp_x(static_cast<int>(prefs.getChar(kNvsKeyX, 0))));
    cfg.center_dy = static_cast<int8_t>(clamp_y(static_cast<int>(prefs.getChar(kNvsKeyY, 0))));
}

template <typename Prefs>
void save(Prefs &prefs, const hud_ui::HudSettings &cfg)
{
    prefs.putChar(kNvsKeyX, static_cast<int8_t>(clamp_x(cfg.center_dx)));
    prefs.putChar(kNvsKeyY, static_cast<int8_t>(clamp_y(cfg.center_dy)));
}

} // namespace hud_center_offset
