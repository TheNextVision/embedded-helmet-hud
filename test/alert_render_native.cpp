/**
 * WP12 render pin: the alert box must appear, grow, type and select the
 * Master Caution from the real HUD render path. A missing alert, an extra
 * queued alert, a reversed queue or a header that picks the first entry
 * changes these pixels/hashes.
 */
#include "hud/hud_alert.hpp"
#include "hud/hud_canvas.hpp"
#include "hud/hud_types.hpp"
#include "hud/hud_ui.hpp"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

constexpr uint32_t kBase = 6000;
constexpr int kW = 240;
constexpr int kH = 135;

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

hud_ui::HudInput input(uint32_t now)
{
    hud_ui::HudInput in{};
    in.now_ms = now;
    in.distance_mm = 1200;
    in.distance_in_range = true;
    in.yaw_dps = 20.0f;
    in.pitch_dps = 10.0f;
    in.heading_deg = 42.0f;
    in.pitch_deg = 4.0f;
    in.roll_deg = -3.0f;
    in.g_force = 1.4f;
    in.temp_c = 37.5f;
    in.imu_available = true;
    in.fps = 40;
    in.free_psram_kb = 0;
    in.wifi_clients = 0;
    return in;
}

void settle()
{
    hud_ui::init();
    hud_ui::HudSettings cfg = hud_ui::settings();
    cfg.mode = hud_ui::HudMode::Mark46;
    cfg.glow = true;
    cfg.aa_lines = true;
    cfg.battle_damage = false;
    cfg.calib_grid = false;
    hud_ui::set_settings(cfg);
    uint32_t now = 2000;
    for (int i = 0; i < 160; ++i) {
        hud_ui::update(input(now));
        now += 25;
    }
    // Last update at the fixed shot base, so push_alert_level() starts at kBase.
    hud_ui::update(input(kBase));
}

uint32_t shot_no_alert()
{
    settle();
    hud_ui::update(input(kBase));
    return fnv1a(lv_stub_buffer());
}

uint32_t shot_after_push(const char *text, hud_ui::AlertLevel level, uint32_t at)
{
    hud_ui::push_alert_level(text, level);
    hud_ui::update(input(at));
    return fnv1a(lv_stub_buffer());
}

bool has_color(const lv_color_t *buf, int x0, int x1, int y0, int y1, uint32_t rgb)
{
    const uint16_t want = lv_color_hex(rgb).full;
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            if (buf[y * kW + x].full == want) return true;
        }
    }
    return false;
}

} // namespace

int main()
{
    // Missing vs present.
    const uint32_t none = shot_no_alert();
    const uint32_t info = shot_after_push("SYSTEM CHECK", hud_ui::AlertLevel::Info, kBase);
    assert(none != info);

    // Growth start: the 8 px box is already visible, but no text is drawn.
    settle();
    hud_ui::push_alert_level("GROW TEST", hud_ui::AlertLevel::Info);
    hud_ui::update(input(kBase));
    {
        const lv_color_t *buf = lv_stub_buffer();
        assert(hud_alert::grow_width(kBase, kBase) == 8);
        assert(has_color(buf, 116, 123, 106, 123, hud_alert::level_rgb(hud_ui::AlertLevel::Info)));
        assert(!has_color(buf, 8, 231, 109, 120, 0xFFFFFFU));
    }

    // Growth end: full-width box and the header, zero typed characters.
    settle();
    hud_ui::push_alert_level("GROW TEST", hud_ui::AlertLevel::Info);
    hud_ui::update(input(kBase + hud_alert::kGrowMs));
    {
        const lv_color_t *buf = lv_stub_buffer();
        assert(hud_alert::grow_width(kBase, kBase + 120) == 224);
        assert(has_color(buf, 8, 231, 106, 124, hud_alert::level_rgb(hud_ui::AlertLevel::Info)));
        // Centre header region only: the box border and +N cannot satisfy this.
        assert(has_color(buf, 80, 160, 109, 113, hud_alert::level_rgb(hud_ui::AlertLevel::Info)));
        assert(!has_color(buf, 8, 231, 116, 120, 0xFFFFFFU));
    }

    // Typing endpoints: one character at 18 ms, then a clipped final character
    // is still absent one millisecond before its slot.
    const char *long_text = "123456789012345678901234567890123456789";
    const int long_len = static_cast<int>(std::strlen(long_text));
    assert(long_len == 39);

    settle();
    hud_ui::push_alert_level(long_text, hud_ui::AlertLevel::Info);
    hud_ui::update(input(kBase + 120 + 18));
    const uint32_t typed_one = fnv1a(lv_stub_buffer());
    {
        const lv_color_t *buf = lv_stub_buffer();
        assert(has_color(buf, 8, 231, 116, 120, 0xFFFFFFU));
        assert(!has_color(buf, 195, 197, 116, 120, 0xFFFFFFU)); // last glyph not yet
    }

    settle();
    hud_ui::push_alert_level(long_text, hud_ui::AlertLevel::Info);
    hud_ui::update(input(kBase + 120 + 18 * static_cast<uint32_t>(long_len) - 1));
    const uint32_t typed_almost = fnv1a(lv_stub_buffer());
    assert(typed_one != typed_almost);

    settle();
    hud_ui::push_alert_level(long_text, hud_ui::AlertLevel::Info);
    hud_ui::update(input(kBase + 120 + 18 * static_cast<uint32_t>(long_len)));
    const uint32_t typed_full = fnv1a(lv_stub_buffer());
    assert(typed_almost != typed_full);
    {
        const lv_color_t *buf = lv_stub_buffer();
        assert(has_color(buf, 43, 45, 116, 120, 0xFFFFFFU)); // first glyph
        assert(has_color(buf, 195, 197, 116, 120, 0xFFFFFFU)); // final glyph
    }

    // A single Caution and a single Warning must draw their headers in the
    // centred header region, independent of +N and the box/screen border.
    settle();
    hud_ui::push_alert_level("PSRAM LOW", hud_ui::AlertLevel::Caution);
    hud_ui::update(input(kBase + 120 + 18 * 9));
    assert(hud_ui::alert_level() == 1);
    assert(has_color(lv_stub_buffer(), 100, 140, 109, 113,
                     hud_alert::level_rgb(hud_ui::AlertLevel::Caution)));

    settle();
    hud_ui::push_alert_level("IMU LOST", hud_ui::AlertLevel::Warning);
    hud_ui::update(input(kBase + 500));
    assert(hud_ui::alert_level() == 2);
    assert(has_color(lv_stub_buffer(), 100, 140, 109, 113,
                     hud_alert::level_rgb(hud_ui::AlertLevel::Warning)));

    // Caution selects the amber header even when Info was queued first.
    settle();
    hud_ui::push_alert("INFO FIRST");
    hud_ui::push_alert_level("PSRAM LOW", hud_ui::AlertLevel::Caution);
    hud_ui::update(input(kBase + 120 + 18 * 13));
    const uint32_t caution_top = fnv1a(lv_stub_buffer());
    assert(caution_top != none);
    {
        const lv_color_t *buf = lv_stub_buffer();
        assert(hud_ui::alert_level() == 1);
        assert(has_color(buf, 8, 231, 109, 113, hud_alert::level_rgb(hud_ui::AlertLevel::Caution)));
        assert(has_color(buf, 214, 231, 109, 113, hud_alert::level_rgb(hud_ui::AlertLevel::Caution)));
    }

    // Warning outranks the earlier Info. The header and the 1 px screen border
    // are both red, and ack removes both the warning and its border.
    settle();
    hud_ui::push_alert("INFO FIRST");
    hud_ui::push_alert_level("IMU LOST", hud_ui::AlertLevel::Warning);
    hud_ui::update(input(kBase + 500));
    const uint32_t warning_top = fnv1a(lv_stub_buffer());
    assert(warning_top != none);
    {
        const lv_color_t *buf = lv_stub_buffer();
        assert(hud_ui::alert_level() == 2);
        assert(has_color(buf, 8, 231, 109, 113, hud_alert::level_rgb(hud_ui::AlertLevel::Warning)));
        assert(has_color(buf, 0, 0, 0, 0, hud_alert::level_rgb(hud_ui::AlertLevel::Warning)));
    }

    // The warning border is 2 Hz on/off and stops after 3 s even if the warning
    // is still latched; acknowledgement stops it immediately.
    settle();
    hud_ui::push_alert_level("IMU LOST", hud_ui::AlertLevel::Warning);
    hud_ui::update(input(kBase + 250)); // odd half-period: border off
    {
        const lv_color_t *buf = lv_stub_buffer();
        assert(!has_color(buf, 0, 0, 0, 0, hud_alert::level_rgb(hud_ui::AlertLevel::Warning)));
    }
    settle();
    hud_ui::push_alert_level("IMU LOST", hud_ui::AlertLevel::Warning);
    hud_ui::update(input(kBase + 3000));
    {
        const lv_color_t *buf = lv_stub_buffer();
        assert(!has_color(buf, 0, 0, 0, 0, hud_alert::level_rgb(hud_ui::AlertLevel::Warning)));
    }

    settle();
    hud_ui::push_alert_level("IMU LOST", hud_ui::AlertLevel::Warning);
    hud_ui::update(input(kBase + 120));
    assert(hud_ui::alert_level() == 2);
    hud_ui::ack_alerts();
    hud_ui::update(input(kBase + 150));
    assert(hud_ui::alert_level() == -1);

    // Reversing the two queued alerts must not change the Master Caution: the
    // warning is still the top entry and the frame stays identical.
    settle();
    hud_ui::push_alert("INFO FIRST");
    hud_ui::push_alert_level("IMU LOST", hud_ui::AlertLevel::Warning);
    hud_ui::update(input(kBase + 120 + 18 * 8));
    const uint32_t order_a = fnv1a(lv_stub_buffer());
    settle();
    hud_ui::push_alert_level("IMU LOST", hud_ui::AlertLevel::Warning);
    hud_ui::push_alert("INFO FIRST");
    hud_ui::update(input(kBase + 120 + 18 * 8));
    const uint32_t order_b = fnv1a(lv_stub_buffer());
    assert(order_a == order_b);

    // Extra entry changes the drawn output through the +N marker.
    settle();
    hud_ui::push_alert("ONLY INFO");
    hud_ui::update(input(kBase + 120 + 18 * 9));
    const uint32_t one_info = fnv1a(lv_stub_buffer());
    settle();
    hud_ui::push_alert("ONLY INFO");
    hud_ui::push_alert_level("EXTRA", hud_ui::AlertLevel::Info);
    hud_ui::update(input(kBase + 120 + 18 * 9));
    const uint32_t two_info = fnv1a(lv_stub_buffer());
    assert(one_info != two_info);

    // The real update path must feed the IMU edge into the queue.
    settle();
    hud_ui::HudInput lost = input(kBase + 25);
    lost.imu_available = false;
    hud_ui::update(lost);
    assert(hud_ui::alert_level() == 2);

    // Grown Info alert must not render the old orange border runner.
    settle();
    hud_ui::push_alert_level("SYSTEM CHECK", hud_ui::AlertLevel::Info);
    hud_ui::update(input(kBase + 120 + 300));
    {
        const lv_color_t *buf = lv_stub_buffer();
        assert(!has_color(buf, 8, 231, 106, 106, 0xFF6A00U));
        assert(!has_color(buf, 8, 231, 124, 124, 0xFF6A00U));
    }

    std::printf("alert render tests passed\n");
    return 0;
}
