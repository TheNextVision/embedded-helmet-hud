/**
 * @file hud_damage_style.hpp
 * Battle-damage model persistence, range and snapshot field.
 *
 * One owner for the NVS key, valid bound and JSON key used by the ESP32 web API
 * and the native damage-style test. Must NOT include Arduino.h or TFT_eSPI.h.
 */
#pragma once

#include <cstdint>
#include <cstdio>

#include "hud/hud_types.hpp"

namespace hud_damage_style {

constexpr const char *kNvsKey = "dmgsty";
constexpr const char *kJsonKey = "damageStyle";

constexpr uint32_t max_value()
{
    return static_cast<uint32_t>(hud_ui::DamageStyle::Count) - 1U;
}

inline bool decode(uint8_t raw, hud_ui::DamageStyle &out)
{
    if (raw > max_value()) return false;
    out = static_cast<hud_ui::DamageStyle>(raw);
    return true;
}

inline uint8_t encode(hud_ui::DamageStyle style)
{
    return static_cast<uint8_t>(style);
}

inline unsigned json_value(hud_ui::DamageStyle style)
{
    return static_cast<unsigned>(style);
}

inline int json_field(char *out, unsigned size, hud_ui::DamageStyle style)
{
    return std::snprintf(out, size, ",\"%s\":%u", kJsonKey, json_value(style));
}

template <typename Prefs>
void load(Prefs &prefs, hud_ui::HudSettings &cfg)
{
    const uint8_t raw = prefs.getUChar(kNvsKey, 0);
    hud_ui::DamageStyle style = hud_ui::DamageStyle::Structural;
    decode(raw, style);
    cfg.damage_style = style;
}

template <typename Prefs>
void save(Prefs &prefs, const hud_ui::HudSettings &cfg)
{
    prefs.putUChar(kNvsKey, encode(cfg.damage_style));
}

} // namespace hud_damage_style
