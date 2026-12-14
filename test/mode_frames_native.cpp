/**
 * WP5 golden baseline: render every mode at steady state, at 150 mm proximity
 * (which fills the ToF sparkline), at boot p = 0.3 / 0.6 / 0.9 and at open
 * p = 0.4, then print an FNV-1a hash over the RGB565 buffer.
 *
 * A non-zero, settled parallax offset is part of every frame, so the shared
 * ModeFrame layer math is covered by the hashes.
 */
#include "hud/hud_canvas.hpp"
#include "hud/hud_types.hpp"
#include "hud/hud_ui.hpp"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

constexpr int kW = 240;
constexpr int kH = 135;
constexpr uint32_t kBootMs = 1550;
constexpr uint32_t kOpenMs = 580;

uint32_t fnv1a(const lv_color_t *buf)
{
    uint32_t h = 2166136261u;
    const uint8_t *bytes = reinterpret_cast<const uint8_t *>(buf);
    for (int i = 0; i < kW * kH * static_cast<int>(sizeof(lv_color_t)); ++i) {
        h ^= bytes[i];
        h *= 16777619u;
    }
    return h;
}

hud_ui::HudInput input(uint32_t now, int dist, bool range)
{
    hud_ui::HudInput in{};
    in.now_ms = now;
    in.distance_mm = dist;
    in.distance_in_range = range;
    in.yaw_dps = 20.0f;
    in.pitch_dps = 10.0f;
    in.heading_deg = 42.0f;
    in.pitch_deg = 4.0f;
    in.roll_deg = -3.0f;
    in.g_force = 1.4f;
    in.temp_c = 37.5f;
    in.imu_available = true;
    in.fps = 40;
    // WP14 Suit Core telemetry fixture: real-value path, full sparkline.
    in.free_heap_kb = 184;
    in.free_heap_valid = true;
    in.frame_ms = 17;
    in.frame_time_valid = true;
    in.wifi_tx_dbm = 20;
    in.wifi_tx_valid = true;
    return in;
}

const char *kModeNames[9] = {"mark46", "combat", "flight", "radar", "suitcore", "stealth", "mark2", "mark3", "mark42"};

} // namespace

int main()
{
    hud_ui::init();
    uint32_t now = 2000;

    for (int mode = 0; mode < 9; ++mode) {
        hud_ui::HudSettings s = hud_ui::settings();
        s.mode = static_cast<hud_ui::HudMode>(mode);
        s.glow = true;
        s.battle_damage = false;
        s.damage_style = hud_ui::DamageStyle::Structural;
        s.boot_style = hud_ui::BootStyle::MarkVII;
        hud_ui::set_settings(s);

        // Settle the damped-spring parallax and finish the mode transition.
        for (int i = 0; i < 120; ++i) {
            hud_ui::update(input(now, 1200, true));
            now += 25;
        }
        hud_ui::update(input(now, 1200, true));
        std::printf("%s steady %08x\n", kModeNames[mode], fnv1a(lv_stub_buffer()));
        now += 1000;

        // Proximity warning at 150 mm plus a filled ToF sparkline.
        for (int i = 0; i < 60; ++i) {
            hud_ui::update(input(now, 150, true));
            now += 25;
        }
        hud_ui::update(input(now, 150, true));
        std::printf("%s prox150 %08x\n", kModeNames[mode], fnv1a(lv_stub_buffer()));
        now += 1000;

        uint32_t last_boot_shot = now;
        for (int b = 1; b <= 3; ++b) {
            const float p = 0.3f * static_cast<float>(b);
            hud_ui::trigger_boot();
            last_boot_shot = now + static_cast<uint32_t>(std::lround(p * static_cast<float>(kBootMs)));
            hud_ui::update(input(last_boot_shot, 1200, true));
            char kind[16];
            std::snprintf(kind, sizeof(kind), "boot%d", b);
            std::printf("%s %s %08x\n", kModeNames[mode], kind, fnv1a(lv_stub_buffer()));
            now += 2000;
        }

        // The preview starts at the last update, not at the advanced `now`;
        // shooting from the old `now` skipped the preview and hashed a black
        // frame. Capture the real 40 % open frame.
        hud_ui::trigger_open_fx();
        hud_ui::update(input(last_boot_shot + kOpenMs * 4 / 10, 1200, true));
        std::printf("%s open40 %08x\n", kModeNames[mode], fnv1a(lv_stub_buffer()));
        now += 3000;
    }

    // Second pass: steady frames with a settled zero parallax at a fixed t = 8 s.
    // The Design Lab steady contract compares these, so a spring rounding
    // difference cannot hide a drawing difference.
    for (int mode = 0; mode < 9; ++mode) {
        // Fresh UI state, boot over at 1550 ms, then settle from 2000 ms and
        // hash the steady frame at a fixed t = 8 s. No hand-set render state:
        // only update() runs the real path.
        hud_ui::init();
        hud_ui::HudSettings s = hud_ui::settings();
        s.mode = static_cast<hud_ui::HudMode>(mode);
        s.battle_damage = false;
        hud_ui::set_settings(s);
        // Setting a mode starts the normal transition and banner. A steady0
        // capture is a settled frame with no overlay, so clear that fresh
        // transition state after selecting the mode.
        hud_ui::init();
        uint32_t t = 2000;
        for (int i = 0; i < 240; ++i) {
            hud_ui::HudInput in = input(t, 1200, true);
            in.yaw_dps = 0.0f;
            in.pitch_dps = 0.0f;
            hud_ui::update(in);
            t += 25;
        }
        hud_ui::HudInput shot = input(8000, 1200, true);
        shot.yaw_dps = 0.0f;
        shot.pitch_dps = 0.0f;
        hud_ui::update(shot);
        std::printf("%s steady0 %08x\n", kModeNames[mode], fnv1a(lv_stub_buffer()));
    }

    // WP4 call site: with center_dx = +7 the finished Mark 46 frame must be the
    // unshifted frame moved exactly 7 px right, with a black left edge.
    hud_ui::init();
    hud_ui::HudSettings align = hud_ui::settings();
    align.mode = hud_ui::HudMode::Mark46;
    align.center_dx = 0;
    align.center_dy = 0;
    hud_ui::set_settings(align);
    for (uint32_t t = 2000; t < 5000; t += 25) hud_ui::update(input(t, 1200, true));
    hud_ui::update(input(16000, 1200, true));   // finish the mode transition
    hud_ui::update(input(20000, 1200, true));   // steady frame at t = 20 s
    static lv_color_t base[kW * kH];
    std::memcpy(base, lv_stub_buffer(), sizeof(base));
    align.center_dx = 7;
    hud_ui::set_settings(align);
    hud_ui::update(input(20000, 1200, true));   // same t: same scene, shifted
    const lv_color_t *shifted = lv_stub_buffer();
    for (int y = 0; y < kH; ++y) {
        for (int x = 0; x < kW; ++x) {
            const lv_color_t expect = (x < 7) ? lv_color_black() : base[y * kW + x - 7];
            if (shifted[y * kW + x].full != expect.full) {
                std::printf("centre shift FAIL at (%d,%d)\n", x, y);
                return 1;
            }
        }
    }
    std::puts("centre shift +7 px matches the unshifted frame");
    return 0;
}
