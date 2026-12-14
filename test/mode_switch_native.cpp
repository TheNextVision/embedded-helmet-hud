/**
 * 1350 ms pure real-HUD Avengers mode-switch transition (left-to-right):
 *   - Phase 1 (0..460 ms): outgoing real HUD detaches into 2 parallax depth
 *     layers (flanks+periphery whipping first, center pulling back) with 3D
 *     cylindrical warp, dual-window horizontal smear, vertical bloom, and
 *     chromatic split.
 *   - Phase 2 (460..515 ms): mid-swipe 3D tick-ruler ribs + holographic ribbons
 *     across visor crossover.
 *   - Phase 3 (515..1350 ms): incoming real HUD rushes in from the left in 3
 *     staggered real AnimFx depth layers (center -> flanks -> periphery) with
 *     pure real-HUD assembly (zero fake post-swipe geometry).
 * The backlight must not move and a switch during boot/OTA must not start.
 */
#include "hud/hud_canvas.hpp"
#include "hud/hud_types.hpp"
#include "hud/hud_ui.hpp"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

hud_ui::HudInput make_input(uint32_t now_ms)
{
    hud_ui::HudInput in{};
    in.now_ms = now_ms;
    in.distance_mm = 1200;
    in.distance_in_range = true;
    in.g_force = 1.0f;
    in.imu_available = true;
    in.clock_valid = true;
    in.clock_hour = 12;
    in.clock_min = 34;
    return in;
}

void select_mode(hud_ui::HudMode mode)
{
    hud_ui::HudSettings s = hud_ui::settings();
    s.mode = mode;
    hud_ui::set_settings(s);
}

uint16_t px_at(int x, int y)
{
    const lv_color_t *buf = lv_stub_buffer();
    assert(buf != nullptr);
    return buf[y * hud_canvas::kW + x].full;
}

int frame_lit()
{
    const lv_color_t *buf = lv_stub_buffer();
    int lit = 0;
    for (int i = 0; i < hud_canvas::kW * hud_canvas::kH; ++i) {
        if (buf[i].full != 0) ++lit;
    }
    return lit;
}

int row_lit(int y)
{
    const lv_color_t *buf = lv_stub_buffer();
    int lit = 0;
    for (int x = 0; x < hud_canvas::kW; ++x) {
        if (buf[y * hud_canvas::kW + x].full != 0) ++lit;
    }
    return lit;
}

void frame_energy(uint64_t &red, uint64_t &green, uint64_t &blue)
{
    const lv_color_t *buf = lv_stub_buffer();
    red = green = blue = 0;
    for (int i = 0; i < hud_canvas::kW * hud_canvas::kH; ++i) {
        const uint16_t v = buf[i].full;
        red += (v >> 11) & 0x1FU;
        green += (v >> 5) & 0x3FU;
        blue += v & 0x1FU;
    }
}

uint32_t frame_hash()
{
    const lv_color_t *buf = lv_stub_buffer();
    uint32_t hash = 2166136261U;
    for (int i = 0; i < hud_canvas::kW * hud_canvas::kH; ++i) {
        hash = (hash ^ buf[i].full) * 16777619U;
    }
    return hash;
}

// Verify blur_horiz_inplace() + cyl_project_from(): identity, rightward 3D
// cylinder warp, vertical bloom, chromatic ghost, white flash, max blending,
// and fade(0).
void check_cyl_project_transform()
{
    static lv_color_t src[hud_canvas::kW * hud_canvas::kH];
    static lv_color_t work[hud_canvas::kW * hud_canvas::kH];
    static lv_color_t dst[hud_canvas::kW * hud_canvas::kH];
    hud_canvas::Canvas c(dst);
    for (int i = 0; i < hud_canvas::kW * hud_canvas::kH; ++i) {
        src[i] = lv_color_black();
        dst[i] = lv_color_black();
    }
    src[67 * hud_canvas::kW + 120] = lv_color_hex(0x00E5FF);
    src[20 * hud_canvas::kW + 40] = lv_color_hex(0xFFFFFF);

    // Identity copy at rest.
    c.cyl_project_from(src, 0.0f, 0.0f, 0, lv_color_hex(0xFF1A1A), 255, 0, 0, false);
    assert(dst[67 * hud_canvas::kW + 120].full == src[67 * hud_canvas::kW + 120].full);
    assert(dst[67 * hud_canvas::kW + 119].full == 0);

    // In-place horizontal smear + rightward cylinder warp + vertical bloom + red ghost.
    std::memcpy(work, src, sizeof(src));
    hud_canvas::Canvas cw(work);
    cw.blur_horiz_inplace(20, 1);
    c.cyl_project_from(work, 0.35f, 1.0f, 8, lv_color_hex(0xFF1A1A), 255, 0, 128, false);
    assert(dst[67 * hud_canvas::kW + 120].full == 0);
    int lit_right = 0;
    uint32_t red_sum = 0;
    for (int x = 130; x < 210; ++x) {
        const uint16_t v = dst[67 * hud_canvas::kW + x].full;
        if (v != 0) {
            ++lit_right;
            red_sum += (v >> 11) & 0x1FU;
        }
    }
    assert(lit_right > 12);
    assert(red_sum > 0);
    // Vertical bloom lights row 66/68 above/below the smeared row 67 streak.
    int bloom_lit = 0;
    for (int x = 130; x < 210; ++x) {
        if (dst[66 * hud_canvas::kW + x].full != 0) ++bloom_lit;
    }
    assert(bloom_lit > 8);

    // White flash boost on unshifted source pixel.
    c.cyl_project_from(src, 0.0f, 0.0f, 0, lv_color_hex(0xFF1A1A), 255, 255, 0, false);
    assert(dst[67 * hud_canvas::kW + 120].full == 0xFFFF);

    // Opacity fade without blur.
    c.cyl_project_from(src, 0.0f, 0.0f, 0, lv_color_hex(0xFF1A1A), 128, 0, 0, false);
    assert(dst[67 * hud_canvas::kW + 120].full != 0);
    assert(dst[67 * hud_canvas::kW + 120].full != src[67 * hud_canvas::kW + 120].full);

    // Max-blend preserves existing pixels and skips opa == 0.
    c.clear(lv_color_black());
    dst[10 * hud_canvas::kW + 10] = lv_color_hex(0x00FF00);
    c.cyl_project_from(src, 0.0f, 0.0f, 0, lv_color_hex(0xFF1A1A), 0, 0, 0, true);
    assert(dst[67 * hud_canvas::kW + 120].full == 0);
    assert(dst[10 * hud_canvas::kW + 10].full != 0);
    c.cyl_project_from(src, 0.0f, 0.0f, 0, lv_color_hex(0xFF1A1A), 128, 0, 0, true);
    assert(dst[67 * hud_canvas::kW + 120].full != 0);
    assert(dst[10 * hud_canvas::kW + 10].full != 0);

    c.fade(0);
    assert(dst[67 * hud_canvas::kW + 120].full == 0);
}

void ref_blur_horiz(lv_color_t *buf, int blur_len, int trail_dir)
{
    if (blur_len <= 0) return;
    const int core_len = blur_len / 3;
    const uint32_t div_core = 1U + static_cast<uint32_t>(core_len / 5);
    const uint32_t div_trail = 1U + static_cast<uint32_t>(blur_len / 3);
    uint16_t hrow[hud_canvas::kW];
    for (int y = 0; y < hud_canvas::kH; ++y) {
        lv_color_t *row = &buf[y * hud_canvas::kW];
        int cw0 = (trail_dir >= 0) ? 0 : -core_len;
        int cw1 = cw0 + core_len;
        int tw0 = (trail_dir >= 0) ? 0 : -blur_len;
        int tw1 = tw0 + blur_len;
        for (int x = 0; x < hud_canvas::kW; ++x) {
            uint32_t c_r = 0, c_g = 0, c_b = 0;
            uint32_t t_r = 0, t_g = 0, t_b = 0;
            for (int sx = (cw0 < 0 ? 0 : cw0); sx <= (cw1 >= hud_canvas::kW ? hud_canvas::kW - 1 : cw1); ++sx) {
                const uint16_t sv = row[sx].full;
                c_r += (sv >> 11) & 0x1FU;
                c_g += (sv >> 5) & 0x3FU;
                c_b += sv & 0x1FU;
            }
            for (int sx = (tw0 < 0 ? 0 : tw0); sx <= (tw1 >= hud_canvas::kW ? hud_canvas::kW - 1 : tw1); ++sx) {
                const uint16_t sv = row[sx].full;
                t_r += (sv >> 11) & 0x1FU;
                t_g += (sv >> 5) & 0x3FU;
                t_b += sv & 0x1FU;
            }
            uint16_t cr = static_cast<uint16_t>(c_r / div_core);
            uint16_t cg = static_cast<uint16_t>(c_g / div_core);
            uint16_t cb = static_cast<uint16_t>(c_b / div_core);
            if (cr > 31U) cr = 31U;
            if (cg > 63U) cg = 63U;
            if (cb > 31U) cb = 31U;
            uint16_t tr = static_cast<uint16_t>(((t_r / div_trail) * 200U) / 255U);
            uint16_t tg = static_cast<uint16_t>(((t_g / div_trail) * 200U) / 255U);
            uint16_t tb = static_cast<uint16_t>(((t_b / div_trail) * 200U) / 255U);
            if (tr > 31U) tr = 31U;
            if (tg > 63U) tg = 63U;
            if (tb > 31U) tb = 31U;
            hrow[x] = static_cast<uint16_t>(((cr > tr ? cr : tr) << 11) |
                                            ((cg > tg ? cg : tg) << 5) |
                                            (cb > tb ? cb : tb));
            ++cw0; ++cw1; ++tw0; ++tw1;
        }
        for (int x = 0; x < hud_canvas::kW; ++x) row[x].full = hrow[x];
    }
}

void ref_cyl_project(lv_color_t *buf, const lv_color_t *src, float yaw_rad, float bend,
                     int chroma_off, lv_color_t tint_col, uint8_t opa,
                     uint8_t white_flash_opa, uint8_t vbloom_opa, bool max_blend)
{
    if (opa == 0 && !max_blend) {
        std::memset(buf, 0, sizeof(lv_color_t) * hud_canvas::kW * hud_canvas::kH);
        return;
    }
    if (opa == 0 && max_blend) return;
    if (bend < 0.0f) bend = 0.0f;
    if (bend > 1.0f) bend = 1.0f;
    if (!max_blend && std::fabs(yaw_rad) < 0.0005f && bend < 0.0005f &&
        chroma_off == 0 && opa == 255 && white_flash_opa == 0 && vbloom_opa == 0) {
        std::memcpy(buf, src, sizeof(lv_color_t) * hud_canvas::kW * hud_canvas::kH);
        return;
    }
    int16_t col_sx[hud_canvas::kW];
    uint16_t col_yinv_fp[hud_canvas::kW];
    uint8_t col_opa[hud_canvas::kW];
    for (int x = 0; x < hud_canvas::kW; ++x) {
        const float s = static_cast<float>(x - 120) / 148.0f;
        const float phi = bend * hud_canvas::Canvas::cyl_asin_poly(s) + (1.0f - bend) * s;
        const float src_alpha = phi - yaw_rad;
        if (src_alpha < -1.25f || src_alpha > 1.25f) {
            col_sx[x] = -1;
            col_yinv_fp[x] = 256U;
            col_opa[x] = 0U;
        } else {
            const int sx = 120 + static_cast<int>(std::lround(148.0f * src_alpha));
            col_sx[x] = (sx >= 0 && sx < hud_canvas::kW) ? static_cast<int16_t>(sx) : static_cast<int16_t>(-1);
            float c_a = hud_canvas::Canvas::cyl_cos_poly(src_alpha);
            if (c_a < 0.0f) c_a = 0.0f;
            if (c_a > 1.0f) c_a = 1.0f;
            const float inv_y = 1.0f + 0.34f * bend * (1.0f - c_a);
            col_yinv_fp[x] = static_cast<uint16_t>(std::lround(inv_y * 256.0f));
            const float fade_f = 1.0f - 0.45f * bend * (1.0f - c_a);
            const int edge_opa = static_cast<int>(std::lround(fade_f * 255.0f));
            const int clamped = edge_opa < 0 ? 0 : (edge_opa > 255 ? 255 : edge_opa);
            col_opa[x] = static_cast<uint8_t>((static_cast<uint32_t>(opa) * static_cast<uint32_t>(clamped)) / 255U);
        }
    }
    const uint16_t tint_r = (tint_col.full >> 11) & 0x1FU;
    const uint16_t tint_g = (tint_col.full >> 5) & 0x3FU;
    const uint16_t tint_b = tint_col.full & 0x1FU;
    for (int y = 0; y < hud_canvas::kH; ++y) {
        const int dy = y - 67;
        const int dy_round = dy >= 0 ? 128 : -128;
        for (int x = 0; x < hud_canvas::kW; ++x) {
            const int16_t sx = col_sx[x];
            uint16_t r = 0, g = 0, b = 0;
            if (sx >= 0) {
                const int sy = 67 + (dy * static_cast<int>(col_yinv_fp[x]) + dy_round) / 256;
                if (sy >= 0 && sy < hud_canvas::kH) {
                    const uint16_t sv = src[sy * hud_canvas::kW + sx].full;
                    r = (sv >> 11) & 0x1FU;
                    g = (sv >> 5) & 0x3FU;
                    b = sv & 0x1FU;
                    if (vbloom_opa > 0) {
                        if (sy > 0) {
                            const uint16_t uv = src[(sy - 1) * hud_canvas::kW + sx].full;
                            if (uv != 0U) {
                                const uint16_t ur = static_cast<uint16_t>((((uv >> 11) & 0x1FU) * vbloom_opa) / 255U);
                                const uint16_t ug = static_cast<uint16_t>((((uv >> 5) & 0x3FU) * vbloom_opa) / 255U);
                                const uint16_t ub = static_cast<uint16_t>(((uv & 0x1FU) * vbloom_opa) / 255U);
                                if (ur > r) r = ur;
                                if (ug > g) g = ug;
                                if (ub > b) b = ub;
                            }
                        }
                        if (sy + 1 < hud_canvas::kH) {
                            const uint16_t dv = src[(sy + 1) * hud_canvas::kW + sx].full;
                            if (dv != 0U) {
                                const uint16_t dr_b = static_cast<uint16_t>((((dv >> 11) & 0x1FU) * vbloom_opa) / 255U);
                                const uint16_t dg_b = static_cast<uint16_t>((((dv >> 5) & 0x3FU) * vbloom_opa) / 255U);
                                const uint16_t db_b = static_cast<uint16_t>(((dv & 0x1FU) * vbloom_opa) / 255U);
                                if (dr_b > r) r = dr_b;
                                if (dg_b > g) g = dg_b;
                                if (db_b > b) b = db_b;
                            }
                        }
                    }
                    if (chroma_off != 0) {
                        const int gsx = static_cast<int>(sx) + chroma_off;
                        if (gsx >= 0 && gsx < hud_canvas::kW) {
                            const uint16_t gv = src[sy * hud_canvas::kW + gsx].full;
                            if (gv != 0U) {
                                const uint16_t gr = (gv >> 11) & 0x1FU;
                                const uint16_t gg = (gv >> 5) & 0x3FU;
                                const uint16_t gb = gv & 0x1FU;
                                const uint16_t lum = static_cast<uint16_t>((gr + (gg >> 1) + gb) / 3U);
                                const uint16_t crc = static_cast<uint16_t>((tint_r * lum * 180U) / (31U * 255U));
                                const uint16_t cgc = static_cast<uint16_t>((tint_g * lum * 180U) / (31U * 255U));
                                const uint16_t cbc = static_cast<uint16_t>((tint_b * lum * 180U) / (31U * 255U));
                                if (crc > r) r = crc;
                                if (cgc > g) g = cgc;
                                if (cbc > b) b = cbc;
                            }
                        }
                    }
                    if (white_flash_opa > 0 && (r | g | b) != 0U) {
                        r = static_cast<uint16_t>(r + ((31U - r) * white_flash_opa) / 255U);
                        g = static_cast<uint16_t>(g + ((63U - g) * white_flash_opa) / 255U);
                        b = static_cast<uint16_t>(b + ((31U - b) * white_flash_opa) / 255U);
                    }
                    const uint8_t eff_opa = col_opa[x];
                    if (eff_opa < 255U) {
                        r = static_cast<uint16_t>((r * eff_opa) / 255U);
                        g = static_cast<uint16_t>((g * eff_opa) / 255U);
                        b = static_cast<uint16_t>((b * eff_opa) / 255U);
                    }
                }
            }
            const uint16_t v = static_cast<uint16_t>((r << 11) | (g << 5) | b);
            if (!max_blend) {
                buf[y * hud_canvas::kW + x].full = v;
            } else if (v != 0U) {
                const uint16_t dv = buf[y * hud_canvas::kW + x].full;
                const uint16_t mr = r > ((dv >> 11) & 0x1FU) ? r : ((dv >> 11) & 0x1FU);
                const uint16_t mg = g > ((dv >> 5) & 0x3FU) ? g : ((dv >> 5) & 0x3FU);
                const uint16_t mb = b > (dv & 0x1FU) ? b : (dv & 0x1FU);
                buf[y * hud_canvas::kW + x].full = static_cast<uint16_t>((mr << 11) | (mg << 5) | mb);
            }
        }
    }
}

void ref_draw_line_aa(lv_color_t *buf, float x0f, float y0f, float x1f, float y1f,
                      lv_color_t color, int width, bool max_blend)
{
    int32_t x0 = static_cast<int32_t>(std::lround(x0f * 256.0f));
    int32_t y0 = static_cast<int32_t>(std::lround(y0f * 256.0f));
    int32_t x1 = static_cast<int32_t>(std::lround(x1f * 256.0f));
    int32_t y1 = static_cast<int32_t>(std::lround(y1f * 256.0f));
    const bool steep = (y1 > y0 ? y1 - y0 : y0 - y1) > (x1 > x0 ? x1 - x0 : x0 - x1);
    if (steep) { int32_t t = x0; x0 = y0; y0 = t; t = x1; x1 = y1; y1 = t; }
    if (x0 > x1) { int32_t t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
    const int32_t dx = x1 - x0;
    const int32_t dy = y1 - y0;
    if (dx == 0 && dy == 0) {
        const int px = steep ? (y0 >> 8) : (x0 >> 8);
        const int py = steep ? (x0 >> 8) : (y0 >> 8);
        if (px >= 0 && px < hud_canvas::kW && py >= 0 && py < hud_canvas::kH) buf[py * hud_canvas::kW + px] = color;
        return;
    }
    const int spans = width < 1 ? 1 : width;
    for (int w = 0; w < spans; ++w) {
        const int32_t off = (spans == 1) ? 0 : (w * 256 - (spans - 1) * 128);
        const int xa = (x0 + 255) >> 8;
        const int xb = x1 >> 8;
        for (int major = xa; major <= xb; ++major) {
            const int32_t t = (major << 8) - x0;
            const int32_t y8 = y0 + static_cast<int32_t>((static_cast<int64_t>(dy) * t) / dx) + off;
            const int minor = y8 >> 8;
            const int frac = y8 & 255;
            const int covs[2] = {255 - frac, frac};
            for (int k = 0; k < 2; ++k) {
                const int cov = covs[k];
                if (cov <= 0) continue;
                const int px = steep ? (minor + k) : major;
                const int py = steep ? major : (minor + k);
                if (px < 0 || px >= hud_canvas::kW || py < 0 || py >= hud_canvas::kH) continue;
                lv_color_t &dst = buf[py * hud_canvas::kW + px];
                const uint8_t r = static_cast<uint8_t>((static_cast<uint32_t>(color.ch.red) * cov + 127U) / 255U);
                const uint8_t g = static_cast<uint8_t>((static_cast<uint32_t>(color.ch.green) * cov + 127U) / 255U);
                const uint8_t b = static_cast<uint8_t>((static_cast<uint32_t>(color.ch.blue) * cov + 127U) / 255U);
                if (max_blend) {
                    if (r > dst.ch.red) dst.ch.red = r;
                    if (g > dst.ch.green) dst.ch.green = g;
                    if (b > dst.ch.blue) dst.ch.blue = b;
                } else {
                    dst.ch.red = r; dst.ch.green = g; dst.ch.blue = b;
                }
            }
        }
    }
}

void check_bit_exact_fast_paths()
{
    for (uint16_t c = 0; c <= 63U; ++c) {
        for (int opa = 0; opa <= 255; ++opa) {
            assert(hud_canvas::Canvas::fade_channel(c, static_cast<uint8_t>(opa)) ==
                   static_cast<uint16_t>((static_cast<uint32_t>(c) * static_cast<uint32_t>(opa)) / 255U));
            assert(hud_canvas::Canvas::aa_channel(static_cast<uint8_t>(c), opa) ==
                   static_cast<uint8_t>((static_cast<uint32_t>(c) * static_cast<uint32_t>(opa) + 127U) / 255U));
        }
    }

    static lv_color_t src[hud_canvas::kW * hud_canvas::kH];
    static lv_color_t fast_buf[hud_canvas::kW * hud_canvas::kH];
    static lv_color_t ref_buf[hud_canvas::kW * hud_canvas::kH];
    uint32_t rng = 0x12345678U;
    auto next_u32 = [&]() { rng = rng * 1664525U + 1013904223U; return rng; };
    std::memset(src, 0, sizeof(src));
    for (int y = 0; y < hud_canvas::kH; ++y) {
        if ((y % 5) == 0) continue; // keep empty rows too
        for (int k = 0; k < 18; ++k) {
            const int x = static_cast<int>(next_u32() % hud_canvas::kW);
            src[y * hud_canvas::kW + x].full = static_cast<uint16_t>(next_u32() | 1U);
        }
    }
    for (int x = 0; x < hud_canvas::kW; ++x) {
        src[67 * hud_canvas::kW + x].full = static_cast<uint16_t>(next_u32());
    }
    // Multi-segment flank bars with a wide empty middle gap.
    for (int y = 20; y < 30; ++y) {
        for (int x = 0; x < hud_canvas::kW; ++x) src[y * hud_canvas::kW + x].full = 0U;
        for (int x = 6; x <= 11; ++x) src[y * hud_canvas::kW + x].full = static_cast<uint16_t>(next_u32() | 1U);
        for (int x = 228; x <= 233; ++x) src[y * hud_canvas::kW + x].full = static_cast<uint16_t>(next_u32() | 1U);
    }
    // Tight boundary gaps near blur_len=5 (gap=4, 5, 6, 7).
    for (int x = 0; x < hud_canvas::kW; ++x) src[35 * hud_canvas::kW + x].full = 0U;
    src[35 * hud_canvas::kW + 20].full = 0xFFFFU;
    src[35 * hud_canvas::kW + 25].full = 0xAAAAU;
    src[35 * hud_canvas::kW + 32].full = 0x5555U;
    src[35 * hud_canvas::kW + 40].full = 0xF800U;

    const int blur_lens[] = {1, 2, 3, 5, 15, 19, 34, 46, 54, 58, 90};
    const int dirs[] = {-1, 1};
    for (int bl : blur_lens) {
        for (int td : dirs) {
            std::memcpy(fast_buf, src, sizeof(src));
            std::memcpy(ref_buf, src, sizeof(src));
            hud_canvas::Canvas cf(fast_buf);
            cf.blur_horiz_inplace(bl, td);
            ref_blur_horiz(ref_buf, bl, td);
            assert(std::memcmp(fast_buf, ref_buf, sizeof(src)) == 0);

            if (bl <= 64) {
                std::memcpy(fast_buf, src, sizeof(src));
                hud_canvas::Canvas cp(fast_buf);
                hud_canvas::Canvas::BlurPlan plan;
                assert(cp.blur_prepare(plan, bl, td));
                uint8_t top_ymin[hud_canvas::kW], top_ymax[hud_canvas::kW];
                uint8_t bot_ymin[hud_canvas::kW], bot_ymax[hud_canvas::kW];
                uint8_t row_act[hud_canvas::kH];
                bool top_any = false, bot_any = false;
                cp.blur_horiz_plan_rows(plan, 0, hud_canvas::kH / 2, top_ymin, top_ymax, row_act, &top_any);
                cp.blur_horiz_plan_rows(plan, hud_canvas::kH / 2, hud_canvas::kH, bot_ymin, bot_ymax, row_act, &bot_any);
                assert(std::memcmp(fast_buf, ref_buf, sizeof(src)) == 0);

                uint8_t scan_ymin[hud_canvas::kW], scan_ymax[hud_canvas::kW];
                uint8_t scan_row[hud_canvas::kH];
                const bool merged = hud_canvas::Canvas::cyl_merge_bounds(
                    top_ymin, top_ymax, top_any, bot_ymin, bot_ymax, bot_any);
                const bool scanned = hud_canvas::Canvas::cyl_scan_bounds_rows(
                    fast_buf, scan_ymin, scan_ymax, 0, hud_canvas::kH, scan_row);
                assert(merged == scanned);
                assert(std::memcmp(top_ymin, scan_ymin, hud_canvas::kW) == 0);
                assert(std::memcmp(top_ymax, scan_ymax, hud_canvas::kW) == 0);
                assert(std::memcmp(row_act, scan_row, hud_canvas::kH) == 0);
            }
        }
    }

    for (int o = 0; o <= 255; ++o) {
        const uint32_t m = hud_canvas::Canvas::opa_mul(static_cast<uint8_t>(o));
        for (uint32_t c = 0U; c <= 63U; ++c) {
            assert(((c * m) >> 16) == ((c * static_cast<uint32_t>(o)) / 255U));
        }
    }

    // Exhaustive verification of cyl_warp_col [k_lo, k_hi] and frac stepping math.
    for (int yinv = 256; yinv <= 345; yinv += 7) {
        const int y_step = yinv - 256;
        for (int sy_min = 0; sy_min < hud_canvas::kH; sy_min += 9) {
            for (int sy_max = sy_min; sy_max < hud_canvas::kH; sy_max += 9) {
                if (sy_max >= 67) {
                    const int k_lo = (sy_min <= 67) ? 0 : (((sy_min - 67) * 256 - 128 + yinv - 1) / yinv);
                    int k_hi = ((sy_max - 67) * 256 + 127) / yinv;
                    if (k_hi > 67) k_hi = 67;
                    int acc = 128 + k_lo * yinv;
                    int sy_cur = 67 + (acc >> 8);
                    int frac = acc & 255;
                    for (int k = 0; k <= 67; ++k) {
                        const int sy_exact = 67 + ((128 + k * yinv) >> 8);
                        const bool in_ref = (sy_exact >= sy_min && sy_exact <= sy_max);
                        const bool in_fast = (k >= k_lo && k <= k_hi);
                        assert(in_ref == in_fast);
                        if (in_fast) {
                            assert(sy_cur == sy_exact);
                            frac += y_step;
                            ++sy_cur;
                            if (frac >= 256) { frac -= 256; ++sy_cur; }
                        }
                    }
                }
                if (sy_min <= 66) {
                    int k_lo = 0;
                    if (sy_max < 66) {
                        k_lo = ((67 - sy_max) * 256 - 128 + yinv - 1) / yinv - 1;
                        if (k_lo < 0) k_lo = 0;
                    }
                    const int kp1_hi = ((67 - sy_min) * 256 + 127) / yinv;
                    int k_hi = kp1_hi - 1;
                    if (k_hi > 66) k_hi = 66;
                    int acc = 128 + (k_lo + 1) * yinv;
                    int sy_cur = 67 - (acc >> 8);
                    int frac = acc & 255;
                    for (int k = 0; k <= 66; ++k) {
                        const int sy_exact = 67 - ((128 + (k + 1) * yinv) >> 8);
                        const bool in_ref = (sy_exact >= sy_min && sy_exact <= sy_max);
                        const bool in_fast = (k >= k_lo && k <= k_hi);
                        assert(in_ref == in_fast);
                        if (in_fast) {
                            assert(sy_cur == sy_exact);
                            frac += y_step;
                            --sy_cur;
                            if (frac >= 256) { frac -= 256; --sy_cur; }
                        }
                    }
                }
            }
        }
    }

    const float yaws[] = {0.0f, 0.35f, -0.75f, 1.55f};
    const float bends[] = {0.0f, 0.5f, 1.0f};
    const int chromas[] = {0, 8, -6};
    const uint8_t opas[] = {128U, 255U};
    const uint8_t flashes[] = {0U, 150U};
    const uint8_t vblooms[] = {0U, 140U};
    const lv_color_t tint = lv_color_hex(0x00E5FF);
    for (float yaw : yaws) {
        for (float bend : bends) {
            for (int chr : chromas) {
                for (uint8_t opa : opas) {
                    for (uint8_t fl : flashes) {
                        for (uint8_t vb : vblooms) {
                            for (int mb = 0; mb < 2; ++mb) {
                                const bool max_b = (mb != 0);
                                std::memset(fast_buf, max_b ? 0x13 : 0x5A, sizeof(fast_buf));
                                std::memset(ref_buf, max_b ? 0x13 : 0x5A, sizeof(ref_buf));
                                hud_canvas::Canvas cf(fast_buf);
                                cf.cyl_project_from(src, yaw, bend, chr, tint, opa, fl, vb, max_b);
                                ref_cyl_project(ref_buf, src, yaw, bend, chr, tint, opa, fl, vb, max_b);
                                assert(std::memcmp(fast_buf, ref_buf, sizeof(fast_buf)) == 0);

                                if (vb == 0U && chr == 0 && fl == 0U) {
                                    std::memset(fast_buf, max_b ? 0x13 : 0x5A, sizeof(fast_buf));
                                    if (!max_b) std::memset(fast_buf, 0, sizeof(fast_buf));
                                    hud_canvas::Canvas cw(fast_buf);
                                    hud_canvas::Canvas::CylPlan plan;
                                    const bool need_work = cw.cyl_prepare(
                                        plan, src, yaw, bend, chr, tint, opa, fl, vb, max_b, false, true);
                                    if (need_work) {
                                        if (plan.is_flat) cw.cyl_flat_rows(plan, 0, hud_canvas::kH);
                                        else cw.cyl_warp_cols(plan, plan.x_lo, plan.x_hi + 1);
                                    }
                                    assert(std::memcmp(fast_buf, ref_buf, sizeof(fast_buf)) == 0);
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    const float segs[][4] = {
        {10.2f, 20.4f, 120.7f, 55.1f},
        {120.7f, 55.1f, 10.2f, 20.4f},
        {30.3f, 100.8f, 190.1f, 12.2f},
        {50.0f, 5.5f, 65.2f, 130.9f},
        {-10.5f, 10.0f, 250.5f, 120.0f},
        {40.0f, -5.0f, 42.0f, 140.0f},
        {12.0f, 44.3f, 198.0f, 44.3f},
        {80.7f, 10.0f, 80.7f, 118.0f},
    };
    const lv_color_t lcol = lv_color_hex(0x00E5FF);
    for (const auto &s : segs) {
        for (int w = 1; w <= 3; ++w) {
            for (int mb = 0; mb < 2; ++mb) {
                std::memset(fast_buf, 0x05, sizeof(fast_buf));
                std::memset(ref_buf, 0x05, sizeof(ref_buf));
                hud_canvas::Canvas cf(fast_buf);
                cf.draw_line_aa(s[0], s[1], s[2], s[3], lcol, w, mb != 0);
                ref_draw_line_aa(ref_buf, s[0], s[1], s[2], s[3], lcol, w, mb != 0);
                assert(std::memcmp(fast_buf, ref_buf, sizeof(fast_buf)) == 0);
            }
        }
    }
    for (int w = 1; w <= 3; ++w) {
        for (int mb = 0; mb < 2; ++mb) {
            std::memset(fast_buf, 0x05, sizeof(fast_buf));
            std::memset(ref_buf, 0x05, sizeof(ref_buf));
            hud_canvas::Canvas cf(fast_buf);
            cf.draw_line_aa(15, 67, 210, 67, lcol, w, mb != 0);
            ref_draw_line_aa(ref_buf, 15.0f, 67.0f, 210.0f, 67.0f, lcol, w, mb != 0);
            assert(std::memcmp(fast_buf, ref_buf, sizeof(fast_buf)) == 0);

            std::memset(fast_buf, 0x05, sizeof(fast_buf));
            std::memset(ref_buf, 0x05, sizeof(ref_buf));
            hud_canvas::Canvas cfv(fast_buf);
            cfv.draw_line_aa(92, 12, 92, 120, lcol, w, mb != 0);
            ref_draw_line_aa(ref_buf, 92.0f, 12.0f, 92.0f, 120.0f, lcol, w, mb != 0);
            assert(std::memcmp(fast_buf, ref_buf, sizeof(fast_buf)) == 0);
        }
    }

    // Verify Canvas::shift memmove optimization matches exact pixel coordinates.
    const int shifts[][2] = {{0, 0}, {5, 0}, {-7, 0}, {0, 4}, {0, -6}, {6, 5}, {-8, -4}, {240, 0}, {0, -135}};
    for (const auto &sh : shifts) {
        std::memcpy(fast_buf, src, sizeof(src));
        hud_canvas::Canvas cs(fast_buf);
        cs.shift(sh[0], sh[1]);
        for (int y = 0; y < hud_canvas::kH; ++y) {
            for (int x = 0; x < hud_canvas::kW; ++x) {
                const int sx = x - sh[0];
                const int sy = y - sh[1];
                const uint16_t exp = (sx >= 0 && sx < hud_canvas::kW && sy >= 0 && sy < hud_canvas::kH)
                    ? src[sy * hud_canvas::kW + sx].full
                    : 0U;
                assert(fast_buf[y * hud_canvas::kW + x].full == exp);
            }
        }
    }
}

bool region_lit(const lv_color_t *buf, int x0, int y0, int x1, int y1)
{
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            if (buf[y * hud_canvas::kW + x].full != 0U) return true;
        }
    }
    return false;
}

void check_zero_pop_in()
{
    static lv_color_t f_pre[hud_canvas::kW * hud_canvas::kH];
    static lv_color_t f_post[hud_canvas::kW * hud_canvas::kH];

    hud_ui::RfSnapshot rf{};
    rf.count = 3;
    std::snprintf(rf.entries[0].ssid, sizeof(rf.entries[0].ssid), "STARK");
    rf.entries[0].rssi = -42;
    rf.entries[0].channel = 6;
    std::snprintf(rf.entries[1].ssid, sizeof(rf.entries[1].ssid), "LAB");
    rf.entries[1].rssi = -64;
    rf.entries[1].channel = 1;
    std::snprintf(rf.entries[2].ssid, sizeof(rf.entries[2].ssid), "EXT");
    rf.entries[2].rssi = -78;
    rf.entries[2].channel = 11;
    for (int ch = 0; ch < 12; ++ch) rf.ch_energy[ch] = static_cast<uint8_t>(4 + (ch % 7));
    rf.top_rssi = -42;
    rf.scan_seq = 1;

    for (uint8_t m = 0; m < static_cast<uint8_t>(hud_ui::HudMode::Count); ++m) {
        const hud_ui::HudMode next = static_cast<hud_ui::HudMode>(m);
        const hud_ui::HudMode prev = static_cast<hud_ui::HudMode>((m + 1U) % static_cast<uint8_t>(hud_ui::HudMode::Count));

        hud_ui::init();
        select_mode(prev);
        hud_ui::reset_proximity_state();
        hud_ui::HudInput in = make_input(30000U);
        in.rf = &rf;
        hud_ui::update(in);

        select_mode(next);
        assert(hud_ui::mode_transition_active());

        // Frame just before kSettleU (el=1295 -> u=0.9592 < 0.96).
        hud_ui::HudInput in_pre = make_input(31295U);
        in_pre.rf = &rf;
        hud_ui::update(in_pre);
        assert(hud_ui::mode_transition_active());
        std::memcpy(f_pre, lv_stub_buffer(), sizeof(f_pre));

        // Frame right at kSettleU (el=1296 -> u=0.9600 >= 0.96).
        hud_ui::HudInput in_post = make_input(31296U);
        in_post.rf = &rf;
        hud_ui::update(in_post);
        std::memcpy(f_post, lv_stub_buffer(), sizeof(f_post));

        // No static element should pop into place across the 1 ms settle boundary.
        int new_only = 0;
        int min_x = hud_canvas::kW, max_x = -1, min_y = hud_canvas::kH, max_y = -1;
        for (int y = 0; y < hud_canvas::kH; ++y) {
            for (int x = 0; x < hud_canvas::kW; ++x) {
                const int i = y * hud_canvas::kW + x;
                if (f_post[i].full != 0U && f_pre[i].full == 0U) {
                    ++new_only;
                    if (x < min_x) min_x = x;
                    if (x > max_x) max_x = x;
                    if (y < min_y) min_y = y;
                    if (y > max_y) max_y = y;
                }
            }
        }
        const int max_rot = (next == hud_ui::HudMode::SuitCore3D || next == hud_ui::HudMode::Mark3 || next == hud_ui::HudMode::Mark42) ? 40 : 12;
        if (new_only > max_rot) {
            std::fprintf(stderr, "POP-IN mode=%u new_only=%d bbox=(%d,%d)-(%d,%d)\n",
                         static_cast<unsigned>(m), new_only, min_x, min_y, max_x, max_y);
        }
        // Only tiny 1 ms angular tick deltas are permitted on continuously rotating modes.
        assert(new_only <= max_rot);

        if (next == hud_ui::HudMode::Mark46) {
            // All 5 status hexes (I, T, A, E, C) must already be lit before settle.
            assert(region_lit(f_pre, 26, 102, 66, 128));
        } else if (next == hud_ui::HudMode::Combat) {
            assert(region_lit(f_pre, 4, 3, 70, 20));
            assert(region_lit(f_pre, 190, 124, 236, 132));
        } else if (next == hud_ui::HudMode::Flight) {
            // Pitch degree labels (+/-10) must already be lit before settle.
            assert(region_lit(f_pre, 65, 25, 175, 110));
        } else if (next == hud_ui::HudMode::Radar) {
            // Corner text, spectrum bars, waterfall, and CH 1-12 must already be lit before settle.
            assert(region_lit(f_pre, 4, 3, 60, 18));
            assert(region_lit(f_pre, 76, 116, 158, 130));
            assert(region_lit(f_pre, 4, 84, 63, 131));
        } else if (next == hud_ui::HudMode::SuitCore3D) {
            assert(region_lit(f_pre, 124, 24, 227, 67));
            assert(region_lit(f_pre, 126, 70, 220, 105));
        } else if (next == hud_ui::HudMode::Stealth) {
            assert(region_lit(f_pre, 8, 4, 232, 12));
            assert(region_lit(f_pre, 8, 124, 232, 131));
        } else if (next == hud_ui::HudMode::Mark2) {
            assert(region_lit(f_pre, 4, 3, 60, 20));
            assert(region_lit(f_pre, 4, 124, 236, 132));
        } else if (next == hud_ui::HudMode::Mark3) {
            assert(region_lit(f_pre, 8, 10, 20, 22));
            assert(region_lit(f_pre, 14, 42, 60, 60));
            assert(region_lit(f_pre, 190, 42, 227, 60));
        } else if (next == hud_ui::HudMode::Mark42) {
            assert(region_lit(f_pre, 4, 3, 42, 10));
            assert(region_lit(f_pre, 14, 42, 46, 84));
            assert(region_lit(f_pre, 194, 42, 234, 84));
        }
    }
}

} // namespace

int main()
{
    check_bit_exact_fast_paths();
    check_cyl_project_transform();
    check_zero_pop_in();

    hud_ui::init();
    select_mode(hud_ui::HudMode::Mark46);
    hud_ui::reset_proximity_state();

    hud_ui::update(make_input(10000));
    assert(!hud_ui::mode_transition_active());
    // Mark 46 title 'M' lights (4,3); the Combat 'C' does not.
    assert(px_at(4, 3) != 0);
    const uint8_t bl_before = hud_ui::effective_backlight();
    const uint32_t old_steady_hash = frame_hash();

    // Switch to Combat: 1350 ms pure real-HUD multi-depth transition.
    select_mode(hud_ui::HudMode::Combat);
    assert(hud_ui::mode_transition_active());
    assert(hud_ui::effective_backlight() == bl_before);

    // +100 ms (u=0.074): Mark 46 cyan outer+center whipping right on cylinder.
    hud_ui::update(make_input(10100));
    assert(hud_ui::mode_transition_active());
    assert(hud_ui::effective_backlight() == bl_before);
    assert(frame_lit() > 250);
    uint64_t r = 0, g = 0, b = 0;
    frame_energy(r, g, b);
    assert(b > r);
    const uint32_t mid_hash = frame_hash();
    assert(mid_hash != old_steady_hash);

    // +485 ms (u=0.359): mid-swipe left-to-right optical ribbons start in outgoing cyan before cross-fading.
    hud_ui::update(make_input(10485));
    assert(hud_ui::mode_transition_active());
    assert(frame_lit() > 400);
    assert(row_lit(67) > 60);
    frame_energy(r, g, b);
    assert(b > r);
    assert(hud_ui::effective_backlight() == bl_before);

    // +595 ms (u=0.441): incoming Combat center rushing in blurred red with prev blue ribbons.
    hud_ui::update(make_input(10595));
    assert(hud_ui::mode_transition_active());
    assert(frame_lit() > 300);
    frame_energy(r, g, b);
    assert(r > 2000U);
    assert(b > 2000U);
    assert(hud_ui::effective_backlight() == bl_before);

    // +785 ms (u=0.581): Combat center locking + real Combat flanks whipping in.
    hud_ui::update(make_input(10785));
    assert(hud_ui::mode_transition_active());
    assert(frame_lit() > 600);
    frame_energy(r, g, b);
    assert(r > b);
    assert(hud_ui::effective_backlight() == bl_before);

    // +1055 ms (u=0.781): all 3 real Combat layers online & counting up (no fake post-swipe geometry).
    hud_ui::update(make_input(11055));
    assert(hud_ui::mode_transition_active());
    assert(frame_lit() > 1000);
    assert(px_at(22, 67) == 0 && px_at(18, 122) == 0);
    frame_energy(r, g, b);
    assert(r > b);
    assert(hud_ui::effective_backlight() == bl_before);

    // +1370 ms: the transition is over and Combat remains settled.
    hud_ui::update(make_input(11370));
    assert(!hud_ui::mode_transition_active());
    assert(px_at(5, 3) != 0);
    assert(hud_ui::effective_backlight() == bl_before);
    const uint32_t new_steady_hash = frame_hash();
    assert(new_steady_hash != mid_hash);

    // A switch during the boot cascade must not start a transition.
    hud_ui::trigger_boot();
    select_mode(hud_ui::HudMode::Mark3);
    assert(!hud_ui::mode_transition_active());
    hud_ui::update(make_input(12000));
    assert(!hud_ui::mode_transition_active());
    select_mode(hud_ui::HudMode::Mark46);
    assert(!hud_ui::mode_transition_active());
    hud_ui::update(make_input(12100));
    assert(!hud_ui::mode_transition_active());

    // OTA is the other busy path: a mode request is persisted, but it must not
    // start a transition on top of the transfer.
    hud_ui::init();
    select_mode(hud_ui::HudMode::Mark46);
    hud_ui::update(make_input(20000));
    hud_ui::HudInput ota = make_input(20100);
    ota.ota_busy = true;
    hud_ui::update(ota);
    select_mode(hud_ui::HudMode::Combat);
    assert(!hud_ui::mode_transition_active());

    // Exhaustively verify reciprocal table division matches integer division
    // across all cylindrical projection numerators and yinv values.
    for (int yinv = 256; yinv <= 344; ++yinv) {
        for (int num = 0; num <= 18000; ++num) {
            assert(hud_canvas::Canvas::cyl_div_yinv(num, yinv) == (num / yinv));
        }
    }

    std::puts("mode switch: pure real-HUD 3-layer cylinder whip & staggered assembly");
    return 0;
}
