/**
 * @file hud_alive.hpp
 * WP16 idle "alive" cue. Pure rule shared by the firmware and the Lab.
 *
 * Halo breathing scales glow halo colours from 70 % to 100 %.
 */
#pragma once

#include <cmath>

namespace hud_ui {

constexpr float kHaloBreathHz = 0.4f;

inline float halo_breath(float t_sec)
{
    return 0.85f + 0.15f * std::sin(2.0f * 3.14159265358979323846f *
                                    kHaloBreathHz * t_sec);
}

} // namespace hud_ui
