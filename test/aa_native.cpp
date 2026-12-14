/**
 * WP6: anti-aliased strokes (coverage, max-blend halo) and the aaLines owner.
 */
#include "hud/hud_canvas.hpp"
#include "hud/hud_types.hpp"
#include "web/hud_aa_lines.hpp"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

lv_color_t g_buf[hud_canvas::kW * hud_canvas::kH];
uint16_t snap_a[hud_canvas::kW * hud_canvas::kH];
uint16_t snap_b[hud_canvas::kW * hud_canvas::kH];
uint16_t snap_c[hud_canvas::kW * hud_canvas::kH];
uint16_t snap_d[hud_canvas::kW * hud_canvas::kH];

uint16_t px(int x, int y) { return g_buf[y * hud_canvas::kW + x].full; }

struct Bounds {
    int x0;
    int y0;
    int x1;
    int y1;
};

Bounds lit_bounds()
{
    Bounds b{hud_canvas::kW, hud_canvas::kH, -1, -1};
    for (int y = 0; y < hud_canvas::kH; ++y) {
        for (int x = 0; x < hud_canvas::kW; ++x) {
            if (g_buf[y * hud_canvas::kW + x].full == 0) continue;
            if (x < b.x0) b.x0 = x;
            if (x > b.x1) b.x1 = x;
            if (y < b.y0) b.y0 = y;
            if (y > b.y1) b.y1 = y;
        }
    }
    return b;
}

bool within_halo(const Bounds &in, const Bounds &ref)
{
    // The documented halo is one 3-px span, so the stroke may reach at most
    // one pixel past the crisp line on each side.
    return in.x0 >= ref.x0 - 1 && in.x1 <= ref.x1 + 1 &&
           in.y0 >= ref.y0 - 1 && in.y1 <= ref.y1 + 1;
}

bool same_region(const uint16_t *a, const uint16_t *b,
                 int x0, int y0, int x1, int y1)
{
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const int i = y * hud_canvas::kW + x;
            if (a[i] != b[i]) return false;
        }
    }
    return true;
}

bool region_lit(const uint16_t *a, int x0, int y0, int x1, int y1)
{
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            if (a[y * hud_canvas::kW + x] != 0) return true;
        }
    }
    return false;
}

struct FakePrefs {
    uint8_t aa = 1;
    uint8_t getUChar(const char *key, uint8_t def) const
    {
        return std::strcmp(key, hud_aa_lines::kNvsKey) == 0 ? aa : def;
    }
    void putUChar(const char *key, uint8_t value)
    {
        if (std::strcmp(key, hud_aa_lines::kNvsKey) == 0) aa = value;
    }
};

} // namespace

int main()
{
    // 1. Owner: NVS key, JSON key, decode, load/save.
    assert(std::strcmp(hud_aa_lines::kNvsKey, "hudaa") == 0);
    assert(std::strcmp(hud_aa_lines::kJsonKey, "aaLines") == 0);
    bool on = false;
    assert(hud_aa_lines::decode(1, on) && on);
    assert(hud_aa_lines::decode(0, on) && !on);
    assert(!hud_aa_lines::decode(2, on));
    char field[24];
    hud_aa_lines::json_field(field, sizeof(field), false);
    assert(std::strcmp(field, ",\"aaLines\":false") == 0);
    FakePrefs prefs;
    hud_ui::HudSettings cfg{};
    cfg.aa_lines = false;
    hud_aa_lines::save(prefs, cfg);
    assert(prefs.aa == 0);
    hud_ui::HudSettings back{};
    hud_aa_lines::load(prefs, back);
    assert(!back.aa_lines);

    // 2. Coverage weights: 127/255 of a channel.
    assert(hud_canvas::Canvas::aa_channel(229, 127) == 114);
    assert(hud_canvas::Canvas::aa_channel(229, 255) == 229);
    assert(hud_canvas::Canvas::aa_channel(229, 0) == 0);

    hud_canvas::Canvas c(g_buf);
    const lv_color_t cyan = lv_color_hex(0x00E5FF);
    const lv_color_t red_d = lv_color_hex(0x550000);

    // 3. AA off reproduces the crisp line; AA on changes it.
    c.clear(lv_color_black());
    c.set_aa(false);
    c.draw_line_glow(10, 20, 40, 30, cyan, red_d, false);
    uint16_t crisp[hud_canvas::kW * hud_canvas::kH];
    std::memcpy(crisp, g_buf, sizeof(crisp));
    c.clear(lv_color_black());
    c.set_aa(true);
    c.draw_line_glow(10, 20, 40, 30, cyan, red_d, false);
    bool differs = false;
    for (int i = 0; i < hud_canvas::kW * hud_canvas::kH; ++i) {
        if (g_buf[i].full != crisp[i]) differs = true;
    }
    assert(differs);

    // 4. A shallow AA line puts two pixels per column with complementary
    //    coverage: their green channels add up to the full 0xE5.
    int lit = 0, gsum = 0;
    for (int y = 0; y < hud_canvas::kH; ++y) {
        if (px(11, y) != 0) {
            ++lit;
            gsum += g_buf[y * hud_canvas::kW + 11].ch.green;
        }
    }
    assert(lit == 2);
    // The stub stores 6-bit green, so compare against the stored channel value.
    assert(std::abs(gsum - cyan.ch.green) <= 2);
    for (int x = 10; x <= 40; ++x) {
        int col = 0;
        for (int y = 0; y < hud_canvas::kH; ++y) {
            if (px(x, y) != 0) ++col;
        }
        assert(col <= 2);   // two coverage pixels per column at most
    }

    // 5. Halo max-blend never darkens a brighter pixel.
    c.clear(lv_color_black());
    c.set_aa(true);
    lv_color_t white = lv_color_white();
    c.set_px(25, 25, white);
    c.draw_line_aa(10.0f, 25.0f, 40.0f, 25.0f, red_d, 3, true);
    assert(px(25, 25) == white.full);

    // 6. A steep line puts two complementary coverage pixels per row.
    c.clear(lv_color_black());
    c.set_aa(true);
    c.draw_line_glow(30, 10, 38, 40, cyan, red_d, false);
    int steep_rows = 0;
    for (int y = 12; y < 38; ++y) {
        int lit_row = 0, g = 0;
        for (int x = 0; x < hud_canvas::kW; ++x) {
            if (px(x, y) != 0) { ++lit_row; g += g_buf[y * hud_canvas::kW + x].ch.green; }
        }
        if (lit_row == 2 && std::abs(g - cyan.ch.green) <= 2) ++steep_rows;
    }
    assert(steep_rows >= 20);

    // 7. A vertical line is one fully covered pixel per row.
    c.clear(lv_color_black());
    c.draw_line_aa(25, 10, 25, 40, cyan);
    for (int y = 10; y <= 40; ++y) {
        assert(px(25, y) != 0);
        assert(g_buf[y * hud_canvas::kW + 25].ch.green == cyan.ch.green);
    }

    // 8. width = 2 draws two parallel spans.
    c.clear(lv_color_black());
    c.draw_line_aa(30, 10, 38, 40, cyan, 2);
    int two_cols = 0;
    for (int y = 12; y < 38; ++y) {
        int cols = 0;
        for (int x = 0; x < hud_canvas::kW; ++x) {
            if (px(x, y) != 0) ++cols;
        }
        if (cols >= 2) ++two_cols;
    }
    assert(two_cols >= 15);

    // 9. Text and rects stay crisp: AA must not touch them.
    c.clear(lv_color_black());
    c.set_aa(false);
    c.draw_text(10, 10, "ABC", cyan);
    c.draw_rect(30, 10, 20, 8, cyan);
    uint16_t text_crisp[hud_canvas::kW * hud_canvas::kH];
    std::memcpy(text_crisp, g_buf, sizeof(text_crisp));
    c.clear(lv_color_black());
    c.set_aa(true);
    c.draw_text(10, 10, "ABC", cyan);
    c.draw_rect(30, 10, 20, 8, cyan);
    assert(std::memcmp(text_crisp, g_buf, sizeof(text_crisp)) == 0);

    // 10. draw_line_smooth with AA off is byte-identical to the crisp path.
    c.clear_damage();
    c.clear(lv_color_black());
    c.set_aa(false);
    c.draw_line_smooth(10, 20, 40, 30, cyan);
    std::memcpy(snap_a, g_buf, sizeof(snap_a));
    c.clear(lv_color_black());
    c.draw_line(10, 20, 40, 30, cyan, false);
    assert(std::memcmp(snap_a, g_buf, sizeof(snap_a)) == 0);

    // 11. Same under damage: AA off consumes one element exactly like
    //     draw_line and leaves the following text on the same element.
    c.clear(lv_color_black());
    c.set_damage(2320, true, 1.0f, 0);
    c.set_aa(false);
    c.draw_line_smooth(20, 40, 90, 60, cyan);
    c.draw_text(150, 100, "OK", cyan);
    std::memcpy(snap_b, g_buf, sizeof(snap_b));
    c.clear(lv_color_black());
    c.set_damage(2320, true, 1.0f, 0);
    c.draw_line(20, 40, 90, 60, cyan, false);
    c.draw_text(150, 100, "OK", cyan);
    assert(std::memcmp(snap_b, g_buf, sizeof(snap_b)) == 0);
    c.clear_damage();

    // 12. AA on: intermediate-coverage pixels along the stroke, a fully
    //     covered last endpoint, and never more than two pixels per column.
    c.clear(lv_color_black());
    c.set_aa(true);
    c.draw_line_smooth(10, 20, 40, 30, cyan);
    assert(px(40, 30) == cyan.full);
    int partial = 0;
    for (int x = 11; x < 40; ++x) {
        for (int y = 18; y <= 33; ++y) {
            const uint8_t g = g_buf[y * hud_canvas::kW + x].ch.green;
            if (g > 0 && g < cyan.ch.green) ++partial;
        }
    }
    assert(partial >= 20);
    for (int x = 11; x <= 40; ++x) {
        int lit_col = 0;
        for (int y = 0; y < hud_canvas::kH; ++y) {
            if (px(x, y) != 0) ++lit_col;
        }
        assert(lit_col <= 2);
    }
    assert(std::memcmp(snap_a, g_buf, sizeof(snap_a)) != 0);

    // 13. The stroke and its documented 3-px halo stay inside the crisp
    //     line's bounding box plus 3 px, for shallow and steep lines, and a
    //     clip box keeps every write inside it.
    c.clear(lv_color_black());
    c.set_aa(false);
    c.draw_line(10, 20, 40, 30, cyan, false);
    const Bounds crisp_shallow = lit_bounds();
    assert(crisp_shallow.x0 == 10 && crisp_shallow.x1 == 40 &&
           crisp_shallow.y0 == 20 && crisp_shallow.y1 == 30);
    c.clear(lv_color_black());
    c.set_aa(true);
    c.draw_line_smooth(10, 20, 40, 30, cyan);
    const Bounds core_shallow = lit_bounds();
    assert(within_halo(core_shallow, crisp_shallow));
    c.clear(lv_color_black());
    c.draw_line_aa(10.0f, 20.0f, 40.0f, 30.0f, red_d, 3, true);
    const Bounds halo_shallow = lit_bounds();
    assert(within_halo(halo_shallow, crisp_shallow));
    assert(halo_shallow.y0 < crisp_shallow.y0 && halo_shallow.y1 > crisp_shallow.y1);

    c.clear(lv_color_black());
    c.set_aa(false);
    c.draw_line(30, 10, 38, 40, cyan, false);
    const Bounds crisp_steep = lit_bounds();
    c.clear(lv_color_black());
    c.set_aa(true);
    c.draw_line_aa(30.0f, 10.0f, 38.0f, 40.0f, red_d, 3, true);
    const Bounds halo_steep = lit_bounds();
    assert(within_halo(halo_steep, crisp_steep));
    assert(halo_steep.x0 < crisp_steep.x0 && halo_steep.x1 > crisp_steep.x1);

    c.clear(lv_color_black());
    c.set_aa(true);
    c.set_clip(60, 40, 20, 20);
    c.draw_line_smooth(50, 30, 100, 70, cyan);
    for (int y = 0; y < hud_canvas::kH; ++y) {
        for (int x = 0; x < hud_canvas::kW; ++x) {
            if (x < 60 || x >= 80 || y < 40 || y >= 60) assert(px(x, y) == 0);
        }
    }
    c.clear_clip();

    // 14. Flight reticle (4 segments) + marker A + pitch rungs (4 segments) +
    //     marker B: crisp and AA hand the same 4/8 elements to the markers, in
    //     the same order, so the damage stream can not shift.
    const int fcx = 120, fcy = 67;
    auto draw_flight_sequence = [&](bool aa) {
        c.clear(lv_color_black());
        c.set_damage(2320, true, 1.0f, 0);
        c.set_aa(aa);
        c.draw_line_smooth(fcx - 8, fcy, fcx - 3, fcy, cyan);
        c.draw_line_smooth(fcx - 3, fcy, fcx, fcy + 3, cyan);
        c.draw_line_smooth(fcx, fcy + 3, fcx + 3, fcy, cyan);
        c.draw_line_smooth(fcx + 3, fcy, fcx + 8, fcy, cyan);
        c.draw_text(150, 100, "OK", cyan);
        c.draw_line_smooth(86, 66, 106, 68, cyan);
        c.draw_line_smooth(106, 68, 106, 71, cyan);
        c.draw_line_smooth(134, 68, 154, 66, cyan);
        c.draw_line_smooth(154, 66, 154, 63, cyan);
        c.draw_text(200, 100, "AB", cyan);
    };
    draw_flight_sequence(false);
    std::memcpy(snap_b, g_buf, sizeof(snap_b));
    assert(region_lit(snap_b, 140, 92, 170, 112));
    assert(region_lit(snap_b, 190, 92, 220, 112));

    draw_flight_sequence(true);
    std::memcpy(snap_c, g_buf, sizeof(snap_c));
    assert(std::memcmp(snap_b, snap_c, sizeof(snap_b)) != 0);
    assert(same_region(snap_b, snap_c, 140, 92, 170, 112));
    assert(same_region(snap_b, snap_c, 190, 92, 220, 112));

    c.clear(lv_color_black());
    c.set_damage(2320, true, 1.0f, 0);
    c.draw_text(150, 100, "OK", cyan);
    c.draw_text(200, 100, "AB", cyan);
    std::memcpy(snap_d, g_buf, sizeof(snap_d));
    assert(region_lit(snap_d, 140, 92, 170, 112));
    assert(region_lit(snap_d, 190, 92, 220, 112));
    assert(!same_region(snap_b, snap_d, 140, 92, 170, 112));
    assert(!same_region(snap_b, snap_d, 190, 92, 220, 112));
    c.clear_damage();

    // 15. A dropped element is consumed once and the stroke is skipped, just
    //     like the crisp path; the following text still gets element 1.
    c.clear(lv_color_black());
    c.set_damage(1000, true, 1.0f, 0);
    c.set_aa(true);
    c.draw_line_smooth(20, 40, 90, 60, cyan);
    c.draw_text(150, 100, "OK", cyan);
    for (int y = 20; y <= 75; ++y) {
        for (int x = 10; x <= 100; ++x) assert(px(x, y) == 0);
    }
    std::memcpy(snap_a, g_buf, sizeof(snap_a));
    assert(region_lit(snap_a, 140, 92, 170, 112));
    c.clear(lv_color_black());
    c.set_damage(1000, true, 1.0f, 0);
    c.set_aa(false);
    c.draw_line_smooth(20, 40, 90, 60, cyan);
    c.draw_text(150, 100, "OK", cyan);
    assert(std::memcmp(snap_a, g_buf, sizeof(snap_a)) == 0);
    c.clear_damage();

    // 16. 5x7 readout font: 7 rows, 6 px advance, gap column stays black.
    c.clear_damage();
    c.clear(lv_color_black());
    c.set_aa(true);
    c.draw_text_big(10, 10, "8M", cyan);
    for (int y = 10; y < 17; ++y) {
        bool lit = false;
        for (int x = 10; x <= 20; ++x) {
            if (px(x, y) != 0) lit = true;
        }
        assert(lit);
    }
    assert(px(15, 10) == 0 && px(15, 16) == 0);
    assert(px(16, 10) != 0);
    c.clear(lv_color_black());
    c.draw_text_big(120, 60, "%", cyan, hud_canvas::TextAlign::Center);
    assert(px(120, 63) != 0);

    // 17. Big text consumes one damage element, like any other primitive.
    c.clear(lv_color_black());
    c.set_damage(2320, true, 1.0f, 0);
    c.set_aa(true);
    c.draw_text_big(20, 60, "123", cyan);
    c.draw_text(150, 100, "OK", cyan);
    std::memcpy(snap_a, g_buf, sizeof(snap_a));
    assert(region_lit(snap_a, 10, 50, 60, 70));
    c.clear(lv_color_black());
    c.set_damage(2320, true, 1.0f, 0);
    c.draw_line(20, 60, 30, 60, cyan, false);
    c.draw_text(150, 100, "OK", cyan);
    assert(same_region(snap_a, reinterpret_cast<const uint16_t *>(g_buf), 140, 92, 170, 112));
    c.clear_damage();

    std::puts("aa: coverage, smooth fallback, halos, damage parity, 5x7 font and owner keys OK");
    return 0;
}
