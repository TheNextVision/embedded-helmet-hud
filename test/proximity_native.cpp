/**
 * Shared proximity warning (< 300 mm, exit > 320 mm) and the ToF sparkline.
 *
 * Renders real HUD frames through hud_ui::update() with the host LVGL stub and
 * checks the latch state machine plus the proximity pixels in the frame.
 */
#include "hud/hud_canvas.hpp"
#include "hud/hud_types.hpp"
#include "hud/hud_ui.hpp"

#include <cassert>
#include <cstdint>
#include <cstdio>

namespace {

hud_ui::HudInput make_input(uint32_t now_ms, int mm, bool in_range)
{
    hud_ui::HudInput in{};
    in.now_ms = now_ms;
    in.distance_mm = mm;
    in.distance_in_range = in_range;
    in.g_force = 1.0f;
    in.heading_deg = 0.0f;
    in.imu_available = true;
    in.clock_valid = true;
    in.clock_hour = 12;
    in.clock_min = 34;
    return in;
}

void use_mode(hud_ui::HudMode mode)
{
    hud_ui::HudSettings s = hud_ui::settings();
    s.mode = mode;
    hud_ui::set_settings(s);
    hud_ui::reset_proximity_state();
}

int lit_in(int x0, int y0, int x1, int y1)
{
    const lv_color_t *buf = lv_stub_buffer();
    assert(buf != nullptr);
    int lit = 0;
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            if (buf[y * hud_canvas::kW + x].full != 0) ++lit;
        }
    }
    return lit;
}

uint16_t px_at(int x, int y)
{
    const lv_color_t *buf = lv_stub_buffer();
    assert(buf != nullptr);
    return buf[y * hud_canvas::kW + x].full;
}

bool warm_at(int x, int y)
{
    const uint16_t full = px_at(x, y);
    return ((full >> 11) & 0x1FU) > (full & 0x1FU);
}

} // namespace

int main()
{
    hud_ui::init();
    use_mode(hud_ui::HudMode::Mark46);

    // 1. Latch: enter below 300 mm, hold through 320 mm, clear above it.
    hud_ui::update(make_input(4000, 1000, true));
    assert(!hud_ui::proximity_active());

    hud_ui::update(make_input(4025, 300, true));       // 300 mm is not "below 300"
    assert(!hud_ui::proximity_active());

    hud_ui::update(make_input(4050, 299, true));
    assert(hud_ui::proximity_active());

    hud_ui::update(make_input(4075, 310, true));       // inside the hysteresis band
    assert(hud_ui::proximity_active());

    hud_ui::update(make_input(4100, 320, true));       // 320 mm still holds
    assert(hud_ui::proximity_active());

    hud_ui::update(make_input(4125, 330, true));
    assert(!hud_ui::proximity_active());

    hud_ui::update(make_input(4150, 120, true));
    assert(hud_ui::proximity_active());
    hud_ui::update(make_input(4175, 1900, false));     // sensor out of range clears it
    assert(!hud_ui::proximity_active());

    hud_ui::reset_proximity_state();
    assert(!hud_ui::proximity_active());

    // 2. Proximity pixels: Suit Core is clear at both warning spots at 1000 mm.
    use_mode(hud_ui::HudMode::SuitCore3D);
    hud_ui::update(make_input(6000, 1000, true));
    assert(lit_in(2, 61, 9, 73) == 0);      // left edge chevron
    assert(lit_in(33, 18, 50, 32) == 0);    // closing-frame corner at 150 mm

    hud_ui::update(make_input(6025, 150, true));
    assert(hud_ui::proximity_active());
    // 150 mm -> s = 0.6 -> the frame closes to 83 x 42 px around (120, 67).
    assert(lit_in(2, 61, 9, 73) >= 4);      // chevrons light up
    assert(lit_in(37, 25, 37, 25) == 1);    // all four bracket corners
    assert(lit_in(203, 25, 203, 25) == 1);
    assert(lit_in(37, 109, 37, 109) == 1);
    assert(lit_in(203, 109, 203, 109) == 1);
    assert(lit_in(8, 67, 8, 67) == 1);      // left chevron tip

    // Out of range again: the warning pixels disappear.
    hud_ui::update(make_input(6050, 2400, false));
    assert(lit_in(2, 61, 9, 73) == 0);

    // 3. Every mode's proximity text follows the latch, not its own threshold:
    //    at 299 mm the first text cell is the warning, at 330 mm it is not.
    struct TextCase { hud_ui::HudMode mode; bool cold_when_far; };
    const TextCase text_cases[] = {
        {hud_ui::HudMode::Mark46, true},
        {hud_ui::HudMode::Mark2, true},
        {hud_ui::HudMode::Combat, false},
    };
    for (const TextCase &tc : text_cases) {
        use_mode(tc.mode);
        hud_ui::update(make_input(50000, 299, true));
        assert(hud_ui::proximity_active());
        const uint16_t near_px = px_at(4, 11);
        assert(warm_at(4, 11));                    // red / amber warning text
        hud_ui::update(make_input(50025, 330, true));
        assert(!hud_ui::proximity_active());
        const uint16_t far_px = px_at(4, 11);
        assert(near_px != far_px);
        if (tc.cold_when_far) assert(!warm_at(4, 11)); // cyan / ice text
    }

    // 4. No proximity pixels while the boot cascade or the fly-out runs.
    use_mode(hud_ui::HudMode::SuitCore3D);
    hud_ui::update(make_input(70000, 150, true));
    assert(hud_ui::proximity_active());
    assert(lit_in(2, 61, 9, 73) >= 4);
    hud_ui::trigger_boot();
    hud_ui::update(make_input(70930, 150, true));   // boot progress ~0.60
    assert(hud_ui::proximity_active());
    assert(lit_in(2, 61, 9, 73) == 0);
    assert(lit_in(37, 25, 37, 25) == 0);
    hud_ui::trigger_open_fx();
    hud_ui::update(make_input(71046, 150, true));   // fly-out progress ~0.20
    assert(hud_ui::proximity_active());
    assert(lit_in(2, 61, 9, 73) == 0);
    assert(lit_in(37, 25, 37, 25) == 0);

    // 5. ToF sparkline in Mark 46: 48 samples at 62.5 ms fill the strip.
    use_mode(hud_ui::HudMode::Mark46);
    hud_ui::update(make_input(20000, 1200, true));
    for (int i = 1; i <= 52; ++i) {
        hud_ui::update(make_input(20000 + static_cast<uint32_t>(i * 63), 900 + i * 12, true));
    }
    assert(lit_in(96, 94, 143, 99) > 10);

    // Combat draws the same strip lower, under the RNG readout.
    use_mode(hud_ui::HudMode::Combat);
    for (int i = 1; i <= 52; ++i) {
        hud_ui::update(make_input(30000 + static_cast<uint32_t>(i * 63), 1000 + i * 5, true));
    }
    assert(lit_in(96, 98, 143, 103) > 10);

    std::puts("proximity: latch, visuals and ToF sparkline OK");
    return 0;
}
