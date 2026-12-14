/**
 * @file hud_profile.hpp
 * WP17 legibility-profile setting persistence and JSON field.
 *
 * One owner for the NVS key, JSON key and decode used by the ESP32 web API and
 * the native tests. Default is Standard.
 */
#pragma once

#include <cstdint>
#include <cstdio>

#include "hud/hud_profile.hpp"
#include "hud/hud_types.hpp"

namespace hud_profile {

constexpr const char *kNvsKey = "hudprof";
constexpr const char *kJsonKey = "profile";
constexpr uint8_t kDefault = static_cast<uint8_t>(hud_ui::LegibilityProfile::Standard);
constexpr uint8_t kMax = static_cast<uint8_t>(hud_ui::LegibilityProfile::AutoClock);

inline bool decode(uint8_t raw, hud_ui::LegibilityProfile &out)
{
    if (raw > kMax) return false;
    out = static_cast<hud_ui::LegibilityProfile>(raw);
    return true;
}

inline uint8_t encode(hud_ui::LegibilityProfile profile)
{
    return static_cast<uint8_t>(profile);
}

inline int json_field(char *out, size_t size, hud_ui::LegibilityProfile profile)
{
    return std::snprintf(out, size, ",\"%s\":%u", kJsonKey,
                         static_cast<unsigned>(encode(profile)));
}

template <typename Prefs>
void load(Prefs &prefs, hud_ui::HudSettings &cfg)
{
    hud_ui::LegibilityProfile profile = hud_ui::LegibilityProfile::Standard;
    decode(prefs.getUChar(kNvsKey, kDefault), profile);
    cfg.profile = profile;
}

template <typename Prefs>
void save(Prefs &prefs, const hud_ui::HudSettings &cfg)
{
    prefs.putUChar(kNvsKey, encode(cfg.profile));
}

} // namespace hud_profile
