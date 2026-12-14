/**
 * WP8: stabilised readout rules and the 90 ms digit roll.
 */
#include "hud/hud_canvas.hpp"
#include "hud/hud_readout.hpp"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

lv_color_t g_buf[hud_canvas::kW * hud_canvas::kH];
uint16_t g_snap[hud_canvas::kW * hud_canvas::kH];

bool same_region(const uint16_t *a, const uint16_t *b, int x0, int y0, int x1, int y1)
{
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const int i = y * hud_canvas::kW + x;
            if (a[i] != b[i]) return false;
        }
    }
    return true;
}

} // namespace

int main()
{
    using namespace hud_readout;

    // A jittering ToF sample: 3-6 mm wobble holds, an 8 mm jump updates at
    // once, and the 250 ms window follows a slow change.
    const int raw_tof[16] = {1000, 1003, 1006, 1009, 1006, 1003, 1001, 1004,
                             1007, 1002, 1003, 1010, 1010, 990, 990, 990};
    const int expect_tof[16] = {1000, 1000, 1000, 1004, 1004, 1004, 1004, 1004,
                                1004, 1004, 1004, 1004, 1004, 1002, 999, 996};
    Readout tof;
    for (int i = 0; i < 16; ++i) {
        step_tof(tof, raw_tof[i], true, static_cast<uint32_t>(i * 25), 0.025f);
        assert(tof.disp == expect_tof[i]);
    }
    assert(tof.change_ms == 375U);

    // WP8 trend tint: +1 while the value grows, -1 while it shrinks, and 0
    // when the 400 ms window expires. These feed the cyan/amber ToF colours.
    Readout grow;
    step_tof(grow, 1000, true, 0, 0.025f);
    step_tof(grow, 1010, true, 10, 0.025f);
    assert(grow.disp == 1003 && grow.prev_disp == 1000);
    assert(trend(grow, 10) == 1);
    assert(trend(grow, 409) == 1);
    assert(trend(grow, 410) == 0);
    Readout shrink;
    step_tof(shrink, 1000, true, 0, 0.025f);
    step_tof(shrink, 990, true, 10, 0.025f);
    assert(shrink.disp == 997 && shrink.prev_disp == 1000);
    assert(trend(shrink, 10) == -1);
    assert(trend(shrink, 409) == -1);
    assert(trend(shrink, 410) == 0);

    // G-load: 0.05 g steps. 1.02 g stays at 1.00, 1.03 g moves to 1.05.
    const float raw_g[10] = {1.00f, 1.02f, 1.03f, 1.07f, 1.08f,
                             1.12f, 1.099f, 1.024f, 1.025f, 1.026f};
    const int expect_g[10] = {100, 100, 105, 105, 110, 110, 110, 100, 105, 105};
    const char *expect_g1[10] = {"1.0", "1.0", "1.1", "1.1", "1.1",
                                 "1.1", "1.1", "1.0", "1.1", "1.1"};
    const char *expect_g2[10] = {"1.00", "1.00", "1.05", "1.05", "1.10",
                                 "1.10", "1.10", "1.00", "1.05", "1.05"};
    Readout g;
    for (int i = 0; i < 10; ++i) {
        step_g(g, raw_g[i], static_cast<uint32_t>(i * 25));
        assert(g.disp == expect_g[i]);
        char g1[8];
        char g2[8];
        format_g1(g1, sizeof(g1), g.disp);
        format_g2(g2, sizeof(g2), g.disp);
        assert(std::strcmp(g1, expect_g1[i]) == 0);
        assert(std::strcmp(g2, expect_g2[i]) == 0);
    }

    // Heading: whole degrees, with the 359 -> 0 wrap.
    const float raw_hdg[7] = {42.4f, 42.6f, 43.0f, 43.4f, 359.6f, 0.3f, 0.6f};
    const int expect_hdg[7] = {42, 43, 43, 43, 0, 0, 1};
    Readout hdg;
    for (int i = 0; i < 7; ++i) {
        step_heading(hdg, raw_hdg[i], static_cast<uint32_t>(i * 25));
        assert(hdg.disp == expect_hdg[i]);
    }

    // The roll is settled at progress 1 (byte-identical to plain big text),
    // and visibly mid-flight at 0.5.
    hud_canvas::Canvas c(g_buf);
    const lv_color_t cyan = lv_color_hex(0x00E5FF);
    c.clear(lv_color_black());
    c.set_aa(false);
    c.draw_text_big(20, 20, "13", cyan);
    std::memcpy(g_snap, g_buf, sizeof(g_snap));
    c.clear(lv_color_black());
    c.draw_text_big_roll(20, 20, "13", "12", 1.0f, cyan);
    assert(std::memcmp(g_snap, g_buf, sizeof(g_snap)) == 0);
    c.clear(lv_color_black());
    c.draw_text_big_roll(20, 20, "13", "12", 0.5f, cyan);
    assert(std::memcmp(g_snap, g_buf, sizeof(g_snap)) != 0);

    // A length change still rolls: 999 -> 1000 at half time differs from the
    // settled frame, and progress 1 equals plain big text.
    c.clear(lv_color_black());
    c.draw_text_big(20, 20, "1000", cyan);
    std::memcpy(g_snap, g_buf, sizeof(g_snap));
    c.clear(lv_color_black());
    c.draw_text_big_roll(20, 20, "1000", "999", 0.5f, cyan);
    assert(std::memcmp(g_snap, g_buf, sizeof(g_snap)) != 0);
    c.clear(lv_color_black());
    c.draw_text_big_roll(20, 20, "1000", "999", 1.0f, cyan);
    assert(std::memcmp(g_snap, g_buf, sizeof(g_snap)) == 0);

    // A rolling readout consumes one damage element, so the next text stays on
    // the same element as after a plain big readout.
    c.clear(lv_color_black());
    c.set_damage(2320, true, 1.0f, 0);
    c.draw_text_big_roll(20, 60, "13", "12", 0.5f, cyan);
    c.draw_text(150, 100, "OK", cyan);
    std::memcpy(g_snap, g_buf, sizeof(g_snap));
    c.clear(lv_color_black());
    c.set_damage(2320, true, 1.0f, 0);
    c.draw_text_big(20, 60, "13", cyan);
    c.draw_text(150, 100, "OK", cyan);
    assert(same_region(g_snap, reinterpret_cast<const uint16_t *>(g_buf), 140, 92, 170, 112));
    c.clear_damage();

    // One JSON line for the Lab fixture comparison in labparity.test.mjs.
    std::printf("{\"tof\":[");
    for (int i = 0; i < 16; ++i) std::printf("%s%d", i ? "," : "", expect_tof[i]);
    std::printf("],\"g\":[");
    for (int i = 0; i < 10; ++i) std::printf("%s%d", i ? "," : "", expect_g[i]);
    std::printf("],\"g1\":[");
    for (int i = 0; i < 10; ++i) std::printf("%s\"%s\"", i ? "," : "", expect_g1[i]);
    std::printf("],\"g2\":[");
    for (int i = 0; i < 10; ++i) std::printf("%s\"%s\"", i ? "," : "", expect_g2[i]);
    std::printf("],\"hdg\":[");
    for (int i = 0; i < 7; ++i) std::printf("%s%d", i ? "," : "", expect_hdg[i]);
    std::printf("],\"trend\":{\"grow\":[%d,%d,%d],\"shrink\":[%d,%d,%d]}}\n",
                trend(grow, 10), trend(grow, 409), trend(grow, 410),
                trend(shrink, 10), trend(shrink, 409), trend(shrink, 410));
    std::puts("readout: ToF hold/jump/window, G step, heading wrap and digit roll OK");
    return 0;
}
