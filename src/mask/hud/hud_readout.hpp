/**
 * @file hud_readout.hpp
 * WP8: stabilised numeric readouts. Pure C++11, no LVGL or platform headers.
 *
 * One rule set is mirrored by stepReadout() in docs/hud-design-lab.html:
 * - ToF: exponential smoothing (tau 80 ms) and a displayed integer that only
 *   moves on an >= 8 mm jump or after a 250 ms hold window.
 * - G-load: displayed in 0.05 g steps.
 * - Heading: displayed in whole degrees.
 * The fields are generic: `disp` is mm for ToF, centi-g for G (100 = 1.00 g)
 * and degrees for heading.
 */
#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>

namespace hud_readout {

constexpr float kTofTauSec = 0.08f;
constexpr int kTofJumpMm = 8;
constexpr uint32_t kTofHoldMs = 250;
constexpr int kGStepCenti = 5;      // 0.05 g
constexpr uint32_t kRollMs = 90;
constexpr uint32_t kTrendMs = 400;

struct Readout {
    float shown = 0.0f;
    int disp = 0;
    int prev_disp = 0;
    uint32_t change_ms = 0;
    bool init = false;
};

inline void init(Readout &r, int value, uint32_t now_ms)
{
    r.shown = static_cast<float>(value);
    r.disp = value;
    r.prev_disp = value;
    r.change_ms = now_ms;
    r.init = true;
}

inline void step_tof(Readout &r, int raw_mm, bool in_range,
                     uint32_t now_ms, float dt_sec)
{
    if (!in_range) return;
    if (!r.init) {
        init(r, raw_mm, now_ms);
        return;
    }
    const float alpha = 1.0f - std::exp(-dt_sec / kTofTauSec);
    r.shown += (static_cast<float>(raw_mm) - r.shown) * alpha;
    const int target = static_cast<int>(std::lround(r.shown));
    const int delta = (raw_mm > r.disp) ? (raw_mm - r.disp) : (r.disp - raw_mm);
    const bool jumped = delta >= kTofJumpMm;
    const bool window = (now_ms - r.change_ms) >= kTofHoldMs;
    if ((jumped || window) && target != r.disp) {
        r.prev_disp = r.disp;
        r.disp = target;
        r.change_ms = now_ms;
    }
}

// Quantise through milli-g so both float and double inputs pick the same
// 0.05 g step at a boundary such as 1.025 g.
inline int g_centi(float g_force)
{
    const int milli = static_cast<int>(std::lround(g_force * 1000.0f));
    return ((milli + 25) / 50) * kGStepCenti;
}

// Integer formatting keeps the firmware and the Lab on the same string at a
// half step (1.05 g must print as 1.1 in one-decimal mode, never 1.0 or 1.1
// depending on the float path).
inline void format_g1(char *buf, size_t n, int centi)
{
    const int tenths = (centi + 5) / 10;
    std::snprintf(buf, n, "%d.%d", tenths / 10, tenths % 10);
}

inline void format_g2(char *buf, size_t n, int centi)
{
    std::snprintf(buf, n, "%d.%02d", centi / 100, centi % 100);
}

inline void step_g(Readout &r, float g_force, uint32_t now_ms)
{
    const int target = g_centi(g_force);
    if (!r.init) {
        init(r, target, now_ms);
    } else if (target != r.disp) {
        r.prev_disp = r.disp;
        r.disp = target;
        r.change_ms = now_ms;
    }
}

inline void step_heading(Readout &r, float heading_deg, uint32_t now_ms)
{
    int target = static_cast<int>(std::lround(heading_deg)) % 360;
    if (target < 0) target += 360;
    if (!r.init) {
        init(r, target, now_ms);
    } else if (target != r.disp) {
        r.prev_disp = r.disp;
        r.disp = target;
        r.change_ms = now_ms;
    }
}

// 0..1 over the 90 ms digit roll; 1 means the value is settled.
inline float roll_progress(const Readout &r, uint32_t now_ms)
{
    if (!r.init) return 1.0f;
    const uint32_t age = now_ms - r.change_ms;
    if (age >= kRollMs) return 1.0f;
    return static_cast<float>(age) / static_cast<float>(kRollMs);
}

// +1 grew, -1 shrank, 0 steady or outside the 400 ms trend window.
inline int trend(const Readout &r, uint32_t now_ms)
{
    if (!r.init) return 0;
    if ((now_ms - r.change_ms) >= kTrendMs) return 0;
    if (r.disp > r.prev_disp) return 1;
    if (r.disp < r.prev_disp) return -1;
    return 0;
}

} // namespace hud_readout
