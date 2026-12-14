/**
 * @file hud_profile.hpp
 * WP17 legibility profiles. Pure rules for firmware and the Design Lab.
 *
 * Day lifts dim lit pixels in one final pass, uses 2 px AA cores, suppresses
 * halos and floors the backlight. Night caps the backlight and scales halos.
 * AutoClock selects Day from 08:00 to 18:00 only with a valid clock.
 */
#pragma once

#include <cmath>
#include <cstdint>

namespace hud_ui {

enum class LegibilityProfile : uint8_t {
    Standard = 0,
    Day = 1,
    Night = 2,
    AutoClock = 3,
    Count = 4,
};

constexpr uint8_t kDayBacklightFloor = 230;
constexpr uint8_t kNightBacklightCap = 110;
constexpr float kDayLiftBelow = 0.40f;
constexpr float kDayLiftTo = 0.55f;
constexpr float kNightHaloScale = 0.6f;

inline bool profile_valid(uint8_t raw)
{
    return raw < static_cast<uint8_t>(LegibilityProfile::Count);
}

inline LegibilityProfile resolve_profile(LegibilityProfile profile, bool clock_valid,
                                         uint8_t clock_hour)
{
    if (profile == LegibilityProfile::AutoClock) {
        if (clock_valid && clock_hour >= 8U && clock_hour < 18U) {
            return LegibilityProfile::Day;
        }
        return LegibilityProfile::Standard;
    }
    return profile_valid(static_cast<uint8_t>(profile)) ? profile
                                                       : LegibilityProfile::Standard;
}

inline bool profile_is_day(LegibilityProfile profile)
{
    return profile == LegibilityProfile::Day;
}

inline bool profile_is_night(LegibilityProfile profile)
{
    return profile == LegibilityProfile::Night;
}

inline bool profile_halos_enabled(LegibilityProfile profile)
{
    return !profile_is_day(profile);
}

inline float profile_halo_scale(LegibilityProfile profile)
{
    return profile_is_night(profile) ? kNightHaloScale : 1.0f;
}

inline int profile_aa_width(LegibilityProfile profile)
{
    return profile_is_day(profile) ? 2 : 1;
}

inline uint8_t profile_backlight(uint8_t setting, LegibilityProfile profile)
{
    if (profile_is_day(profile) && setting < kDayBacklightFloor) {
        return kDayBacklightFloor;
    }
    if (profile_is_night(profile) && setting > kNightBacklightCap) {
        return kNightBacklightCap;
    }
    return setting;
}

inline uint8_t to_8bit(uint8_t v, uint8_t maxv)
{
    return static_cast<uint8_t>((static_cast<uint16_t>(v) * 255U + maxv / 2U) / maxv);
}

inline uint8_t from_8bit(uint8_t v, uint8_t maxv)
{
    return static_cast<uint8_t>((static_cast<uint16_t>(v) * maxv + 127U) / 255U);
}

/**
 * Day LUT for one RGB565 pixel. Black stays black. A lit pixel whose brightest
 * channel is below 40 % is scaled so that channel reaches at least 55 %; hue is
 * preserved. Brighter pixels are not changed.
 */
inline uint16_t day_lift_565(uint16_t c)
{
    if (c == 0) return 0;
    uint8_t r = static_cast<uint8_t>((c >> 11) & 31U);
    uint8_t g = static_cast<uint8_t>((c >> 5) & 63U);
    uint8_t b = static_cast<uint8_t>(c & 31U);
    const uint8_t r8 = to_8bit(r, 31);
    const uint8_t g8 = to_8bit(g, 63);
    const uint8_t b8 = to_8bit(b, 31);
    const uint8_t brightest = r8 > g8 ? (r8 > b8 ? r8 : b8) : (g8 > b8 ? g8 : b8);
    if (brightest >= static_cast<uint8_t>(std::lround(kDayLiftBelow * 255.0f))) {
        return c;
    }
    const float scale = (kDayLiftTo * 255.0f) / static_cast<float>(brightest);
    const int rr = static_cast<int>(std::lround(static_cast<float>(r8) * scale));
    const int gg = static_cast<int>(std::lround(static_cast<float>(g8) * scale));
    const int bb = static_cast<int>(std::lround(static_cast<float>(b8) * scale));
    r = from_8bit(static_cast<uint8_t>(rr > 255 ? 255 : rr), 31);
    g = from_8bit(static_cast<uint8_t>(gg > 255 ? 255 : gg), 63);
    b = from_8bit(static_cast<uint8_t>(bb > 255 ? 255 : bb), 31);
    // 565 quantisation must not leave the brightest channel below 55 %.
    const uint8_t r_target = static_cast<uint8_t>((31U * 55U + 99U) / 100U);
    const uint8_t g_target = static_cast<uint8_t>((63U * 55U + 99U) / 100U);
    if (r8 >= g8 && r8 >= b8 && r < r_target) r = r_target;
    if (g8 > r8 && g8 >= b8 && g < g_target) g = g_target;
    if (b8 > r8 && b8 > g8 && b < r_target) b = r_target;
    return static_cast<uint16_t>((static_cast<uint16_t>(r) << 11) |
                                  (static_cast<uint16_t>(g) << 5) | b);
}

} // namespace hud_ui
