/**
 * WP16 reduced: halo breathing is the only remaining idle cue.
 * Pins the 0.4 Hz sine, its 0.70..1.00 bounds and its 2.5 s period.
 */
#include "hud/hud_alive.hpp"
#include "hud/hud_canvas.hpp"
#include "hud/hud_types.hpp"
#include "hud/hud_ui.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

bool close_to(float a, float b)
{
    return std::fabs(a - b) < 1e-5f;
}

lv_color_t g_buf[hud_canvas::kW * hud_canvas::kH];

struct HaloFrame {
    uint32_t sum;
    int core;
};

HaloFrame halo_frame(float scale)
{
    std::memset(g_buf, 0, sizeof(g_buf));
    hud_canvas::Canvas c(g_buf);
    c.set_halo_scale(scale);
    c.draw_arc(120.0f, 67.0f, 40.0f, 0.0f, 1.5707964f,
               lv_color_make(255, 255, 255), lv_color_make(0, 255, 136), true, 18);
    const uint16_t white = lv_color_make(255, 255, 255).full;
    HaloFrame f{0, 0};
    for (int i = 0; i < hud_canvas::kW * hud_canvas::kH; ++i) {
        f.sum += g_buf[i].full;
        if (g_buf[i].full == white) ++f.core;
    }
    return f;
}

hud_ui::HudInput frame_input(uint32_t now)
{
    hud_ui::HudInput in{};
    in.now_ms = now;
    in.distance_mm = 1200;
    in.distance_in_range = true;
    in.yaw_dps = 0.0f;
    in.pitch_dps = 0.0f;
    in.heading_deg = 42.0f;
    in.pitch_deg = 4.0f;
    in.roll_deg = -3.0f;
    in.g_force = 1.4f;
    in.temp_c = 37.5f;
    in.imu_available = true;
    in.fps = 40;
    in.free_heap_kb = 184;
    in.free_heap_valid = true;
    in.frame_ms = 17;
    in.frame_time_valid = true;
    in.wifi_tx_dbm = 20;
    in.wifi_tx_valid = true;
    return in;
}

uint32_t frame_hash()
{
    uint32_t h = 2166136261u;
    const uint8_t *p = reinterpret_cast<const uint8_t *>(lv_stub_buffer());
    for (int i = 0; i < hud_canvas::kW * hud_canvas::kH * 2; ++i) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

int white_pixels()
{
    const uint16_t white = lv_color_make(255, 255, 255).full;
    int n = 0;
    for (int i = 0; i < hud_canvas::kW * hud_canvas::kH; ++i) {
        if (lv_stub_buffer()[i].full == white) ++n;
    }
    return n;
}

} // namespace

int main()
{
    const float t0 = hud_ui::halo_breath(0.0f);
    const float quarter = hud_ui::halo_breath(0.625f);
    const float half = hud_ui::halo_breath(1.25f);
    const float three_quarter = hud_ui::halo_breath(1.875f);
    const float full = hud_ui::halo_breath(2.5f);

    if (!close_to(t0, 0.85f) || !close_to(quarter, 1.0f) ||
        !close_to(half, 0.85f) || !close_to(three_quarter, 0.7f) ||
        !close_to(full, 0.85f)) {
        std::printf("alive FAIL: %.6f %.6f %.6f %.6f %.6f\n",
                    t0, quarter, half, three_quarter, full);
        return 1;
    }
    for (int i = 0; i <= 2500; ++i) {
        const float v = hud_ui::halo_breath(static_cast<float>(i) / 1000.0f);
        if (v < 0.69999f || v > 1.00001f) {
            std::printf("alive FAIL: out of range at %d ms: %.6f\n", i, v);
            return 1;
        }
    }
    // The scale must reach the real Canvas halo path, not only the formula,
    // and it must not change the solid core pixels.
    const HaloFrame dim = halo_frame(0.7f);
    const HaloFrame full_scale = halo_frame(1.0f);
    if (dim.sum == 0 || full_scale.sum <= dim.sum ||
        dim.core == 0 || dim.core != full_scale.core) {
        std::printf("alive FAIL: halo render sum %u -> %u, core %d -> %d\n",
                    dim.sum, full_scale.sum, dim.core, full_scale.core);
        return 1;
    }

    // A steady Flight frame is static except for halo breathing. Its frame at
    // 8.0 s and 10.5 s has the same breath phase (2.5 s period); 8.625 s has
    // a dimmer halo. Core pixels must not change at either sample.
    hud_ui::init();
    hud_ui::HudSettings s = hud_ui::settings();
    s.mode = hud_ui::HudMode::Flight;
    s.glow = true;
    s.battle_damage = false;
    hud_ui::set_settings(s);
    hud_ui::init();
    for (uint32_t t = 2000; t < 8000; t += 25) hud_ui::update(frame_input(t));
    hud_ui::update(frame_input(8000));
    const uint32_t h8000 = frame_hash();
    const int w8000 = white_pixels();
    hud_ui::update(frame_input(8625));
    const uint32_t h8625 = frame_hash();
    const int w8625 = white_pixels();
    hud_ui::update(frame_input(10500));
    const uint32_t h10500 = frame_hash();
    if (h8000 == h8625) {
        std::printf("alive FAIL: steady halo did not breathe\n");
        return 1;
    }
    if (h8000 != h10500) {
        std::printf("alive FAIL: steady scene is not periodic (8.0/10.5 s)\n");
        return 1;
    }
    if (w8000 == 0 || w8000 != w8625) {
        std::printf("alive FAIL: halo scale changed core pixels (%d/%d)\n", w8000, w8625);
        return 1;
    }
    std::printf("alive ok\n");
    return 0;
}
