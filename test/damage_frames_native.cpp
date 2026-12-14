/**
 * Renders every HUD mode with all three battle-damage models through the real
 * hud_ui.cpp on a host LVGL canvas stub. This exercises the 24 mode/model
 * combinations instead of only the canvas artifacts.
 */
#include "hud/hud_canvas.hpp"
#include "hud/hud_types.hpp"
#include "hud/hud_ui.hpp"

#include <lvgl.h>

#include <cassert>
#include <cstdint>
#include <cstdio>

namespace {

uint32_t hash_frame(const lv_color_t *buf)
{
    uint32_t h = 2166136261U;
    for (int i = 0; i < hud_canvas::kW * hud_canvas::kH; ++i) {
        h = (h ^ buf[i].full) * 16777619U;
    }
    return h;
}

int lit_pixels(const lv_color_t *buf)
{
    int n = 0;
    for (int i = 0; i < hud_canvas::kW * hud_canvas::kH; ++i) {
        if (buf[i].full != 0) ++n;
    }
    return n;
}

hud_ui::HudInput make_input(uint32_t now_ms)
{
    hud_ui::HudInput in{};
    in.now_ms = now_ms;
    in.distance_mm = 850;
    in.distance_in_range = true;
    in.yaw_dps = 18.0f;
    in.pitch_dps = -7.0f;
    in.roll_dps = 5.0f;
    in.heading_deg = 37.0f;
    in.pitch_deg = 4.0f;
    in.roll_deg = -6.0f;
    in.ax_g = 0.1f;
    in.ay_g = 1.1f;
    in.az_g = 0.2f;
    in.g_force = 1.2f;
    in.temp_c = 41.5f;
    in.imu_available = true;
    in.fps = 40;
    in.free_psram_kb = 3200;
    in.wifi_clients = 2;
    in.eye_r = 0;
    in.eye_g = 120;
    in.eye_b = 255;
    in.eye_w = 160;
    in.eye_on = true;
    in.clock_valid = true;
    in.clock_hour = 12;
    in.clock_min = 34;
    in.clock_sec = 56;
    in.rf = nullptr;
    return in;
}

} // namespace

int main()
{
    hud_ui::init();
    lv_color_t *buf = lv_stub_buffer();
    assert(buf != nullptr);

    hud_ui::HudSettings settings{};
    settings.glow = true;
    settings.backlight = 242;

    uint32_t hashes[9][3] = {};
    uint32_t off_hash[9] = {};
    uint32_t now = 20000U;

    for (int mode = 0; mode < 9; ++mode) {
        for (int style = 0; style < 3; ++style) {
            settings.mode = static_cast<hud_ui::HudMode>(mode);
            settings.damage_style = static_cast<hud_ui::DamageStyle>(style);
            settings.battle_damage = true;
            hud_ui::set_settings(settings);
            hud_ui::update(make_input(now));
            now += 2000U;
            assert(lit_pixels(buf) > 100);
            hashes[mode][style] = hash_frame(buf);
        }

        settings.battle_damage = false;
        hud_ui::set_settings(settings);
        hud_ui::update(make_input(now));
        now += 2000U;
        off_hash[mode] = hash_frame(buf);
        for (int style = 0; style < 3; ++style) {
            assert(off_hash[mode] != hashes[mode][style]);
        }
    }

    // Each mode must have three distinct damage drawings.
    for (int mode = 0; mode < 9; ++mode) {
        assert(hashes[mode][0] != hashes[mode][1]);
        assert(hashes[mode][1] != hashes[mode][2]);
        assert(hashes[mode][0] != hashes[mode][2]);
    }

    // All 27 mode/model frames must be distinct.
    for (int a = 0; a < 27; ++a) {
        for (int b = a + 1; b < 27; ++b) {
            assert(hashes[a / 3][a % 3] != hashes[b / 3][b % 3]);
        }
    }

    std::puts("damage frames: 27 mode/model combinations render distinctly");
    return 0;
}
