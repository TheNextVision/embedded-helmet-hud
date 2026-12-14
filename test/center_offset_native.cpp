/**
 * Optical centre correction: owner header range/JSON/NVS and Canvas::shift.
 */
#include "hud/hud_canvas.hpp"
#include "hud/hud_types.hpp"
#include "web/hud_center_offset.hpp"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

struct FakePrefs {
    int8_t dx = 0;
    int8_t dy = 0;
    int8_t getChar(const char *key, int8_t def) const
    {
        if (std::strcmp(key, hud_center_offset::kNvsKeyX) == 0) return dx;
        if (std::strcmp(key, hud_center_offset::kNvsKeyY) == 0) return dy;
        return def;
    }
    void putChar(const char *key, int8_t value)
    {
        if (std::strcmp(key, hud_center_offset::kNvsKeyX) == 0) dx = value;
        if (std::strcmp(key, hud_center_offset::kNvsKeyY) == 0) dy = value;
    }
};

uint16_t px(const lv_color_t *buf, int x, int y) { return buf[y * hud_canvas::kW + x].full; }

} // namespace

int main()
{
    // 1. Range, decode and JSON keys.
    assert(std::strcmp(hud_center_offset::kNvsKeyX, "hudcdx") == 0);
    assert(std::strcmp(hud_center_offset::kNvsKeyY, "hudcdy") == 0);
    assert(hud_center_offset::clamp_x(40) == 20);
    assert(hud_center_offset::clamp_x(-40) == -20);
    assert(hud_center_offset::clamp_y(13) == 12);
    assert(hud_center_offset::clamp_y(-13) == -12);
    int out = 99;
    assert(hud_center_offset::decode_x(-20, out) && out == -20);
    assert(!hud_center_offset::decode_x(21, out));
    assert(hud_center_offset::decode_y(-12, out) && out == -12);
    assert(!hud_center_offset::decode_y(-13, out));

    FakePrefs prefs;
    hud_ui::HudSettings cfg{};
    cfg.center_dx = 40;   // out of range: stored clamped
    cfg.center_dy = -12;
    hud_center_offset::save(prefs, cfg);
    assert(prefs.dx == 20 && prefs.dy == -12);
    hud_ui::HudSettings back{};
    hud_center_offset::load(prefs, back);
    assert(back.center_dx == 20 && back.center_dy == -12);

    char field[64];
    cfg.center_dx = -7;
    cfg.center_dy = 4;
    hud_center_offset::json_field(field, sizeof(field), cfg);
    assert(std::strcmp(field, ",\"centerDx\":-7,\"centerDy\":4") == 0);

    // 2. shift(+5, 0) moves a known pixel by 5 and blacks out columns 0..4.
    static lv_color_t framebuf[hud_canvas::kW * hud_canvas::kH];
    lv_color_t *buf = framebuf;
    hud_canvas::Canvas c(buf);
    c.clear(lv_color_black());
    c.fill_rect(100, 60, 4, 4, lv_color_hex(0x00E5FF));
    const uint16_t cyan = lv_color_hex(0x00E5FF).full;
    assert(px(buf, 100, 60) == cyan);
    c.shift(5, 0);
    assert(px(buf, 105, 60) == cyan);
    assert(px(buf, 100, 60) == 0);
    for (int y = 0; y < hud_canvas::kH; ++y) {
        for (int x = 0; x < 5; ++x) assert(px(buf, x, y) == 0);
    }

    // 3. Negative and vertical shifts, and offset 0 is byte-identical.
    c.clear(lv_color_black());
    c.fill_rect(100, 60, 4, 4, lv_color_hex(0xFF1A1A));
    const uint16_t red = lv_color_hex(0xFF1A1A).full;
    c.shift(-3, -2);
    assert(px(buf, 97, 58) == red);
    assert(px(buf, 103, 62) == 0);
    assert(px(buf, hud_canvas::kW - 1, hud_canvas::kH - 1) == 0);

    lv_color_t before[hud_canvas::kW * hud_canvas::kH];
    std::memcpy(before, buf, sizeof(before));
    c.shift(0, 0);
    assert(std::memcmp(before, buf, sizeof(before)) == 0);

    // 4. Large shift clears the frame instead of wrapping.
    c.shift(hud_canvas::kW + 1, 0);
    for (int i = 0; i < hud_canvas::kW * hud_canvas::kH; ++i) assert(buf[i].full == 0);

    std::puts("center offset: range, NVS, JSON and Canvas::shift OK");
    return 0;
}
