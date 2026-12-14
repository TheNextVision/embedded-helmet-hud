/**
 * WP11 render-level pin: the five Mark 46 hexes must draw the state that the
 * shared rule table selected. Colours are sampled inside each hex, where only
 * the 3 x 5 letter lives; the hex border is outside the sample box.
 *
 * A missing letter, a wrong channel colour, a clock that never blinks or a
 * cluster that ignores the boot reveal changes these samples even when the
 * pure classification fixture still passes.
 */
#include "hud/hud_canvas.hpp"
#include "hud/hud_status.hpp"
#include "hud/hud_types.hpp"
#include "hud/hud_ui.hpp"

#include <cassert>
#include <cstdint>
#include <cstdio>

namespace {

using hud_status::kHexCount;
using hud_status::kHexX;
using hud_status::kHexY;

struct Spec {
    bool imu;
    int dist;
    bool range;
    uint8_t clients;
    bool eye;
    bool clock;
    uint32_t now;
};

struct Sample {
    bool present[kHexCount];
    uint16_t color[kHexCount];
    int region_lit;
    bool clock_dim_ring;
};

bool has_exact(const lv_color_t *buf, int x0, int x1, int y0, int y1,
               uint16_t want);

void fill_input(hud_ui::HudInput &in, const Spec &s, uint32_t now)
{
    in = hud_ui::HudInput{};
    in.now_ms = now;
    in.distance_mm = s.dist;
    in.distance_in_range = s.range;
    in.yaw_dps = 20.0f;
    in.pitch_dps = 10.0f;
    in.heading_deg = 42.0f;
    in.pitch_deg = 4.0f;
    in.roll_deg = -3.0f;
    in.g_force = 1.4f;
    in.temp_c = 37.5f;
    in.imu_available = s.imu;
    in.fps = 40;
    in.wifi_clients = s.clients;
    in.eye_on = s.eye;
    in.clock_valid = s.clock;
}

Sample sample_cluster(const lv_color_t *buf)
{
    Sample out{};
    for (int i = 0; i < kHexCount; ++i) {
        // Letter box: exactly the 3 x 5 glyph area (x -1..+1, y -2..+2). The
        // hex border and the proximity corner bracket stay outside, so the
        // first lit pixel is a letter pixel and a missing letter reads empty.
        for (int y = kHexY[i] - 2; y <= kHexY[i] + 2 && !out.present[i]; ++y) {
            for (int x = kHexX[i] - 1; x <= kHexX[i] + 1; ++x) {
                const lv_color_t px = buf[y * hud_canvas::kW + x];
                if (px.full != 0U) {
                    out.present[i] = true;
                    out.color[i] = px.full;
                    break;
                }
            }
        }
    }
    // Boot probe for hex 0 (I): its final centre plus the full 18/14 px slide.
    // The Mark 46 left arc starts near x 70, so this box stops at 54 and stays
    // clear of it. A reveal start moved earlier puts a shifted I here.
    for (int y = 92; y <= 110; ++y) {
        for (int x = 32; x <= 54; ++x) {
            if (buf[y * hud_canvas::kW + x].full != 0U) ++out.region_lit;
        }
    }
    const uint16_t dim_amber = lv_color_mix(lv_color_hex(0xFF6A00),
                                            lv_color_black(), 96).full;
    out.clock_dim_ring = has_exact(buf, kHexX[4] - 7, kHexX[4] + 7,
                                   kHexY[4] - 7, kHexY[4] + 7, dim_amber);
    return out;
}

Sample render(const Spec &s)
{
    hud_ui::init();
    hud_ui::HudSettings cfg = hud_ui::settings();
    cfg.mode = hud_ui::HudMode::Mark46;
    cfg.glow = true;
    cfg.aa_lines = true;
    hud_ui::set_settings(cfg);

    uint32_t now = 2000;
    hud_ui::HudInput in{};
    for (int i = 0; i < 160; ++i) {
        fill_input(in, s, now);
        hud_ui::update(in);
        // WP12 would overlay a latched IMU-loss warning on the status cluster.
        // This test is about the hex states, so acknowledge that warning after
        // each frame; the IMU input itself stays false.
        hud_ui::ack_alerts();
        now += 25;
    }
    fill_input(in, s, s.now);
    hud_ui::update(in);
    hud_ui::ack_alerts();
    return sample_cluster(lv_stub_buffer());
}

Sample render_boot(float p, const Spec &s)
{
    // Boot captures only test the status reveal. A real Wi-Fi client would
    // raise an Info alert whose box covers the hex cluster; keep that monitor
    // edge out of this capture and acknowledge the IMU warning for the fault
    // boot sample.
    Spec b = s;
    b.clients = 0;
    hud_ui::init();
    hud_ui::HudSettings cfg = hud_ui::settings();
    cfg.mode = hud_ui::HudMode::Mark46;
    cfg.glow = true;
    cfg.aa_lines = true;
    hud_ui::set_settings(cfg);

    // Advance the shared clock to 2000 ms first: init() does not change
    // g_last_now_ms, and trigger_boot() is relative to the last update.
    hud_ui::HudInput in{};
    fill_input(in, b, 2000);
    hud_ui::update(in);
    hud_ui::ack_alerts();
    hud_ui::trigger_boot();
    const uint32_t shot = 2000 + static_cast<uint32_t>(p * 1550.0f);
    fill_input(in, b, shot);
    hud_ui::update(in);
    hud_ui::ack_alerts();
    return sample_cluster(lv_stub_buffer());
}

bool has_exact(const lv_color_t *buf, int x0, int x1, int y0, int y1, uint16_t want)
{
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            if (buf[y * hud_canvas::kW + x].full == want) return true;
        }
    }
    return false;
}

bool all_present(const Sample &s)
{
    for (int i = 0; i < kHexCount; ++i) {
        if (!s.present[i]) return false;
    }
    return true;
}

bool none_present(const Sample &s)
{
    for (int i = 0; i < kHexCount; ++i) {
        if (s.present[i]) return false;
    }
    return true;
}

void print_sample(const char *name, const Sample &s)
{
    std::printf("\"%s\":{\"present\":[", name);
    for (int i = 0; i < kHexCount; ++i) {
        if (i) std::printf(",");
        std::printf("%d", s.present[i] ? 1 : 0);
    }
    std::printf("],\"colors\":[");
    for (int i = 0; i < kHexCount; ++i) {
        if (i) std::printf(",");
        std::printf("%u", static_cast<unsigned>(s.color[i]));
    }
    std::printf("]}");
}

} // namespace

int main()
{
    const Spec healthy{true, 1200, true, 2, true, true, 12000};
    const Spec tof_out{true, 2500, false, 1, true, true, 12000};
    const Spec degraded{false, 1200, true, 0, false, false, 12000};
    const Spec fault{true, 150, true, 0, false, false, 12000};
    const Spec clock_hidden{true, 1200, true, 0, false, false, 12500};
    const Spec clock_ok_late{true, 1200, true, 0, false, true, 12500};

    const Sample h = render(healthy);
    const Sample t = render(tof_out);
    const Sample d = render(degraded);
    const Sample f = render(fault);
    const Sample c = render(clock_hidden);
    const Sample cl = render(clock_ok_late);
    // 0.55: flank bars are already on (0.40..0.52), but every hex is still
    // below its 0.54 + i * 0.045 reveal start and inside the 0.05 fade gate.
    // A moved start would put a shifted glyph in the cluster envelope.
    const Sample be = render_boot(0.55f, healthy);
    const Sample bl = render_boot(0.90f, healthy);
    const Sample bf = render_boot(0.60f, degraded);

    const uint16_t cyan = lv_color_hex(0x00E5FF).full;
    const uint16_t amber = lv_color_hex(0xFF6A00).full;
    const uint16_t red = lv_color_hex(0xFF1A1A).full;
    const uint16_t dim_blue = lv_color_hex(0x0044AA).full;
    const uint16_t dim_cyan = lv_color_hex(0x007A99).full;

    // Healthy: five cyan letters, including A with clients and C synced.
    assert(all_present(h));
    for (int i = 0; i < kHexCount; ++i) assert(h.color[i] == cyan);

    // Out of range: only T moves to amber, so a missing range check fails.
    assert(all_present(t));
    assert(t.color[0] == cyan && t.color[1] == amber &&
           t.color[2] == cyan && t.color[3] == cyan && t.color[4] == cyan);

    // Missing IMU, zero AP clients, eyes off, clock unsynced at 12000 (lit
    // half): each letter must use its own degraded/fault tone.
    assert(all_present(d));
    assert(d.color[0] == red);
    assert(d.color[1] == cyan);
    assert(d.color[2] == dim_blue);
    assert(d.color[3] == dim_cyan);
    assert(d.color[4] == amber);

    // Proximity wins over an in-range target: T is red, not cyan.
    assert(all_present(f));
    assert(f.color[1] == red);
    assert(f.color[0] == cyan);
    assert(f.color[2] == dim_blue && f.color[3] == dim_cyan && f.color[4] == amber);

    // Clock blink: the same unsynced state is dark during 12500..12999,
    // while a valid clock at the same time stays lit (no flicker).
    assert(c.present[0] && c.present[1] && c.present[2] && c.present[3]);
    assert(!c.present[4]);
    assert(cl.present[4]);
    assert(cl.color[4] == cyan);

    // Boot reveal: no glyph (final or shifted) before the first start, all
    // five at their final positions after the last start.
    assert(none_present(be));
    assert(be.region_lit == 0);
    assert(all_present(bl));
    assert(bl.region_lit > 0);

    // Mid-reveal fault: at p = 0.60 the I hex is only 0.316 grown and shifted
    // by ~12/9 px. Its red letter must still be present at that moved centre.
    const float hu = hud_status::reveal(0, 0.60f);
    const int bx = static_cast<int>(std::lround(
        static_cast<float>(kHexX[0]) + hud_status::kRevealSlideXPx * (1.0f - hu)));
    const int by = static_cast<int>(std::lround(
        static_cast<float>(kHexY[0]) - hud_status::kRevealSlideYPx * (1.0f - hu)));
    const uint8_t bopa = static_cast<uint8_t>(std::lround(255.0f * hu));
    const uint16_t dim_red = lv_color_mix(lv_color_hex(0xFF1A1A), lv_color_black(), bopa).full;
    assert(!bf.present[0]);       // final-centre sample sees nothing at p = 0.60
    assert(bf.region_lit > 0);    // but the shifted glyph is inside the slide envelope
    assert(has_exact(lv_stub_buffer(), bx - 1, bx + 1, by - 2, by + 2, dim_red));

    // The dark clock half keeps a dim amber outline, so it cannot look missing.
    assert(c.clock_dim_ring);

    // Non-vacuous: the frames really differ in the drawn cluster.
    assert(h.color[0] != d.color[0]);
    assert(d.color[1] != f.color[1]);
    assert(h.color[2] != d.color[2]);

    std::printf("{");
    print_sample("healthy", h);
    std::printf(",");
    print_sample("tofOut", t);
    std::printf(",");
    print_sample("degraded", d);
    std::printf(",");
    print_sample("fault", f);
    std::printf(",");
    print_sample("clockHidden", c);
    std::printf(",");
    print_sample("bootEarly", be);
    std::printf(",");
    print_sample("bootLate", bl);
    std::printf("}\n");
    std::puts("status render: five I/T/A/E/C states, tones, blink and boot reveal OK");
    return 0;
}
