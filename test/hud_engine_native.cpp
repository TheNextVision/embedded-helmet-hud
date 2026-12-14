#include "hal/imu_filter.hpp"
#include "hud/hud_canvas.hpp"
#include "hud/hud_parallax.hpp"
#include "hud/hud_types.hpp"

#include <cassert>
#include <cmath>
#include <cstdint>

int main()
{
    // 1. 6/9-DOF AttitudeProcessor: gravity tilt, heading, impact & faceplate-open
    {
        imu_filter::AttitudeProcessor att;
        const imu_filter::FullAxisMap map{1, 0, 2, 1.0f, 1.0f, 1.0f}; // Y=vertical, X=pitch, Z=roll
        constexpr int16_t kOneG = static_cast<int16_t>(imu_filter::AttitudeProcessor::kAccelLsbPerG);

        // Resting upright (Y = +1g)
        imu_filter::ImuMotion m{};
        for (int i = 0; i < 40; ++i) {
            m = att.update(0, kOneG, 0, 0.0f, 0.0f, 0.0f, 32.5f, map, 0.025f);
        }
        assert(std::fabs(m.g_force - 1.0f) < 0.02f);
        assert(std::fabs(m.pitch_deg) < 1.0f);
        assert(std::fabs(m.roll_deg) < 1.0f);
        assert(!m.impact_triggered);
        assert(!m.faceplate_open);

        // Turning left (+90 deg/s for 0.5 s) -> heading decreases by 45 deg -> 315 deg
        for (int i = 0; i < 20; ++i) {
            m = att.update(0, kOneG, 0, 90.0f, 0.0f, 0.0f, 32.5f, map, 0.025f);
        }
        assert(m.heading_deg > 310.0f && m.heading_deg < 320.0f);

        // Impact spike (> 2.2g) triggers once, then cools down for 500 ms
        m = att.update(0, static_cast<int16_t>(kOneG * 2.5f), 0, 0.0f, 0.0f, 0.0f, 32.5f, map, 0.025f);
        assert(m.impact_triggered);
        m = att.update(0, static_cast<int16_t>(kOneG * 2.5f), 0, 0.0f, 0.0f, 0.0f, 32.5f, map, 0.025f);
        assert(!m.impact_triggered);

        // Tilt faceplate open (> 48 deg pitch nose-up) for >= 600 ms (700 ms -> true)
        const int16_t z_open = static_cast<int16_t>(-kOneG * 0.94f);
        const int16_t y_open = static_cast<int16_t>(kOneG * 0.34f); // ~70 deg pitch
        for (int i = 0; i < 60; ++i) {
            m = att.update(0, y_open, z_open, 0.0f, 0.0f, 0.0f, 32.5f, map, 0.025f);
        }
        assert(m.pitch_deg > 48.0f);
        assert(m.faceplate_open);

        // Close faceplate (< 22 deg pitch) for >= 250 ms -> clears standby
        for (int i = 0; i < 60; ++i) {
            m = att.update(0, kOneG, 0, 0.0f, 0.0f, 0.0f, 32.5f, map, 0.025f);
        }
        assert(!m.faceplate_open);

        // Flipping roll_sign to -1.0f inverts roll_deg without altering pitch_deg
        imu_filter::AttitudeProcessor att_pos, att_neg;
        const imu_filter::FullAxisMap map_neg{1, 0, 2, 1.0f, 1.0f, -1.0f};
        const int16_t x_tilt = static_cast<int16_t>(kOneG * 0.5f);
        const int16_t y_tilt = static_cast<int16_t>(kOneG * 0.866f);
        imu_filter::ImuMotion mp{}, mn{};
        for (int i = 0; i < 60; ++i) {
            mp = att_pos.update(x_tilt, y_tilt, 0, 0.0f, 0.0f, 0.0f, 32.5f, map, 0.025f);
            mn = att_neg.update(x_tilt, y_tilt, 0, 0.0f, 0.0f, 0.0f, 32.5f, map_neg, 0.025f);
        }
        assert(mp.roll_deg > 20.0f && mn.roll_deg < -20.0f);
        assert(std::fabs(mp.roll_deg + mn.roll_deg) < 0.1f);
        assert(std::fabs(mp.pitch_deg - mn.pitch_deg) < 0.1f);

        // Horizon level calibration zeros a +20 deg nose-up board, and reset restores it
        imu_filter::AttitudeProcessor att_cal;
        const int16_t z_20 = static_cast<int16_t>(-kOneG * 0.342f);
        const int16_t y_20 = static_cast<int16_t>(kOneG * 0.940f);
        imu_filter::ImuMotion mc{};
        for (int i = 0; i < 60; ++i) {
            mc = att_cal.update(0, y_20, z_20, 0.0f, 0.0f, 0.0f, 32.5f, map, 0.025f);
        }
        assert(mc.pitch_deg > 18.0f && mc.pitch_deg < 22.0f);
        float p_off = 0.0f, r_off = 0.0f;
        att_cal.calibrate_level_here(p_off, r_off);
        assert(p_off > 18.0f && p_off < 22.0f);
        mc = att_cal.update(0, y_20, z_20, 0.0f, 0.0f, 0.0f, 32.5f, map, 0.025f);
        assert(std::fabs(mc.pitch_deg) < 0.2f);
        att_cal.reset_level_offsets();
        mc = att_cal.update(0, y_20, z_20, 0.0f, 0.0f, 0.0f, 32.5f, map, 0.025f);
        assert(mc.pitch_deg > 18.0f && mc.pitch_deg < 22.0f);

        // Nose-down (+Z gravity projection, negative pitch_dps) yields negative pitch_deg
        imu_filter::AttitudeProcessor att_down;
        imu_filter::ImuMotion md{};
        for (int i = 0; i < 60; ++i) {
            md = att_down.update(0, y_20, -z_20, 0.0f, -15.0f, 0.0f, 32.5f, map, 0.025f);
        }
        assert(md.pitch_deg < -18.0f);

        // Brisk upward lift (>22 deg pitch & >45 deg/s) triggers faceplate_open immediately
        imu_filter::AttitudeProcessor att_lift;
        const int16_t z_26 = static_cast<int16_t>(-kOneG * 0.438f);
        const int16_t y_26 = static_cast<int16_t>(kOneG * 0.899f);
        imu_filter::ImuMotion ml{};
        for (int i = 0; i < 30; ++i) {
            ml = att_lift.update(0, y_26, z_26, 0.0f, 60.0f, 0.0f, 32.5f, map, 0.025f);
        }
        assert(ml.pitch_deg > 22.0f && ml.faceplate_open);
    }

    // 2. Runtime ParallaxFilter re-configuration
    {
        hud_parallax::ParallaxFilter filter;
        hud_parallax::Config cfg = filter.config();
        cfg.max_offset_x = 20.0f;
        filter.set_config(cfg);
        hud_parallax::Offset off{};
        for (int i = 0; i < 60; ++i) {
            off = filter.step(200.0f, 0.0f, 0.025f);
        }
        assert(std::fabs(off.x) <= 20.01f);
        assert(std::fabs(off.x) > 15.0f);
    }

    // 3. 240x135 RGB565 Canvas primitives, clipping, 3x5 font & glitch FX
    {
        static lv_color_t buf[hud_canvas::kW * hud_canvas::kH];
        hud_canvas::Canvas c(buf);
        c.clear(lv_color_black());
        c.draw_hex(120.0f, 67.0f, 31.0f, 17.0f, 0.0f,
                   lv_color_hex(0xFF1A1A), lv_color_hex(0x4D0000), true, true);
        c.draw_arc(120.0f, 67.0f, 40.0f, 0.0f, 1.5f,
                   lv_color_hex(0x00E5FF), lv_color_hex(0x003366), true, 12);
        c.draw_corner_brackets(120, 67, 42, 27, 7,
                               lv_color_hex(0xFF1A1A), lv_color_hex(0x4D0000), true);
        c.set_clip(10, 10, 80, 20);
        c.draw_text(12, 12, "MK46.PRO 1234 MM", lv_color_white());
        c.clear_clip();

        int lit_before = 0;
        for (int i = 0; i < hud_canvas::kW * hud_canvas::kH; ++i) {
            if (buf[i].full != 0) ++lit_before;
        }
        assert(lit_before > 150);

        c.apply_glitch(12345U);
        int lit_after = 0;
        for (int i = 0; i < hud_canvas::kW * hud_canvas::kH; ++i) {
            if (buf[i].full != 0) ++lit_after;
        }
        assert(lit_after > 150);

        // Giant zoomed lines and arcs clip safely without crashing or leaking OOB
        c.clear(lv_color_black());
        c.draw_line_glow(-800, -500, 1000, 900, lv_color_hex(0x00E5FF), lv_color_hex(0x003366), true);
        c.draw_arc(120.0f, 67.0f, 110.0f, 0.0f, 6.28f, lv_color_hex(0x00E5FF), lv_color_hex(0x003366), true, 36);
        c.draw_arc(120.0f, 67.0f, 400.0f, 0.0f, 6.28f, lv_color_hex(0xFF1A1A), lv_color_hex(0x4D0000), true, 36);
        int lit_zoom = 0;
        for (int i = 0; i < hud_canvas::kW * hud_canvas::kH; ++i) {
            if (buf[i].full != 0) ++lit_zoom;
        }
        assert(lit_zoom > 50);

        // Additive-max hline/vline spans preserve brighter overlapping channels
        c.clear(lv_color_black());
        c.draw_hline_max(10, 30, 15, lv_color_make(240, 0, 0));
        c.draw_vline_max(20, 5, 25, lv_color_make(0, 220, 255));
        const lv_color_t cross = buf[15 * hud_canvas::kW + 20];
        assert(cross.ch.red > 20 && cross.ch.green > 40 && cross.ch.blue > 20);

        // Battle-damage primitive hooks, artifacts & 9-mode count check
        assert(static_cast<uint8_t>(hud_ui::HudMode::Count) == 9U);
        assert(static_cast<uint8_t>(hud_ui::HudMode::Mark2) == 6U);
        assert(static_cast<uint8_t>(hud_ui::HudMode::Mark3) == 7U);
        assert(static_cast<uint8_t>(hud_ui::HudMode::Mark42) == 8U);
        assert(static_cast<uint8_t>(hud_ui::BootStyle::Count) == 5U);
        assert(static_cast<uint8_t>(hud_ui::BootStyle::JarvisWake) == 1U);
        assert(static_cast<uint8_t>(hud_ui::BootStyle::NanoWeave) == 3U);
        assert(static_cast<uint8_t>(hud_ui::BootStyle::Mark42) == 4U);
        assert(static_cast<uint8_t>(hud_ui::DamageStyle::Count) == 3U);
        assert(static_cast<uint8_t>(hud_ui::DamageStyle::Structural) == 0U);
        assert(static_cast<uint8_t>(hud_ui::DamageStyle::Thermal) == 1U);
        assert(static_cast<uint8_t>(hud_ui::DamageStyle::Signal) == 2U);

        uint32_t style_hash[3] = {};
        for (uint8_t style = 0; style < 3U; ++style) {
            c.clear(lv_color_black());
            c.set_damage(12345U, true, 1.0f, style);
            c.draw_hex(120.0f, 67.0f, 19.0f, 19.0f, 0.0f,
                       lv_color_hex(0xFF1A1A), lv_color_hex(0x4D0000), true, true);
            c.draw_arc(120.0f, 67.0f, 44.0f, 0.0f, 1.5f,
                       lv_color_hex(0x00E5FF), lv_color_hex(0x003366), true, 12);
            c.draw_corner_brackets(120, 67, 42, 27, 7,
                                   lv_color_hex(0xFF1A1A), lv_color_hex(0x4D0000), true);
            c.draw_text(120, 90, "1200 MM", lv_color_white(), hud_canvas::TextAlign::Center);
            c.clear_damage();
            c.apply_damage_artifacts(12345U, 2, style);
            int lit_dmg = 0;
            uint32_t h = 2166136261U;
            for (int i = 0; i < hud_canvas::kW * hud_canvas::kH; ++i) {
                if (buf[i].full != 0) ++lit_dmg;
                h = (h ^ buf[i].full) * 16777619U;
            }
            assert(lit_dmg > 30);
            style_hash[style] = h;
        }
        // The three models must render genuinely different damage frames.
        assert(style_hash[0] != style_hash[1]);
        assert(style_hash[1] != style_hash[2]);
        assert(style_hash[0] != style_hash[2]);
    }

    return 0;
}
