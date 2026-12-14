#include "hud/hud_parallax.hpp"

#include <cassert>
#include <cmath>

namespace {

constexpr float kDtSec = 0.025f;
constexpr float kPi = 3.14159265358979323846f;

float measure_turn_peak(float peak_dps, float duration_sec)
{
    hud_parallax::ParallaxFilter filter;
    const int steps = static_cast<int>(std::lround(duration_sec / kDtSec));
    float max_abs_x = 0.0f;
    for (int i = 0; i < steps; ++i) {
        const float t = static_cast<float>(i) * kDtSec;
        const float yaw_dps = peak_dps * std::sin(kPi * t / duration_sec);
        const auto off = filter.step(yaw_dps, 0.0f, kDtSec);
        if (std::fabs(off.x) > max_abs_x) {
            max_abs_x = std::fabs(off.x);
        }
    }
    return max_abs_x;
}

} // namespace

int main()
{
    // 1. At rest, output stays exactly at (0, 0).
    {
        hud_parallax::ParallaxFilter filter;
        for (int i = 0; i < 40; ++i) {
            const auto off = filter.step(0.0f, 0.0f, kDtSec);
            assert(off.x == 0.0f);
            assert(off.y == 0.0f);
        }
    }

    // 2. Speed dependence: faster turns yield larger deflection, up to kMaxOffsetX.
    {
        const float p20 = measure_turn_peak(20.0f, 0.40f);
        const float p45 = measure_turn_peak(45.0f, 0.40f);
        const float p80 = measure_turn_peak(80.0f, 0.40f);
        const float p150 = measure_turn_peak(150.0f, 0.40f);
        assert(p20 > 5.0f);
        assert(p20 < p45);
        assert(p45 < p80);
        assert(p80 < p150);
        assert(p150 > 42.0f);

        hud_parallax::ParallaxFilter sustained;
        hud_parallax::Offset off{};
        for (int i = 0; i < 60; ++i) {
            off = sustained.step(200.0f, 0.0f, kDtSec);
            assert(std::fabs(off.x) <= hud_parallax_config::kMaxOffsetX + 1e-4f);
        }
        assert(off.x < -55.0f);
    }

    // 3. Smoothly damped start: sudden 120 deg/s step does not snap outward on frame 1.
    {
        hud_parallax::ParallaxFilter filter;
        const auto first = filter.step(120.0f, 0.0f, kDtSec);
        assert(first.x < 0.0f);
        assert(std::fabs(first.x) < 5.0f);
    }

    // 4. Slow, smooth, overshoot-free return to center.
    {
        hud_parallax::ParallaxFilter filter;
        hud_parallax::Offset peak{};
        for (int i = 0; i < 50; ++i) {
            peak = filter.step(150.0f, 0.0f, kDtSec);
        }
        assert(peak.x < -45.0f);

        float time_below_20pct = -1.0f;
        float time_settled = -1.0f;
        for (int i = 1; i <= 160; ++i) { // up to 4.0 s
            const auto off = filter.step(0.0f, 0.0f, kDtSec);
            assert(off.x <= 0.0f); // no overshoot across center
            const float t = static_cast<float>(i) * kDtSec;
            if (time_below_20pct < 0.0f && std::fabs(off.x) < std::fabs(peak.x) * 0.2f) {
                time_below_20pct = t;
            }
            if (time_settled < 0.0f && off.x == 0.0f) {
                time_settled = t;
            }
        }
        assert(time_below_20pct > 0.8f);
        assert(time_settled > 0.0f && time_settled <= 4.0f);
    }

    // 5. Horizontal dominance: equal 60 deg/s yaw and pitch yields |x| > 2 * |y|.
    {
        hud_parallax::ParallaxFilter filter;
        hud_parallax::Offset off{};
        for (int i = 0; i < 40; ++i) {
            off = filter.step(60.0f, 60.0f, kDtSec);
        }
        assert(std::fabs(off.x) > std::fabs(off.y) * 2.0f);
    }

    return 0;
}
