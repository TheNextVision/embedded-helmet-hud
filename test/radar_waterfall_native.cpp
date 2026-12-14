/**
 * Radar: honest channel wheel (angle = channel, radius = RSSI) and the
 * 10 x 12 scan waterfall that only pushes on a scan_seq change.
 */
#include "hud/hud_canvas.hpp"
#include "hud/hud_types.hpp"
#include "hud/hud_ui.hpp"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>

namespace {

hud_ui::HudInput make_input(uint32_t now_ms)
{
    hud_ui::HudInput in{};
    in.now_ms = now_ms;
    in.distance_mm = 1200;
    in.distance_in_range = true;
    in.g_force = 1.0f;
    in.imu_available = true;
    return in;
}

uint16_t px_at(int x, int y)
{
    const lv_color_t *buf = lv_stub_buffer();
    assert(buf != nullptr);
    return buf[y * hud_canvas::kW + x].full;
}

int lit_in(int x0, int y0, int x1, int y1)
{
    int lit = 0;
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            if (px_at(x, y) != 0) ++lit;
        }
    }
    return lit;
}

// Blip centre for one AP, computed with the same integer/float steps as
// hud_ui.cpp render_radar().
void blip_centre(int channel, int rssi, float spread_deg, int &bx, int &by)
{
    const int rx = 120;
    const int ry = 63;
    const int clamped = rssi;
    int pct = ((-clamped - 30) * 100) / 65;
    if (pct < 18) pct = 18;
    if (pct > 92) pct = 92;
    const float norm = static_cast<float>(pct) * 0.01f;
    const float ang = (-90.0f + static_cast<float>(channel - 1) * 30.0f) * 0.01745329252f +
                      spread_deg * 0.01745329252f;
    bx = rx + static_cast<int>(std::lround(std::cos(ang) * norm * 43.0f));
    by = ry + static_cast<int>(std::lround(std::sin(ang) * norm * 43.0f));
}

} // namespace

int main()
{
    hud_ui::init();
    hud_ui::HudSettings s = hud_ui::settings();
    s.mode = hud_ui::HudMode::Radar;
    hud_ui::set_settings(s);

    const uint16_t cyan = lv_color_hex(0x00E5FF).full;
    const uint16_t blue_d = lv_color_hex(0x002B55).full;

    // 1. One AP on channel 6 sits in the 6th sector, not at an invented bearing.
    hud_ui::RfSnapshot snap{};
    snap.count = 1;
    snap.top_rssi = -50;
    snap.scan_seq = 1;
    snap.ch_energy[0] = 12;   // channel 1
    snap.ch_energy[5] = 12;   // channel 6, matching the AP below
    std::snprintf(snap.entries[0].ssid, sizeof(snap.entries[0].ssid), "LAB-MESH");
    snap.entries[0].rssi = -50;
    snap.entries[0].channel = 6;

    hud_ui::HudInput in = make_input(20000);
    in.rf = &snap;
    hud_ui::update(in);

    int bx = 0, by = 0;
    blip_centre(6, -50, 0.0f, bx, by);
    assert(px_at(bx, by) == cyan);              // blip core
    assert(px_at(bx - 2, by) != cyan);          // and only a 3 x 3 blob
    assert(px_at(bx + 2, by) != cyan);
    assert(px_at(bx, by - 2) != cyan);
    assert(px_at(bx, by + 2) != cyan);

    // 2. Two APs on one channel spread by +/- 3.5 deg and do not overlap.
    snap.count = 2;
    snap.entries[0].rssi = -100;
    snap.entries[0].channel = 6;
    snap.entries[1].rssi = -100;
    snap.entries[1].channel = 6;
    hud_ui::HudInput in2 = make_input(20025);
    in2.rf = &snap;
    hud_ui::update(in2);
    int ax0 = 0, ay0 = 0, ax1 = 0, ay1 = 0;
    blip_centre(6, -100, -3.5f, ax0, ay0);
    blip_centre(6, -100, 3.5f, ax1, ay1);
    assert(px_at(ax0, ay0) == cyan);
    assert(px_at(ax1, ay1) == cyan);
    assert(std::abs(ax0 - ax1) > 2 || std::abs(ay0 - ay1) > 2);

    // 3. Left-flank Peak RSSI block active, no stationary waterfall bars, right flank clear.
    assert(lit_in(4, 25, 56, 90) > 20);
    assert(lit_in(10, 56, 48, 73) > 0);
    assert(px_at(46, 56) == blue_d);     // -50 dBm leaves top bar unlit in blue_d
    assert(lit_in(4, 95, 63, 123) == 0);
    assert(lit_in(184, 25, 236, 90) == 0);

    // 4. Without RF data the bar area is static (no animated fake spectrum).
    hud_ui::init();
    hud_ui::set_settings(s);
    hud_ui::HudInput none = make_input(30000);
    hud_ui::update(none);
    const int bars_a = lit_in(76, 116, 159, 130);
    uint16_t row_a[84];
    for (int x = 76; x <= 159; ++x) row_a[x - 76] = px_at(x, 120);
    hud_ui::update(make_input(30500));
    const int bars_b = lit_in(76, 116, 159, 130);
    assert(bars_a == bars_b);
    for (int x = 76; x <= 159; ++x) assert(px_at(x, 120) == row_a[x - 76]);
    assert(lit_in(100, 118, 140, 124) > 5);   // NO SCAN label

    std::puts("radar: channel wheel placement, spread, waterfall and no-scan bars OK");
    return 0;
}
