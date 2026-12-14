/**
 * @file hud_canvas.hpp
 * Pure C++11 RGB565 software renderer for the 240x135 Iron Man HUD canvas.
 *
 * Uses lv_color_t natively so LV_COLOR_16_SWAP=0 + TFT_eSPI setSwapBytes(true)
 * and the SDL2 PC simulator produce identical colors without any platform code.
 */
#pragma once

#include <lvgl.h>
#include <cmath>
#include <cstdint>
#include <cstring>

#include "hud_profile.hpp"

#if defined(ARDUINO) && defined(MASK_BOARD_ESP32S3)
#include <esp_attr.h>
#define HUD_IRAM
#define HUD_DRAM DRAM_ATTR
#define HUD_NOINLINE __attribute__((noinline))
#define HUD_LIKELY(x) __builtin_expect(!!(x), 1)
#define HUD_UNLIKELY(x) __builtin_expect(!!(x), 0)
#elif defined(__GNUC__)
#define HUD_IRAM
#define HUD_DRAM
#define HUD_NOINLINE __attribute__((noinline))
#define HUD_LIKELY(x) __builtin_expect(!!(x), 1)
#define HUD_UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
#define HUD_IRAM
#define HUD_DRAM
#define HUD_NOINLINE
#define HUD_LIKELY(x) (x)
#define HUD_UNLIKELY(x) (x)
#endif

namespace hud_canvas {

constexpr int kW = 240;
constexpr int kH = 135;
constexpr float kPi = 3.14159265358979323846f;

enum class TextAlign : uint8_t {
    Left = 0,
    Center = 1,
    Right = 2,
};

class Canvas {
public:
    explicit Canvas(lv_color_t *buf) : buf_(buf) {}

    // Same render style (AA, AA width, halos, damage state) as `style`, drawing
    // into another buffer. The mode-switch spin renders the new face this way
    // so it matches the steady frame instead of falling back to non-AA strokes.
    Canvas(const Canvas &style, lv_color_t *buf) : Canvas(style) { buf_ = buf; }

    lv_color_t *data() { return buf_; }
    const lv_color_t *data() const { return buf_; }

    void set_clip(int x, int y, int w, int h)
    {
        clip_x0_ = x < 0 ? 0 : x;
        clip_y0_ = y < 0 ? 0 : y;
        clip_x1_ = (x + w) > kW ? kW : (x + w);
        clip_y1_ = (y + h) > kH ? kH : (y + h);
    }

    void clear_clip()
    {
        clip_x0_ = 0;
        clip_y0_ = 0;
        clip_x1_ = kW;
        clip_y1_ = kH;
    }

    void set_damage(uint32_t now_ms, bool heavy, float scale, uint8_t style = 0)
    {
        dmg_active_ = (scale > 0.05f);
        dmg_in_prim_ = false;
        dmg_heavy_ = heavy;
        dmg_now_ms_ = now_ms;
        dmg_elem_ = 0;
        dmg_scale_ = scale;
        dmg_style_ = style;
    }

    void clear_damage()
    {
        dmg_active_ = false;
        dmg_in_prim_ = false;
    }

    void clear(lv_color_t color)
    {
        const int n = kW * kH;
        if (color.full == 0U) {
            std::memset(buf_, 0, sizeof(lv_color_t) * static_cast<size_t>(n));
            return;
        }
        for (int i = 0; i < n; ++i) {
            buf_[i] = color;
        }
    }

    inline void set_px(int x, int y, lv_color_t color)
    {
        if (x < clip_x0_ || x >= clip_x1_ || y < clip_y0_ || y >= clip_y1_) return;
        buf_[y * kW + x] = color;
    }

    // Additive-max write so glow halos never darken existing brighter pixels.
    inline void set_px_max(int x, int y, lv_color_t color)
    {
        if (x < clip_x0_ || x >= clip_x1_ || y < clip_y0_ || y >= clip_y1_) return;
        lv_color_t &dst = buf_[y * kW + x];
        if (color.ch.red > dst.ch.red) dst.ch.red = color.ch.red;
        if (color.ch.green > dst.ch.green) dst.ch.green = color.ch.green;
        if (color.ch.blue > dst.ch.blue) dst.ch.blue = color.ch.blue;
    }

    void fill_rect(int x, int y, int w, int h, lv_color_t color, uint8_t opa = 255)
    {
        if (w <= 0 || h <= 0) return;
        const int x0 = x < clip_x0_ ? clip_x0_ : x;
        const int y0 = y < clip_y0_ ? clip_y0_ : y;
        const int x1 = (x + w) > clip_x1_ ? clip_x1_ : (x + w);
        const int y1 = (y + h) > clip_y1_ ? clip_y1_ : (y + h);
        if (x0 >= x1 || y0 >= y1) return;
        if (opa >= 255U) {
            for (int py = y0; py < y1; ++py) {
                lv_color_t *row = &buf_[py * kW];
                for (int px = x0; px < x1; ++px) {
                    row[px] = color;
                }
            }
            return;
        }
        if (color.full == 0U) {
            for (int py = y0; py < y1; ++py) {
                lv_color_t *row = &buf_[py * kW];
                for (int px = x0; px < x1; ++px) {
                    if (row[px].full == 0U) continue;
                    row[px] = lv_color_mix(color, row[px], opa);
                }
            }
            return;
        }
        for (int py = y0; py < y1; ++py) {
            lv_color_t *row = &buf_[py * kW];
            for (int px = x0; px < x1; ++px) {
                row[px] = lv_color_mix(color, row[px], opa);
            }
        }
    }

    void draw_rect(int x, int y, int w, int h, lv_color_t color)
    {
        if (w <= 0 || h <= 0) return;
        if (dmg_active_ && !dmg_in_prim_) {
            const DmgElem e = next_dmg_elem();
            if (e.drop) return;
            x += e.jx;
            y += e.jy;
            color = dmg_tint(color, e.fault);
        }
        draw_hline(x, x + w - 1, y, color);
        draw_hline(x, x + w - 1, y + h - 1, color);
        draw_vline(x, y, y + h - 1, color);
        draw_vline(x + w - 1, y, y + h - 1, color);
    }

    void draw_hline(int x0, int x1, int y, lv_color_t color)
    {
        if (y < clip_y0_ || y >= clip_y1_) return;
        if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
        if (x1 < clip_x0_ || x0 >= clip_x1_) return;
        if (x0 < clip_x0_) x0 = clip_x0_;
        if (x1 >= clip_x1_) x1 = clip_x1_ - 1;
        lv_color_t *row = &buf_[y * kW];
        for (int x = x0; x <= x1; ++x) row[x] = color;
    }

    void draw_vline(int x, int y0, int y1, lv_color_t color)
    {
        if (x < clip_x0_ || x >= clip_x1_) return;
        if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
        if (y1 < clip_y0_ || y0 >= clip_y1_) return;
        if (y0 < clip_y0_) y0 = clip_y0_;
        if (y1 >= clip_y1_) y1 = clip_y1_ - 1;
        for (int y = y0; y <= y1; ++y) buf_[y * kW + x] = color;
    }

    static inline void plot_max_packed(lv_color_t *dst, uint16_t packed,
                                       uint32_t r, uint32_t g, uint32_t b)
    {
        const uint16_t dv = dst->full;
        if (HUD_LIKELY(dv == 0U)) {
            dst->full = packed;
        } else {
            const uint32_t dr = (dv >> 11) & 0x1FU;
            const uint32_t dg = (dv >> 5) & 0x3FU;
            const uint32_t db = dv & 0x1FU;
            const uint32_t mr = r > dr ? r : dr;
            const uint32_t mg = g > dg ? g : dg;
            const uint32_t mb = b > db ? b : db;
            dst->full = static_cast<uint16_t>((mr << 11) | (mg << 5) | mb);
        }
    }

    HUD_IRAM void draw_hline_max(int x0, int x1, int y, lv_color_t color)
    {
        if (y < clip_y0_ || y >= clip_y1_ || color.full == 0U) return;
        if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
        if (x1 < clip_x0_ || x0 >= clip_x1_) return;
        if (x0 < clip_x0_) x0 = clip_x0_;
        if (x1 >= clip_x1_) x1 = clip_x1_ - 1;
        lv_color_t *row = &buf_[y * kW];
        const uint16_t cf = color.full;
        const uint32_t cr = color.ch.red;
        const uint32_t cg = color.ch.green;
        const uint32_t cb = color.ch.blue;
        for (int x = x0; x <= x1; ++x) {
            plot_max_packed(&row[x], cf, cr, cg, cb);
        }
    }

    void draw_vline_max(int x, int y0, int y1, lv_color_t color)
    {
        if (x < clip_x0_ || x >= clip_x1_ || color.full == 0U) return;
        if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
        if (y1 < clip_y0_ || y0 >= clip_y1_) return;
        if (y0 < clip_y0_) y0 = clip_y0_;
        if (y1 >= clip_y1_) y1 = clip_y1_ - 1;
        const uint16_t cf = color.full;
        const uint32_t cr = color.ch.red;
        const uint32_t cg = color.ch.green;
        const uint32_t cb = color.ch.blue;
        lv_color_t *dst = &buf_[y0 * kW + x];
        for (int y = y0; y <= y1; ++y, dst += kW) {
            plot_max_packed(dst, cf, cr, cg, cb);
        }
    }

    void draw_line(int x0, int y0, int x1, int y1, lv_color_t color, bool max_blend = false)
    {
        if (dmg_active_ && !dmg_in_prim_) {
            const DmgElem e = next_dmg_elem();
            if (e.drop) return;
            x0 += e.jx; y0 += e.jy;
            x1 += e.jx; y1 += e.jy;
            color = dmg_tint(color, e.fault);
        }
        const int xmin = clip_x0_;
        const int ymin = clip_y0_;
        const int xmax = clip_x1_ - 1;
        const int ymax = clip_y1_ - 1;
        if (xmin > xmax || ymin > ymax) return;

        auto outcode = [&](int x, int y) -> uint8_t {
            uint8_t c = 0;
            if (x < xmin) c |= 1U;
            else if (x > xmax) c |= 2U;
            if (y < ymin) c |= 4U;
            else if (y > ymax) c |= 8U;
            return c;
        };

        float fx0 = static_cast<float>(x0);
        float fy0 = static_cast<float>(y0);
        float fx1 = static_cast<float>(x1);
        float fy1 = static_cast<float>(y1);
        uint8_t c0 = outcode(x0, y0);
        uint8_t c1 = outcode(x1, y1);

        while (true) {
            if (!(c0 | c1)) break;
            if (c0 & c1) return;
            const uint8_t cout = c0 ? c0 : c1;
            float x = 0.0f, y = 0.0f;
            const float dx_f = fx1 - fx0;
            const float dy_f = fy1 - fy0;
            if (cout & 8U) {
                x = fx0 + dx_f * (static_cast<float>(ymax) - fy0) / (dy_f != 0.0f ? dy_f : 1.0f);
                y = static_cast<float>(ymax);
            } else if (cout & 4U) {
                x = fx0 + dx_f * (static_cast<float>(ymin) - fy0) / (dy_f != 0.0f ? dy_f : 1.0f);
                y = static_cast<float>(ymin);
            } else if (cout & 2U) {
                y = fy0 + dy_f * (static_cast<float>(xmax) - fx0) / (dx_f != 0.0f ? dx_f : 1.0f);
                x = static_cast<float>(xmax);
            } else {
                y = fy0 + dy_f * (static_cast<float>(xmin) - fx0) / (dx_f != 0.0f ? dx_f : 1.0f);
                x = static_cast<float>(xmin);
            }
            if (cout == c0) {
                fx0 = x; fy0 = y;
                c0 = outcode(static_cast<int>(std::lround(fx0)), static_cast<int>(std::lround(fy0)));
            } else {
                fx1 = x; fy1 = y;
                c1 = outcode(static_cast<int>(std::lround(fx1)), static_cast<int>(std::lround(fy1)));
            }
        }

        x0 = static_cast<int>(std::lround(fx0));
        y0 = static_cast<int>(std::lround(fy0));
        x1 = static_cast<int>(std::lround(fx1));
        y1 = static_cast<int>(std::lround(fy1));

        int dx = x1 - x0;
        int dy = y1 - y0;
        const int sx = dx >= 0 ? 1 : -1;
        const int sy = dy >= 0 ? 1 : -1;
        dx = dx >= 0 ? dx : -dx;
        dy = dy >= 0 ? dy : -dy;
        int err = dx - dy;

        for (;;) {
            if (max_blend) set_px_max(x0, y0, color);
            else set_px(x0, y0, color);
            if (x0 == x1 && y0 == y1) break;
            const int e2 = 2 * err;
            if (e2 > -dy) { err -= dy; x0 += sx; }
            if (e2 < dx)  { err += dx; y0 += sy; }
        }
    }

    // Anti-aliased strokes (WP6): Xiaolin-Wu coverage in 8.8 fixed point. The
    // major axis steps one pixel, the minor axis gets two weighted pixels.
    // Coverage is applied per channel as max(dst, colour * cov) for halos, so a
    // halo never darkens a brighter pixel and black stays transparent; the core
    // replaces the pixel.
    void set_aa(bool on) { aa_lines_ = on; }
    bool aa_enabled() const { return aa_lines_; }
    // WP16/WP17: halo breathing and profile controls. Defaults preserve the
    // existing single-width, full-halo frames.
    void set_halo_scale(float scale)
    {
        halo_scale_ = scale < 0.0f ? 0.0f : (scale > 1.0f ? 1.0f : scale);
    }
    void set_halo_enabled(bool on) { halo_enabled_ = on; }
    void set_aa_width(int width) { aa_width_ = width < 1 ? 1 : width; }

    static uint8_t scale_channel(uint8_t c, float scale)
    {
        if (scale >= 1.0f) return c;
        if (scale <= 0.0f) return 0;
        const float v = static_cast<float>(c) * scale + 0.5f;
        return static_cast<uint8_t>(v > 255.0f ? 255.0f : v);
    }

    // WP17 Day: one final LUT over every pixel; black stays black.
    void lift_day()
    {
        if ((reinterpret_cast<uintptr_t>(buf_) & 3U) == 0U) {
            uint32_t *p32 = reinterpret_cast<uint32_t *>(buf_);
            constexpr int kPairs = (kW * kH) / 2;
            for (int i = 0; i < kPairs; i += 4) {
                const uint32_t w0 = p32[i];
                const uint32_t w1 = p32[i + 1];
                const uint32_t w2 = p32[i + 2];
                const uint32_t w3 = p32[i + 3];
                if ((w0 | w1 | w2 | w3) == 0U) continue;
                for (int k = 0; k < 4; ++k) {
                    if (p32[i + k] == 0U) continue;
                    const int idx = (i + k) * 2;
                    if (buf_[idx].full != 0U) buf_[idx].full = hud_ui::day_lift_565(buf_[idx].full);
                    if (buf_[idx + 1].full != 0U) buf_[idx + 1].full = hud_ui::day_lift_565(buf_[idx + 1].full);
                }
            }
            return;
        }
        for (int i = 0; i < kW * kH; ++i) {
            if (buf_[i].full != 0) buf_[i].full = hud_ui::day_lift_565(buf_[i].full);
        }
    }

    static inline uint8_t aa_channel(uint8_t c, int cov)
    {
        const uint32_t v = static_cast<uint32_t>(c) * static_cast<uint32_t>(cov) + 127U;
        return static_cast<uint8_t>((v + 1U + (v >> 8)) >> 8);
    }

    void draw_line_aa(int x0, int y0, int x1, int y1,
                      lv_color_t color, int width = 1, bool max_blend = false)
    {
        draw_line_aa_fixed(static_cast<int32_t>(x0) << 8, static_cast<int32_t>(y0) << 8,
                           static_cast<int32_t>(x1) << 8, static_cast<int32_t>(y1) << 8,
                           color, width, max_blend);
    }

    void draw_line_aa(float x0f, float y0f, float x1f, float y1f,
                      lv_color_t color, int width = 1, bool max_blend = false)
    {
        draw_line_aa_fixed(static_cast<int32_t>(std::lround(x0f * 256.0f)),
                           static_cast<int32_t>(std::lround(y0f * 256.0f)),
                           static_cast<int32_t>(std::lround(x1f * 256.0f)),
                           static_cast<int32_t>(std::lround(y1f * 256.0f)),
                           color, width, max_blend);
    }

    // Thin line that follows the AA setting. It consumes the same single damage
    // element as draw_line(), so the damage stream stays deterministic.
    void draw_line_smooth(int x0, int y0, int x1, int y1, lv_color_t color)
    {
        if (!aa_lines_) {
            draw_line(x0, y0, x1, y1, color, false);
            return;
        }
        if (dmg_active_ && !dmg_in_prim_) {
            const DmgElem e = next_dmg_elem();
            if (e.drop) return;
            x0 += e.jx; y0 += e.jy;
            x1 += e.jx; y1 += e.jy;
            color = dmg_tint(color, e.fault);
        }
        draw_line_aa(x0, y0, x1, y1, color, aa_width_, false);
    }

    void draw_line_glow(int x0, int y0, int x1, int y1,
                        lv_color_t core, lv_color_t halo, bool glow)
    {
        bool owned_prim = false;
        if (dmg_active_ && !dmg_in_prim_) {
            const DmgElem e = next_dmg_elem();
            if (e.drop) return;
            x0 += e.jx; y0 += e.jy;
            x1 += e.jx; y1 += e.jy;
            core = dmg_tint(core, e.fault);
            dmg_in_prim_ = true;
            owned_prim = true;
        }
        if (glow && halo_enabled_) {
            const lv_color_t h = (halo_scale_ >= 1.0f) ? halo : scale_color(halo, halo_scale_);
            if (aa_lines_) {
                draw_line_aa_glow_pair(x0, y0, x1, y1, h, core, aa_width_);
                if (owned_prim) dmg_in_prim_ = false;
                return;
            }
            draw_line(x0 - 1, y0, x1 - 1, y1, h, true);
            draw_line(x0 + 1, y0, x1 + 1, y1, h, true);
            draw_line(x0, y0 - 1, x1, y1 - 1, h, true);
            draw_line(x0, y0 + 1, x1, y1 + 1, h, true);
        }
        if (aa_lines_) {
            draw_line_aa(x0, y0, x1, y1, core, aa_width_, false);
        } else {
            draw_line(x0, y0, x1, y1, core, false);
        }
        if (owned_prim) dmg_in_prim_ = false;
    }

    void draw_arc(float cx, float cy, float r, float start_rad, float end_rad,
                  lv_color_t core, lv_color_t halo, bool glow, int steps = 18)
    {
        if (steps < 2 || r <= 0.5f) return;
        bool owned_prim = false;
        if (dmg_active_ && !dmg_in_prim_) {
            const DmgElem e = next_dmg_elem();
            if (e.drop) return;
            cx += static_cast<float>(e.jx);
            cy += static_cast<float>(e.jy);
            if (e.fault) {
                const float keep = (dmg_style_ == 1U) ? 0.78f : (dmg_style_ == 0U ? 0.50f : 0.55f);
                end_rad = start_rad + (end_rad - start_rad) * keep;
                core = dmg_tint(core, true);
            }
            dmg_in_prim_ = true;
            owned_prim = true;
        }
        if (cx + r + 2.0f < static_cast<float>(clip_x0_) ||
            cx - r - 2.0f >= static_cast<float>(clip_x1_) ||
            cy + r + 2.0f < static_cast<float>(clip_y0_) ||
            cy - r - 2.0f >= static_cast<float>(clip_y1_)) {
            if (owned_prim) dmg_in_prim_ = false;
            return;
        }
        const float dx_l = std::fabs(static_cast<float>(clip_x0_) - cx);
        const float dx_r = std::fabs(static_cast<float>(clip_x1_ - 1) - cx);
        const float dy_t = std::fabs(static_cast<float>(clip_y0_) - cy);
        const float dy_b = std::fabs(static_cast<float>(clip_y1_ - 1) - cy);
        const float mx = dx_l > dx_r ? dx_l : dx_r;
        const float my = dy_t > dy_b ? dy_t : dy_b;
        if (r > 3.0f && (mx * mx + my * my) < (r - 2.5f) * (r - 2.5f)) {
            if (owned_prim) dmg_in_prim_ = false;
            return;
        }

        int actual_steps = steps;
        if (r > 60.0f && actual_steps < 44) {
            actual_steps = (actual_steps * 2 > 44) ? 44 : (actual_steps * 2);
        }
        const float span = end_rad - start_rad;
#if defined(ARDUINO) && defined(MASK_BOARD_ESP32S3)
        float s0 = 0.0f, c0 = 0.0f;
        sincosf(start_rad, &s0, &c0);
        int px0 = static_cast<int>(std::lround(cx + c0 * r));
        int py0 = static_cast<int>(std::lround(cy + s0 * r));
        for (int i = 1; i <= actual_steps; ++i) {
            const float a = start_rad + (span * static_cast<float>(i)) / static_cast<float>(actual_steps);
            float sa = 0.0f, ca = 0.0f;
            sincosf(a, &sa, &ca);
            const int px1 = static_cast<int>(std::lround(cx + ca * r));
            const int py1 = static_cast<int>(std::lround(cy + sa * r));
            draw_line_glow(px0, py0, px1, py1, core, halo, glow);
            px0 = px1;
            py0 = py1;
        }
#else
        int px0 = static_cast<int>(std::lround(cx + std::cos(start_rad) * r));
        int py0 = static_cast<int>(std::lround(cy + std::sin(start_rad) * r));
        for (int i = 1; i <= actual_steps; ++i) {
            const float a = start_rad + (span * static_cast<float>(i)) / static_cast<float>(actual_steps);
            const int px1 = static_cast<int>(std::lround(cx + std::cos(a) * r));
            const int py1 = static_cast<int>(std::lround(cy + std::sin(a) * r));
            draw_line_glow(px0, py0, px1, py1, core, halo, glow);
            px0 = px1;
            py0 = py1;
        }
#endif
        if (owned_prim) dmg_in_prim_ = false;
    }

    void draw_hex(float cx, float cy, float rx, float ry, float rot_rad,
                  lv_color_t core, lv_color_t halo, bool glow, bool hot_vertices)
    {
        int vx[6], vy[6];
        for (int i = 0; i < 6; ++i) {
            const float a = (kPi / 3.0f) * static_cast<float>(i) - kPi * 0.5f + rot_rad;
            vx[i] = static_cast<int>(std::lround(cx + std::cos(a) * rx));
            vy[i] = static_cast<int>(std::lround(cy + std::sin(a) * ry));
        }
        const bool was_in = dmg_in_prim_;
        dmg_in_prim_ = true;
        for (int i = 0; i < 6; ++i) {
            const int n = (i + 1) % 6;
            if (dmg_active_) {
                const DmgElem e = next_dmg_elem();
                if (e.drop) continue;
                const int ox = e.jx / 2;
                const int oy = e.jy / 2;
                draw_line_glow(vx[i] + ox, vy[i] + oy, vx[n] + ox, vy[n] + oy,
                               dmg_tint(core, e.fault), halo, glow);
            } else {
                draw_line_glow(vx[i], vy[i], vx[n], vy[n], core, halo, glow);
            }
        }
        dmg_in_prim_ = was_in;
        if (hot_vertices && glow) {
            const lv_color_t white = lv_color_white();
            for (int i = 0; i < 6; ++i) set_px(vx[i], vy[i], white);
        }
    }

    void draw_corner_brackets(int cx, int cy, int hw, int hh, int arm,
                              lv_color_t core, lv_color_t halo, bool glow)
    {
        const int sx[4] = {-1, 1, -1, 1};
        const int sy[4] = {-1, -1, 1, 1};
        const bool was_in = dmg_in_prim_;
        dmg_in_prim_ = true;
        for (int b = 0; b < 4; ++b) {
            int ox = 0, oy = 0;
            lv_color_t bc = core;
            if (dmg_active_) {
                const DmgElem e = next_dmg_elem();
                if (e.drop) continue;
                ox = e.jx;
                oy = e.jy;
                bc = dmg_tint(core, e.fault);
            }
            const int x0 = cx + sx[b] * hw + ox;
            const int y0 = cy + sy[b] * hh + oy;
            draw_line_glow(x0, y0, x0 - sx[b] * arm, y0, bc, halo, glow);
            draw_line_glow(x0, y0, x0, y0 - sy[b] * arm, bc, halo, glow);
        }
        dmg_in_prim_ = was_in;
    }

    void draw_text(int x, int y, const char *str, lv_color_t color,
                   TextAlign align = TextAlign::Left, int scale = 1)
    {
        if (!str || scale < 1) return;
        int len = 0;
        while (str[len] != '\0') ++len;
        if (len == 0) return;

        bool scramble = false;
        if (dmg_active_ && !dmg_in_prim_) {
            const DmgElem e = next_dmg_elem();
            if (e.drop) return;
            x += e.jx;
            y += e.jy;
            color = dmg_tint(color, e.fault);
            scramble = e.fault && dmg_style_ >= 2U;
        }

        const int char_w = 4 * scale;
        const int total_w = len * char_w - scale;
        int sx = x;
        if (align == TextAlign::Center) sx -= total_w / 2;
        else if (align == TextAlign::Right) sx -= total_w;

        const uint32_t scr_phase = dmg_now_ms_ / 90U;
        for (int i = 0; i < len; ++i) {
            char ch = str[i];
            if (scramble && ((static_cast<uint32_t>(i) + scr_phase) % 3U == 0U)) {
                ch = '-';
            }
            const uint8_t *rows = glyph_3x5(ch);
            const int gx = sx + i * char_w;
            for (int r = 0; r < 5; ++r) {
                const uint8_t bits = rows[r];
                if (!bits) continue;
                for (int c = 0; c < 3; ++c) {
                    if (bits & (1U << (2 - c))) {
                        if (scale == 1) {
                            set_px(gx + c, y + r, color);
                        } else {
                            fill_rect(gx + c * scale, y + r * scale, scale, scale, color);
                        }
                    }
                }
            }
        }
    }

    // 5 x 7 numeric font for primary readouts (WP7). 6 px advance, 7 px tall.
    // Same damage prologue as draw_text: one element per primitive.
    void draw_text_big(int x, int y, const char *str, lv_color_t color,
                       TextAlign align = TextAlign::Left)
    {
        if (!str) return;
        int len = 0;
        while (str[len] != '\0') ++len;
        if (len == 0) return;

        bool scramble = false;
        if (dmg_active_ && !dmg_in_prim_) {
            const DmgElem e = next_dmg_elem();
            if (e.drop) return;
            x += e.jx;
            y += e.jy;
            color = dmg_tint(color, e.fault);
            scramble = e.fault && dmg_style_ >= 2U;
        }

        const int char_w = 6;
        const int total_w = len * char_w - 1;
        int sx = x;
        if (align == TextAlign::Center) sx -= total_w / 2;
        else if (align == TextAlign::Right) sx -= total_w;

        const uint32_t scr_phase = dmg_now_ms_ / 90U;
        for (int i = 0; i < len; ++i) {
            char ch = str[i];
            if (scramble && ((static_cast<uint32_t>(i) + scr_phase) % 3U == 0U)) {
                ch = '-';
            }
            const Glyph5x7 *glyph = glyph_5x7(ch);
            const int gx = sx + i * char_w;
            for (int r = 0; r < 7; ++r) {
                const uint8_t bits = glyph->rows[r];
                if (!bits) continue;
                for (int c = 0; c < 5; ++c) {
                    if (bits & (1U << (4 - c))) set_px(gx + c, y + r, color);
                }
            }
        }
    }

    // Digit roll for the 5 x 7 readouts (WP8): changed glyphs slide upward out
    // of their cell while the new glyph slides up from below. One damage
    // element, same as draw_text_big().
    void draw_text_big_roll(int x, int y, const char *str, const char *prev,
                            float progress, lv_color_t color,
                            TextAlign align = TextAlign::Left)
    {
        if (!str) return;
        if (progress < 0.0f) progress = 0.0f;
        if (progress > 1.0f) progress = 1.0f;
        int len = 0;
        while (str[len] != '\0') ++len;
        if (len == 0) return;

        bool scramble = false;
        if (dmg_active_ && !dmg_in_prim_) {
            const DmgElem e = next_dmg_elem();
            if (e.drop) return;
            x += e.jx;
            y += e.jy;
            color = dmg_tint(color, e.fault);
            scramble = e.fault && dmg_style_ >= 2U;
        }

        char cur[40];
        char old[40];
        if (len > 39) len = 39;
        for (int i = 0; i < len; ++i) cur[i] = str[i];
        cur[len] = '\0';
        int prev_len = 0;
        if (prev) {
            while (prev[prev_len] != '\0' && prev_len < 39) ++prev_len;
            for (int i = 0; i < prev_len; ++i) old[i] = prev[i];
        }
        old[prev_len] = '\0';
        if (scramble) {
            const uint32_t scr_phase = dmg_now_ms_ / 90U;
            for (int i = 0; i < len; ++i) {
                if (((static_cast<uint32_t>(i) + scr_phase) % 3U) == 0U) cur[i] = '-';
            }
            for (int i = 0; i < prev_len; ++i) {
                if (((static_cast<uint32_t>(i) + scr_phase) % 3U) == 0U) old[i] = '-';
            }
        }

        const int char_w = 6;
        const int total_w = len * char_w - 1;
        int sx = x;
        if (align == TextAlign::Center) sx -= total_w / 2;
        else if (align == TextAlign::Right) sx -= total_w;

        auto blit = [&](char ch, int gx, int gy) {
            const Glyph5x7 *glyph = glyph_5x7(ch);
            for (int r = 0; r < 7; ++r) {
                const uint8_t bits = glyph->rows[r];
                if (!bits) continue;
                for (int c = 0; c < 5; ++c) {
                    if (bits & (1U << (4 - c))) set_px(gx + c, gy + r, color);
                }
            }
        };

        if (progress >= 1.0f) {
            for (int i = 0; i < len; ++i) blit(cur[i], sx + i * char_w, y);
            return;
        }

        const int save_x0 = clip_x0_;
        const int save_y0 = clip_y0_;
        const int save_x1 = clip_x1_;
        const int save_y1 = clip_y1_;
        const int old_dy = -static_cast<int>(std::lround(7.0f * progress));
        const int new_dy = static_cast<int>(std::lround(7.0f * (1.0f - progress)));
        for (int i = 0; i < len; ++i) {
            const int gx = sx + i * char_w;
            // Align old and new from the right, so 999 -> 1000 rolls the last
            // three digits and drops the new leading 1 in from below.
            const int from_right = len - 1 - i;
            const char old_ch = (from_right < prev_len) ? old[prev_len - 1 - from_right] : ' ';
            if (cur[i] == old_ch) {
                blit(cur[i], gx, y);
                continue;
            }
            set_clip(gx, y, 5, 7);
            blit(old_ch, gx, y + old_dy);
            blit(cur[i], gx, y + new_dy);
            clip_x0_ = save_x0;
            clip_y0_ = save_y0;
            clip_x1_ = save_x1;
            clip_y1_ = save_y1;
        }
    }

    // One RGB565 channel scaled by an 8-bit opacity (exact for c <= 63, opa <= 255).
    static inline uint16_t fade_channel(uint16_t c, uint8_t opa)
    {
        const uint32_t v = static_cast<uint32_t>(c) * static_cast<uint32_t>(opa);
        return static_cast<uint16_t>((v + 1U + (v >> 8)) >> 8);
    }

    static inline float cyl_asin_poly(float s)
    {
        const float s2 = s * s;
        return s * (1.0f + s2 * (0.16666667f + s2 * (0.075f + s2 * 0.04464286f)));
    }

    static inline float cyl_cos_poly(float a)
    {
        const float a2 = a * a;
        return 1.0f - a2 * (0.5f - a2 * 0.04166667f);
    }

    // In-place O(W*H) dual-window horizontal motion smear via 16-bit prefix sums,
    // 32-bit 20-bit reciprocals, and an 81-entry trail LUT (zero divisions and
    // zero 64-bit multiplies in the pixel loop).
    static inline uint32_t opa_mul(uint8_t opa)
    {
        static HUD_DRAM const uint32_t kOpaMul[256] = {
            0U,258U,515U,772U,1029U,1286U,1543U,1800U,2057U,2314U,2571U,2828U,3085U,3342U,3599U,3856U,
            4113U,4370U,4627U,4884U,5141U,5398U,5655U,5912U,6169U,6426U,6683U,6940U,7197U,7454U,7711U,7968U,
            8225U,8482U,8739U,8996U,9253U,9510U,9767U,10024U,10281U,10538U,10795U,11052U,11309U,11566U,11823U,12080U,
            12337U,12594U,12851U,13108U,13365U,13622U,13879U,14136U,14393U,14650U,14907U,15164U,15421U,15678U,15935U,16192U,
            16449U,16706U,16963U,17220U,17477U,17734U,17991U,18248U,18505U,18762U,19019U,19276U,19533U,19790U,20047U,20304U,
            20561U,20818U,21075U,21332U,21589U,21846U,22103U,22360U,22617U,22874U,23131U,23388U,23645U,23902U,24159U,24416U,
            24673U,24930U,25187U,25444U,25701U,25958U,26215U,26472U,26729U,26986U,27243U,27500U,27757U,28014U,28271U,28528U,
            28785U,29042U,29299U,29556U,29813U,30070U,30327U,30584U,30841U,31098U,31355U,31612U,31869U,32126U,32383U,32640U,
            32897U,33154U,33411U,33668U,33925U,34182U,34439U,34696U,34953U,35210U,35467U,35724U,35981U,36238U,36495U,36752U,
            37009U,37266U,37523U,37780U,38037U,38294U,38551U,38808U,39065U,39322U,39579U,39836U,40093U,40350U,40607U,40864U,
            41121U,41378U,41635U,41892U,42149U,42406U,42663U,42920U,43177U,43434U,43691U,43948U,44205U,44462U,44719U,44976U,
            45233U,45490U,45747U,46004U,46261U,46518U,46775U,47032U,47289U,47546U,47803U,48060U,48317U,48574U,48831U,49088U,
            49345U,49602U,49859U,50116U,50373U,50630U,50887U,51144U,51401U,51658U,51915U,52172U,52429U,52686U,52943U,53200U,
            53457U,53714U,53971U,54228U,54485U,54742U,54999U,55256U,55513U,55770U,56027U,56284U,56541U,56798U,57055U,57312U,
            57569U,57826U,58083U,58340U,58597U,58854U,59111U,59368U,59625U,59882U,60139U,60396U,60653U,60910U,61167U,61424U,
            61681U,61938U,62195U,62452U,62709U,62966U,63223U,63480U,63737U,63994U,64251U,64508U,64765U,65022U,65279U,65536U
        };
        return kOpaMul[opa];
    }

    static inline int fast_lroundf(float v)
    {
        return (v >= 0.0f) ? static_cast<int>(v + 0.5f) : static_cast<int>(v - 0.5f);
    }

    static inline void cyl_geom_lut(const float *&s_out, const float *&asin_out)
    {
        static float s_lut[kW];
        static float asin_lut[kW];
        static bool init = false;
        if (!init) {
            constexpr float kCylR = 148.0f;
            for (int x = 0; x < kW; ++x) {
                const float s = static_cast<float>(x - 120) / kCylR;
                s_lut[x] = s;
                asin_lut[x] = cyl_asin_poly(s);
            }
            init = true;
        }
        s_out = s_lut;
        asin_out = asin_lut;
    }

    static inline uint32_t cyl_yinv_rcp(int yinv)
    {
        static HUD_DRAM uint32_t rcp[89];
        static bool init = false;
        if (!init) {
            for (int d = 256; d <= 344; ++d) {
                rcp[d - 256] = ((1U << 24) + static_cast<uint32_t>(d) - 1U) / static_cast<uint32_t>(d);
            }
            init = true;
        }
        return rcp[yinv - 256];
    }

    static inline int cyl_div_yinv(int num, int yinv)
    {
        if (HUD_LIKELY(num >= 0 && yinv >= 256 && yinv <= 344)) {
            return static_cast<int>((static_cast<uint32_t>(num) * cyl_yinv_rcp(yinv)) >> 24);
        }
        return num / yinv;
    }

    struct BlurPlan {
        int blur_len = 0;
        int core_len = 0;
        int trail_dir = 0;
        uint32_t max_cr = 0;
        uint32_t max_cg = 0;
        uint32_t max_tr = 0;
        uint32_t max_tg = 0;
        uint8_t core_lut[63 * 5 + 1];
        uint8_t tr_lut[81 * 22 + 1];
    };

    struct CylPlan {
        const lv_color_t *src;
        uint8_t col_ymin[kW];
        uint8_t col_ymax[kW];
        uint8_t row_active[kH];
        int16_t col_sx[kW];
        int16_t col_gsx[kW];
        uint16_t col_yinv_fp[kW];
        uint8_t col_opa[kW];
        uint32_t col_eff_mul[kW];
        uint8_t vb_lut[64];
        uint8_t wf_r[32];
        uint8_t wf_g[64];
        uint16_t chr_565[32];
        int x_lo;
        int x_hi;
        int x_mid;
        uint8_t vbloom_opa;
        uint8_t white_flash_opa;
        uint8_t flat_opa;
        bool max_blend;
        bool is_flat;
        bool padded_src = false;
        bool cached_vb_valid = false;
        uint8_t cached_vb_opa = 0;
        bool cached_chr_valid = false;
        uint16_t cached_chr_tint = 0;
    };

    bool blur_prepare(BlurPlan &plan, int blur_len, int trail_dir, bool reuse_cached = false) const
    {
        if (blur_len <= 0 || blur_len > 64) return false;
        if (reuse_cached && plan.blur_len == blur_len && plan.trail_dir == trail_dir) {
            return true;
        }
        const int core_len = blur_len / 3;
        const uint32_t div_core = 1U + static_cast<uint32_t>(core_len / 5);
        const uint32_t div_trail = 1U + static_cast<uint32_t>(blur_len / 3);
        plan.blur_len = blur_len;
        plan.core_len = core_len;
        plan.trail_dir = trail_dir;
        plan.max_cr = 31U * div_core;
        plan.max_cg = 63U * div_core;
        plan.max_tr = 40U * div_trail;
        plan.max_tg = 81U * div_trail;

        uint32_t ci = 0U;
        for (uint32_t q = 0U; q < 63U; ++q) {
            const uint8_t v = static_cast<uint8_t>(q);
            for (uint32_t k = 0U; k < div_core; ++k) {
                plan.core_lut[ci++] = v;
            }
        }
        plan.core_lut[ci] = 63U;

        static const uint8_t kTrail200[81] = {
            0,0,1,2,3,3,4,5,6,7,7,8,9,10,10,11,12,13,14,14,15,16,17,18,18,19,20,
            21,21,22,23,24,25,25,26,27,28,29,29,30,31,32,32,33,34,35,36,36,37,38,
            39,40,40,41,42,43,43,44,45,46,47,47,48,49,50,50,51,52,53,54,54,55,56,
            57,58,58,59,60,61,61,62
        };
        uint32_t ti = 0U;
        for (uint32_t q = 0U; q < 81U; ++q) {
            const uint8_t v = kTrail200[q];
            for (uint32_t k = 0U; k < div_trail; ++k) {
                plan.tr_lut[ti++] = v;
            }
        }
        plan.tr_lut[ti] = 63U;
        return true;
    }

    void blur_horiz_plan_rows(const BlurPlan &plan, int y_begin, int y_end,
                              uint8_t *out_ymin = nullptr, uint8_t *out_ymax = nullptr,
                              uint8_t *out_row_active = nullptr, bool *out_any = nullptr)
    {
        if (plan.trail_dir >= 0) {
            if (out_ymin != nullptr && out_ymax != nullptr) {
                blur_horiz_plan_pos<true>(plan, y_begin, y_end, out_ymin, out_ymax, out_row_active, out_any);
            } else {
                blur_horiz_plan_pos<false>(plan, y_begin, y_end, nullptr, nullptr, out_row_active, out_any);
            }
        } else {
            blur_horiz_plan_neg(plan, y_begin, y_end, out_ymin, out_ymax, out_row_active, out_any);
        }
    }

    void blur_horiz_inplace(int blur_len, int trail_dir)
    {
        blur_horiz_inplace_rows(blur_len, trail_dir, 0, kH);
    }

    void blur_horiz_inplace_rows(int blur_len, int trail_dir, int y_begin, int y_end)
    {
        if (blur_len <= 0) return;
        if (y_begin < 0) y_begin = 0;
        if (y_end > kH) y_end = kH;
        if (y_begin >= y_end) return;
        if (blur_len > 64) {
            blur_horiz_fallback_rows(blur_len, trail_dir, y_begin, y_end);
            return;
        }
        BlurPlan plan;
        blur_prepare(plan, blur_len, trail_dir);
        blur_horiz_plan_rows(plan, y_begin, y_end);
    }

    static bool cyl_scan_bounds_rows(const lv_color_t *src, uint8_t *ymin, uint8_t *ymax,
                                     int y_begin, int y_end, uint8_t *row_active = nullptr)
    {
        std::memset(ymin, kH, kW);
        std::memset(ymax, 0, kW);
        if (y_begin < 0) y_begin = 0;
        if (y_end > kH) y_end = kH;
        bool any_src = false;
        const bool src_aligned32 = (reinterpret_cast<uintptr_t>(src) & 3U) == 0U;
        for (int y = y_begin; y < y_end; ++y) {
            const lv_color_t *srow = &src[y * kW];
            bool row_lit = false;
            if (src_aligned32) {
                const uint32_t *s32 = reinterpret_cast<const uint32_t *>(srow);
                for (int g = 0; g < kW / 2; g += 4) {
                    const uint32_t w0 = s32[g];
                    const uint32_t w1 = s32[g + 1];
                    const uint32_t w2 = s32[g + 2];
                    const uint32_t w3 = s32[g + 3];
                    if ((w0 | w1 | w2 | w3) == 0U) continue;
                    row_lit = true;
                    any_src = true;
                    for (int k = 0; k < 4; ++k) {
                        if (s32[g + k] == 0U) continue;
                        const int x0 = (g + k) * 2;
                        if (srow[x0].full != 0U) {
                            if (y < ymin[x0]) ymin[x0] = static_cast<uint8_t>(y);
                            ymax[x0] = static_cast<uint8_t>(y);
                        }
                        if (srow[x0 + 1].full != 0U) {
                            if (y < ymin[x0 + 1]) ymin[x0 + 1] = static_cast<uint8_t>(y);
                            ymax[x0 + 1] = static_cast<uint8_t>(y);
                        }
                    }
                }
            } else {
                for (int x = 0; x < kW; ++x) {
                    if (srow[x].full != 0U) {
                        row_lit = true;
                        any_src = true;
                        if (y < ymin[x]) ymin[x] = static_cast<uint8_t>(y);
                        ymax[x] = static_cast<uint8_t>(y);
                    }
                }
            }
            if (row_active) row_active[y] = row_lit ? 1U : 0U;
        }
        return any_src;
    }

    static bool cyl_merge_bounds(uint8_t *ymin, uint8_t *ymax, bool top_any,
                                 const uint8_t *bot_ymin, const uint8_t *bot_ymax, bool bot_any)
    {
        if (!top_any && !bot_any) return false;
        if (!top_any) {
            std::memcpy(ymin, bot_ymin, kW);
            std::memcpy(ymax, bot_ymax, kW);
            return true;
        }
        if (!bot_any) return true;
        for (int x = 0; x < kW; ++x) {
            if (bot_ymin[x] < ymin[x]) ymin[x] = bot_ymin[x];
            if (bot_ymax[x] > ymax[x]) ymax[x] = bot_ymax[x];
        }
        return true;
    }

    HUD_IRAM HUD_NOINLINE
    void cyl_flat_rows(const CylPlan &plan, int y_begin, int y_end)
    {
        if (y_begin < 0) y_begin = 0;
        if (y_end > kH) y_end = kH;
        if (y_begin >= y_end) return;

        const lv_color_t *const src = plan.src;
        const bool max_blend = plan.max_blend;
        const bool pure_copy = (plan.flat_opa == 255U && plan.white_flash_opa == 0U);
        const bool aligned32 = ((reinterpret_cast<uintptr_t>(src) | reinterpret_cast<uintptr_t>(buf_)) & 3U) == 0U;

        if (aligned32 && pure_copy) {
            for (int y = y_begin; y < y_end; ++y) {
                const uint32_t *s32 = reinterpret_cast<const uint32_t *>(&src[y * kW]);
                uint32_t *d32 = reinterpret_cast<uint32_t *>(&buf_[y * kW]);
                const lv_color_t *srow = &src[y * kW];
                lv_color_t *drow = &buf_[y * kW];
                for (int g = 0; g < kW / 2; g += 4) {
                    if ((s32[g] | s32[g + 1] | s32[g + 2] | s32[g + 3]) == 0U) continue;
                    for (int k = 0; k < 4; ++k) {
                        const int p = g + k;
                        const uint32_t sp = s32[p];
                        if (sp == 0U) continue;
                        if (!max_blend || d32[p] == 0U) {
                            d32[p] = sp;
                            continue;
                        }
                        const int x0 = p * 2;
                        for (int j = 0; j < 2; ++j) {
                            const uint16_t v = srow[x0 + j].full;
                            if (v == 0U) continue;
                            const uint16_t dv = drow[x0 + j].full;
                            if (dv == 0U) {
                                drow[x0 + j].full = v;
                            } else {
                                const uint16_t sr = (v >> 11) & 0x1FU, dr = (dv >> 11) & 0x1FU;
                                const uint16_t sg = (v >> 5) & 0x3FU, dg = (dv >> 5) & 0x3FU;
                                const uint16_t sb = v & 0x1FU, db = dv & 0x1FU;
                                drow[x0 + j].full = static_cast<uint16_t>(
                                    ((sr > dr ? sr : dr) << 11) |
                                    ((sg > dg ? sg : dg) << 5) |
                                    (sb > db ? sb : db));
                            }
                        }
                    }
                }
            }
            return;
        }

        const uint8_t *const wf_r = plan.wf_r;
        const uint8_t *const wf_g = plan.wf_g;
        if (aligned32) {
            for (int y = y_begin; y < y_end; ++y) {
                const uint32_t *s32 = reinterpret_cast<const uint32_t *>(&src[y * kW]);
                const lv_color_t *srow = &src[y * kW];
                lv_color_t *drow = &buf_[y * kW];
                for (int g = 0; g < kW / 2; g += 4) {
                    if ((s32[g] | s32[g + 1] | s32[g + 2] | s32[g + 3]) == 0U) continue;
                    for (int k = 0; k < 4; ++k) {
                        const int p = g + k;
                        if (s32[p] == 0U) continue;
                        const int x0 = p * 2;
                        for (int j = 0; j < 2; ++j) {
                            const uint16_t sv = srow[x0 + j].full;
                            if (sv == 0U) continue;
                            const uint16_t sr = wf_r[(sv >> 11) & 0x1FU];
                            const uint16_t sg = wf_g[(sv >> 5) & 0x3FU];
                            const uint16_t sb = wf_r[sv & 0x1FU];
                            const uint16_t v = static_cast<uint16_t>((sr << 11) | (sg << 5) | sb);
                            if (v == 0U) continue;
                            if (!max_blend) {
                                drow[x0 + j].full = v;
                            } else {
                                const uint16_t dv = drow[x0 + j].full;
                                if (dv == 0U) {
                                    drow[x0 + j].full = v;
                                } else {
                                    const uint16_t dr = (dv >> 11) & 0x1FU;
                                    const uint16_t dg = (dv >> 5) & 0x3FU;
                                    const uint16_t db = dv & 0x1FU;
                                    drow[x0 + j].full = static_cast<uint16_t>(
                                        ((sr > dr ? sr : dr) << 11) |
                                        ((sg > dg ? sg : dg) << 5) |
                                        (sb > db ? sb : db));
                                }
                            }
                        }
                    }
                }
            }
            return;
        }

        for (int y = y_begin; y < y_end; ++y) {
            const lv_color_t *srow = &src[y * kW];
            lv_color_t *drow = &buf_[y * kW];
            for (int x = 0; x < kW; ++x) {
                const uint16_t sv = srow[x].full;
                if (sv == 0U) continue;
                const uint16_t sr = pure_copy ? ((sv >> 11) & 0x1FU) : wf_r[(sv >> 11) & 0x1FU];
                const uint16_t sg = pure_copy ? ((sv >> 5) & 0x3FU) : wf_g[(sv >> 5) & 0x3FU];
                const uint16_t sb = pure_copy ? (sv & 0x1FU) : wf_r[sv & 0x1FU];
                const uint16_t v = static_cast<uint16_t>((sr << 11) | (sg << 5) | sb);
                if (v == 0U) continue;
                if (!max_blend) {
                    drow[x].full = v;
                } else {
                    const uint16_t dv = drow[x].full;
                    if (dv == 0U) {
                        drow[x].full = v;
                    } else {
                        const uint16_t dr = (dv >> 11) & 0x1FU;
                        const uint16_t dg = (dv >> 5) & 0x3FU;
                        const uint16_t db = dv & 0x1FU;
                        drow[x].full = static_cast<uint16_t>(
                            ((sr > dr ? sr : dr) << 11) |
                            ((sg > dg ? sg : dg) << 5) |
                            (sb > db ? sb : db));
                    }
                }
            }
        }
    }

    static bool cyl_compute_x_mid(CylPlan &plan)
    {
        uint32_t total_wt = 0U;
        uint16_t col_wt[kW];
        for (int x = plan.x_lo; x <= plan.x_hi; ++x) {
            uint16_t w = 0U;
            const int16_t sx = plan.col_sx[x];
            if (sx >= 0) {
                const bool has_sx = (plan.col_ymin[sx] < kH);
                const int16_t gsx = plan.col_gsx[x];
                const bool has_gsx = (gsx >= 0 && plan.col_ymin[gsx] < kH);
                if (has_sx || has_gsx) {
                    int sy0 = has_sx ? static_cast<int>(plan.col_ymin[sx]) : kH;
                    int sy1 = has_sx ? static_cast<int>(plan.col_ymax[sx]) : -1;
                    if (has_gsx) {
                        if (static_cast<int>(plan.col_ymin[gsx]) < sy0) sy0 = static_cast<int>(plan.col_ymin[gsx]);
                        if (static_cast<int>(plan.col_ymax[gsx]) > sy1) sy1 = static_cast<int>(plan.col_ymax[gsx]);
                    }
                    if (sy1 >= sy0) w = static_cast<uint16_t>(sy1 - sy0 + 1);
                }
            }
            col_wt[x] = w;
            total_wt += w;
        }
        if (total_wt == 0U) return false;
        int x_mid = plan.x_lo + ((plan.x_hi - plan.x_lo + 1) >> 1);
        const uint32_t half_wt = total_wt >> 1;
        uint32_t acc_wt = 0U;
        for (int x = plan.x_lo; x <= plan.x_hi; ++x) {
            acc_wt += col_wt[x];
            if (acc_wt >= half_wt) {
                x_mid = x + 1;
                break;
            }
        }
        if (x_mid <= plan.x_lo) x_mid = plan.x_lo + 1;
        if (x_mid > plan.x_hi) x_mid = plan.x_hi;
        plan.x_mid = x_mid;
        return true;
    }

    // Single-pass 3D cylindrical visor projection with optional 1 px vertical
    // bloom, chromatic ghosting, white-hot flash boost, and Fresnel edge fade.
    // Column-major traversal with per-column vertical bounds and specialized
    // inner loops keeps `src` immutable and matches pixel-for-pixel.
    bool cyl_prepare(CylPlan &plan, const lv_color_t *src, float yaw_rad, float bend,
                     int chroma_off, lv_color_t tint_col, uint8_t opa,
                     uint8_t white_flash_opa, uint8_t vbloom_opa, bool max_blend,
                     bool bounds_precomputed = false, bool dst_already_clear = false,
                     bool padded_src = false)
    {
        if (!src) {
            if (!max_blend && !dst_already_clear) clear(lv_color_black());
            return false;
        }
        if (opa == 0 && !max_blend) {
            if (!dst_already_clear) clear(lv_color_black());
            return false;
        }
        if (opa == 0 && max_blend) return false;
        if (bend < 0.0f) bend = 0.0f;
        if (bend > 1.0f) bend = 1.0f;

        const bool flat_no_fx = std::fabs(yaw_rad) < 0.0005f && bend < 0.0005f &&
                                chroma_off == 0 && vbloom_opa == 0;
        if (flat_no_fx) {
            if (!max_blend && opa == 255 && white_flash_opa == 0) {
                std::memcpy(buf_, src, sizeof(lv_color_t) * kW * kH);
                return false;
            }
            if (!max_blend && !dst_already_clear) std::memset(buf_, 0, sizeof(lv_color_t) * kW * kH);
            plan.src = src;
            plan.is_flat = true;
            plan.flat_opa = opa;
            plan.white_flash_opa = white_flash_opa;
            plan.max_blend = max_blend;
            if (opa < 255U || white_flash_opa > 0U) {
                for (uint32_t c = 0U; c < 32U; ++c) {
                    uint16_t v = static_cast<uint16_t>(c);
                    if (white_flash_opa > 0U) v = static_cast<uint16_t>(v + fade_channel(31U - v, white_flash_opa));
                    if (opa < 255U) v = fade_channel(v, opa);
                    plan.wf_r[c] = static_cast<uint8_t>(v);
                }
                for (uint32_t c = 0U; c < 64U; ++c) {
                    uint16_t v = static_cast<uint16_t>(c);
                    if (white_flash_opa > 0U) v = static_cast<uint16_t>(v + fade_channel(63U - v, white_flash_opa));
                    if (opa < 255U) v = fade_channel(v, opa);
                    plan.wf_g[c] = static_cast<uint8_t>(v);
                }
            }
            return true;
        }

        plan.is_flat = false;
        plan.padded_src = padded_src;
        if (!bounds_precomputed) {
            if (!cyl_scan_bounds_rows(src, plan.col_ymin, plan.col_ymax, 0, kH, plan.row_active)) {
                if (!max_blend && !dst_already_clear) clear(lv_color_black());
                return false;
            }
        }

        const float *s_lut = nullptr;
        const float *asin_lut = nullptr;
        cyl_geom_lut(s_lut, asin_lut);

        int x_lo = kW;
        int x_hi = -1;
        constexpr float kCylR = 148.0f;
        constexpr float kMaxAlpha = 1.25f;
        const float one_minus_bend = 1.0f - bend;
        for (int x = 0; x < kW; ++x) {
            const float phi = bend * asin_lut[x] + one_minus_bend * s_lut[x];
            const float src_alpha = phi - yaw_rad;
            if (src_alpha < -kMaxAlpha || src_alpha > kMaxAlpha) {
                plan.col_sx[x] = -1;
                plan.col_gsx[x] = -1;
            } else {
                const int sx = 120 + fast_lroundf(kCylR * src_alpha);
                if (sx >= 0 && sx < kW) {
                    const int gsx = sx + chroma_off;
                    const bool has_sx = (plan.col_ymin[sx] < kH);
                    const bool has_gsx = (chroma_off != 0 && gsx >= 0 && gsx < kW &&
                                          plan.col_ymin[gsx] < kH);
                    if (!has_sx && !has_gsx) {
                        plan.col_sx[x] = -1;
                        plan.col_gsx[x] = -1;
                        continue;
                    }
                    float c_a = cyl_cos_poly(src_alpha);
                    if (c_a < 0.0f) c_a = 0.0f;
                    if (c_a > 1.0f) c_a = 1.0f;
                    const float inv_y = 1.0f + 0.34f * bend * (1.0f - c_a);
                    const uint16_t yinv = static_cast<uint16_t>(fast_lroundf(inv_y * 256.0f));
                    const float fade_f = 1.0f - 0.45f * bend * (1.0f - c_a);
                    const int edge_opa = fast_lroundf(fade_f * 255.0f);
                    const int clamped_edge = edge_opa < 0 ? 0 : (edge_opa > 255 ? 255 : edge_opa);
                    const uint8_t eff_opa = static_cast<uint8_t>(
                        (static_cast<uint32_t>(opa) * opa_mul(static_cast<uint8_t>(clamped_edge))) >> 16);
                    if (eff_opa > 0U) {
                        plan.col_sx[x] = static_cast<int16_t>(sx);
                        plan.col_gsx[x] = (chroma_off != 0 && gsx >= 0 && gsx < kW)
                                              ? static_cast<int16_t>(gsx)
                                              : static_cast<int16_t>(-1);
                        plan.col_yinv_fp[x] = yinv;
                        plan.col_opa[x] = eff_opa;
                        plan.col_eff_mul[x] = opa_mul(eff_opa);
                        if (x < x_lo) x_lo = x;
                        x_hi = x;
                    } else {
                        plan.col_sx[x] = -1;
                        plan.col_gsx[x] = -1;
                    }
                } else {
                    plan.col_sx[x] = -1;
                    plan.col_gsx[x] = -1;
                }
            }
        }
        if (x_lo > x_hi) {
            if (!max_blend && !dst_already_clear) clear(lv_color_black());
            return false;
        }

        plan.x_lo = x_lo;
        plan.x_hi = x_hi;
        plan.x_mid = x_lo + ((x_hi - x_lo + 1) >> 1);

        if (vbloom_opa > 0U) {
            if (!plan.cached_vb_valid || plan.cached_vb_opa != vbloom_opa) {
                for (uint32_t c = 0U; c < 64U; ++c) {
                    plan.vb_lut[c] = static_cast<uint8_t>(fade_channel(static_cast<uint16_t>(c), vbloom_opa));
                }
                plan.cached_vb_valid = true;
                plan.cached_vb_opa = vbloom_opa;
            }
            if (white_flash_opa > 0U) {
                uint8_t row_vis[kH];
                for (int y = 0; y < kH; ++y) {
                    uint8_t act = plan.row_active[y];
                    if (y > 0) act |= plan.row_active[y - 1];
                    if (y + 1 < kH) act |= plan.row_active[y + 1];
                    row_vis[y] = act;
                }
                std::memcpy(plan.row_active, row_vis, kH);
            }
        }
        if (white_flash_opa > 0U) {
            for (uint32_t c = 0U; c < 32U; ++c) {
                plan.wf_r[c] = static_cast<uint8_t>(c + fade_channel(static_cast<uint16_t>(31U - c), white_flash_opa));
            }
            for (uint32_t c = 0U; c < 64U; ++c) {
                plan.wf_g[c] = static_cast<uint8_t>(c + fade_channel(static_cast<uint16_t>(63U - c), white_flash_opa));
            }
        }
        if (chroma_off != 0 && (!plan.cached_chr_valid || plan.cached_chr_tint != tint_col.full)) {
            const uint16_t tint_r = (tint_col.full >> 11) & 0x1FU;
            const uint16_t tint_g = (tint_col.full >> 5) & 0x3FU;
            const uint16_t tint_b = tint_col.full & 0x1FU;
            for (uint32_t lum = 0; lum < 32U; ++lum) {
                const uint16_t cr = static_cast<uint16_t>((tint_r * lum * 180U) / (31U * 255U));
                const uint16_t cg = static_cast<uint16_t>((tint_g * lum * 180U) / (31U * 255U));
                const uint16_t cb = static_cast<uint16_t>((tint_b * lum * 180U) / (31U * 255U));
                plan.chr_565[lum] = static_cast<uint16_t>((cr << 11) | (cg << 5) | cb);
            }
            plan.cached_chr_valid = true;
            plan.cached_chr_tint = tint_col.full;
        }

        plan.src = src;
        plan.vbloom_opa = vbloom_opa;
        plan.white_flash_opa = white_flash_opa;
        plan.max_blend = max_blend;

        if (!max_blend && !dst_already_clear) {
            std::memset(buf_, 0, sizeof(lv_color_t) * kW * kH);
        }
        return true;
    }

    void cyl_warp_cols(const CylPlan &plan, int x_begin, int x_end)
    {
        if (x_begin < plan.x_lo) x_begin = plan.x_lo;
        if (x_end > plan.x_hi + 1) x_end = plan.x_hi + 1;
        if (x_begin >= x_end) return;

        const bool max_blend = plan.max_blend;
        for (int x = x_begin; x < x_end; ++x) {
            const int16_t sx = plan.col_sx[x];
            if (sx < 0) continue;
            if (plan.col_ymin[sx] >= kH) continue;
            const int sy_min = static_cast<int>(plan.col_ymin[sx]);
            const int sy_max = static_cast<int>(plan.col_ymax[sx]);
            if (max_blend) {
                if (plan.col_eff_mul[x] >= 65536U) cyl_warp_col<true, true>(plan, x, sy_min, sy_max);
                else cyl_warp_col<true, false>(plan, x, sy_min, sy_max);
            } else {
                if (plan.col_eff_mul[x] >= 65536U) cyl_warp_col<false, true>(plan, x, sy_min, sy_max);
                else cyl_warp_col<false, false>(plan, x, sy_min, sy_max);
            }
        }
    }

    void cyl_project_cols(const CylPlan &plan, int x_begin, int x_end)
    {
        if (x_begin < plan.x_lo) x_begin = plan.x_lo;
        if (x_end > plan.x_hi + 1) x_end = plan.x_hi + 1;
        if (x_begin >= x_end) return;

        const uint8_t vbloom_opa = plan.vbloom_opa;
        const bool max_blend = plan.max_blend;
        const bool has_flash = (plan.white_flash_opa > 0U);

        for (int x = x_begin; x < x_end; ++x) {
            const int16_t sx = plan.col_sx[x];
            if (sx < 0) continue;
            const int16_t gsx = plan.col_gsx[x];
            const bool has_sx = (plan.col_ymin[sx] < kH);
            const bool has_gsx = (gsx >= 0 && plan.col_ymin[gsx] < kH);
            if (!has_sx && !has_gsx) continue;

            int sy_min = kH;
            int sy_max = -1;
            if (has_sx) {
                int lo = static_cast<int>(plan.col_ymin[sx]) - (vbloom_opa > 0U ? 1 : 0);
                int hi = static_cast<int>(plan.col_ymax[sx]) + (vbloom_opa > 0U ? 1 : 0);
                if (lo < 0) lo = 0;
                if (hi >= kH) hi = kH - 1;
                sy_min = lo;
                sy_max = hi;
            }
            if (has_gsx) {
                const int glo = static_cast<int>(plan.col_ymin[gsx]);
                const int ghi = static_cast<int>(plan.col_ymax[gsx]);
                if (glo < sy_min) sy_min = glo;
                if (ghi > sy_max) sy_max = ghi;
            }

            if (!has_sx) {
                cyl_project_col_chroma_only(plan, x, sy_min, sy_max);
                continue;
            }

            const bool use_vbloom = (vbloom_opa > 0U);
            if (has_flash) {
                cyl_project_col_flash(plan, x, sy_min, sy_max, use_vbloom, has_gsx);
                continue;
            }
            const unsigned mode = (max_blend ? 4U : 0U) | (use_vbloom ? 2U : 0U) | (has_gsx ? 1U : 0U);
            switch (mode) {
                case 0U: cyl_project_col<false, false, false>(plan, x, sy_min, sy_max); break;
                case 1U: cyl_project_col<false, false, true >(plan, x, sy_min, sy_max); break;
                case 2U: cyl_project_col<false, true,  false>(plan, x, sy_min, sy_max); break;
                case 3U: cyl_project_col<false, true,  true >(plan, x, sy_min, sy_max); break;
                case 4U: cyl_project_col<true,  false, false>(plan, x, sy_min, sy_max); break;
                case 5U: cyl_project_col<true,  false, true >(plan, x, sy_min, sy_max); break;
                case 6U: cyl_project_col<true,  true,  false>(plan, x, sy_min, sy_max); break;
                case 7U: cyl_project_col<true,  true,  true >(plan, x, sy_min, sy_max); break;
            }
        }
    }

    void cyl_project_from(const lv_color_t *src, float yaw_rad, float bend,
                          int chroma_off, lv_color_t tint_col, uint8_t opa,
                          uint8_t white_flash_opa, uint8_t vbloom_opa,
                          bool max_blend)
    {
        CylPlan plan;
        if (!cyl_prepare(plan, src, yaw_rad, bend, chroma_off, tint_col, opa,
                         white_flash_opa, vbloom_opa, max_blend)) {
            return;
        }
        if (plan.is_flat) {
            cyl_flat_rows(plan, 0, kH);
        } else {
            cyl_project_cols(plan, plan.x_lo, plan.x_hi + 1);
        }
    }

    // In-place fade for the no-scratch fallback. Black stays black.
    void fade(uint8_t opa)
    {
        if (opa >= 255) return;
        if (opa == 0) {
            clear(lv_color_black());
            return;
        }
        for (int i = 0; i < kW * kH; ++i) {
            const uint16_t v = buf_[i].full;
            const uint16_t r = fade_channel((v >> 11) & 0x1FU, opa);
            const uint16_t g = fade_channel((v >> 5) & 0x3FU, opa);
            const uint16_t b = fade_channel(v & 0x1FU, opa);
            buf_[i].full = static_cast<uint16_t>((r << 11) | (g << 5) | b);
        }
    }

    // Optical alignment: move the finished frame by (dx, dy) and paint the
    // uncovered edge black. Rows are copied through a scratch buffer so the
    // shift is safe in both directions.
    void shift(int dx, int dy)
    {
        if (dx == 0 && dy == 0) return;
        if (dx <= -kW || dx >= kW || dy <= -kH || dy >= kH) {
            clear(lv_color_black());
            return;
        }
        const bool down = dy > 0;
        for (int i = 0; i < kH; ++i) {
            const int y = down ? (kH - 1 - i) : i;
            const int sy = y - dy;
            lv_color_t *const dst = &buf_[y * kW];
            if (sy < 0 || sy >= kH) {
                std::memset(dst, 0, sizeof(lv_color_t) * kW);
                continue;
            }
            const lv_color_t *const src = &buf_[sy * kW];
            if (dx >= 0) {
                if (kW > dx) std::memmove(dst + dx, src, sizeof(lv_color_t) * static_cast<size_t>(kW - dx));
                if (dx > 0) std::memset(dst, 0, sizeof(lv_color_t) * static_cast<size_t>(dx));
            } else {
                const int ldx = -dx;
                if (kW > ldx) std::memmove(dst, src + ldx, sizeof(lv_color_t) * static_cast<size_t>(kW - ldx));
                std::memset(dst + (kW - ldx), 0, sizeof(lv_color_t) * static_cast<size_t>(ldx));
            }
        }
    }

    void apply_glitch(uint32_t seed)
    {
        lv_color_t row_copy[kW];
        for (int y = 0; y < kH; ++y) {
            const int tear = ((y + static_cast<int>(seed & 7U)) % 11 < 3)
                                 ? (static_cast<int>((seed >> (y & 7)) & 7U) - 3)
                                 : 0;
            lv_color_t *row = &buf_[y * kW];
            for (int x = 0; x < kW; ++x) row_copy[x] = row[x];
            for (int x = 0; x < kW; ++x) {
                int rx = x + 2 + tear;
                int bx = x - 2 + tear;
                if (rx < 0) rx = 0; else if (rx >= kW) rx = kW - 1;
                if (bx < 0) bx = 0; else if (bx >= kW) bx = kW - 1;
                int gx = x + tear;
                if (gx < 0) gx = 0; else if (gx >= kW) gx = kW - 1;
                lv_color_t px = row_copy[gx];
                px.ch.red = row_copy[rx].ch.red;
                px.ch.blue = row_copy[bx].ch.blue;
                row[x] = px;
            }
        }
    }

    void apply_damage_artifacts(uint32_t seed, uint8_t severity, uint8_t style = 0)
    {
        if (severity == 0) return;
        if (style == 1U) {
            apply_thermal_artifacts(seed, severity);
        } else if (style >= 2U) {
            apply_signal_artifacts(seed, severity);
        } else {
            apply_structural_artifacts(seed, severity);
        }
    }

    // Signal loss: live holographic ghost echo, torn rows, interlaced scanline dropouts, RGB split and macroblocks.
    void apply_signal_artifacts(uint32_t seed, uint8_t severity)
    {
        lv_color_t row_copy[kW];
        const lv_color_t black = lv_color_black();

        // 0. Live holographic ghost echo of real HUD pixels
        const int echo_h = (severity >= 2) ? 56 : 34;
        const int echo_y = static_cast<int>((seed * 11U) % static_cast<uint32_t>(kH));
        const int echo_dx = ((seed & 1U) != 0U) ? 5 : -5;
        const lv_color_t tint = lv_color_hex(0x0066FF);
        for (int dy = 0; dy < echo_h; ++dy) {
            const int y = (echo_y + dy) % kH;
            lv_color_t *row = &buf_[y * kW];
            for (int x = 0; x < kW; ++x) row_copy[x] = row[x];
            for (int x = 0; x < kW; ++x) {
                const int sx = x - echo_dx;
                if (sx >= 0 && sx < kW) {
                    const lv_color_t src = row_copy[sx];
                    if (src.full != 0U) {
                        const lv_color_t g = lv_color_mix(black, lv_color_mix(tint, src, 130), 135);
                        if (g.ch.red > row[x].ch.red) row[x].ch.red = g.ch.red;
                        if (g.ch.green > row[x].ch.green) row[x].ch.green = g.ch.green;
                        if (g.ch.blue > row[x].ch.blue) row[x].ch.blue = g.ch.blue;
                    }
                }
            }
        }

        // 1. Rolling horizontal scanline wave + RGB chromatic aberration (mirrors apply_glitch)
        const int wave_y = static_cast<int>((seed * 17U) % static_cast<uint32_t>(kH));
        const int wave_h = (severity >= 2) ? 42 : 24;
        const float wave_amp = (severity >= 2) ? 4.5f : 2.5f;
        const int rgb_off = (severity >= 2) ? 2 : 1;
        for (int dy = 0; dy < wave_h; ++dy) {
            const int y = (wave_y + dy) % kH;
            const int wave_shift = static_cast<int>(std::lround(
                std::sin(static_cast<float>(y) * 0.42f + static_cast<float>(seed & 255U) * 0.7f) * wave_amp));
            lv_color_t *row = &buf_[y * kW];
            for (int x = 0; x < kW; ++x) row_copy[x] = row[x];
            for (int x = 0; x < kW; ++x) {
                int gx = x + wave_shift;
                int rx = x + wave_shift + rgb_off;
                int bx = x + wave_shift - rgb_off;
                if (gx < 0) gx = 0; else if (gx >= kW) gx = kW - 1;
                if (rx < 0) rx = 0; else if (rx >= kW) rx = kW - 1;
                if (bx < 0) bx = 0; else if (bx >= kW) bx = kW - 1;
                lv_color_t px = row_copy[gx];
                px.ch.red = row_copy[rx].ch.red;
                px.ch.blue = row_copy[bx].ch.blue;
                row[x] = px;
            }
        }

        // 1.5 Interlaced scanline dropout strip
        const int strips = (severity >= 2) ? 2 : 1;
        for (int b = 0; b < strips; ++b) {
            const uint32_t s = seed ^ (static_cast<uint32_t>(b) * 0x7FEB352DU + 0x29A1U);
            const int y0 = 14 + static_cast<int>(h32(s) % 78U);
            const int bh = 10;
            const int ishift = ((h32(s ^ 0x19U) & 1U) != 0U) ? 3 : -3;
            for (int dy = 1; dy < bh && (y0 + dy) < kH; dy += 2) {
                const int y = y0 + dy;
                lv_color_t *row = &buf_[y * kW];
                for (int x = 0; x < kW; ++x) row_copy[x] = row[x];
                for (int x = 0; x < kW; ++x) {
                    int sx = x + ishift;
                    if (sx < 0) sx = 0; else if (sx >= kW) sx = kW - 1;
                    const lv_color_t px = row_copy[sx];
                    row[x] = (px.full != 0U) ? lv_color_mix(black, px, 150) : black;
                }
            }
        }

        // 2. Sharp horizontal tear strips with chromatic edge split
        const int bands = (severity >= 2) ? 3 : 1;
        for (int b = 0; b < bands; ++b) {
            const uint32_t s = seed ^ (static_cast<uint32_t>(b) * 0x9E37U + 11U);
            const int y0 = static_cast<int>(h32(s) % static_cast<uint32_t>(kH - 28));
            const int bh = 2 + static_cast<int>(h32(s ^ 0x517CU) % 4U);
            int shift = static_cast<int>(h32(s ^ 0x27D4U) % 15U) - 7;
            if (shift >= -2 && shift <= 2) shift = (shift >= 0) ? 4 : -4;
            for (int y = y0; y < y0 + bh && y < kH; ++y) {
                lv_color_t *row = &buf_[y * kW];
                for (int x = 0; x < kW; ++x) row_copy[x] = row[x];
                for (int x = 0; x < kW; ++x) {
                    int gx = x + shift;
                    int rx = x + shift + 2;
                    int bx = x + shift - 2;
                    if (gx < 0) gx = 0; else if (gx >= kW) gx = kW - 1;
                    if (rx < 0) rx = 0; else if (rx >= kW) rx = kW - 1;
                    if (bx < 0) bx = 0; else if (bx >= kW) bx = kW - 1;
                    lv_color_t px = row_copy[gx];
                    px.ch.red = row_copy[rx].ch.red;
                    px.ch.blue = row_copy[bx].ch.blue;
                    row[x] = px;
                }
            }
        }

        // 3. Peripheral digital macroblock tile glitches
        const int blocks = (severity >= 2) ? 5 : 2;
        for (int b = 0; b < blocks; ++b) {
            const uint32_t s = seed ^ (static_cast<uint32_t>(b) * 0x85EBCA6BU + 0x1357U);
            const bool right_side = (h32(s) & 1U) != 0U;
            const int bx = right_side
                ? (176 + static_cast<int>(h32(s ^ 0x1111U) % 46U))
                : (2 + static_cast<int>(h32(s ^ 0x1111U) % 44U));
            const int by = 10 + static_cast<int>(h32(s ^ 0x2222U) % 80U);
            const int bw = 10 + static_cast<int>(h32(s ^ 0x3333U) % 12U);
            const int bh = 4 + static_cast<int>(h32(s ^ 0x4444U) % 4U);
            const uint32_t action = h32(s ^ 0x5555U) % 4U;
            if (action <= 1U) {
                int dx = static_cast<int>(h32(s ^ 0x6666U) % 11U) - 5;
                if (dx >= -2 && dx <= 2) dx = (dx >= 0) ? 5 : -5;
                for (int y = by; y < by + bh && y < kH; ++y) {
                    lv_color_t *row = &buf_[y * kW];
                    for (int x = 0; x < kW; ++x) row_copy[x] = row[x];
                    const int x_end = (bx + bw) < kW ? (bx + bw) : kW;
                    for (int x = bx; x < x_end; ++x) {
                        int sx = x + dx;
                        if (sx < 0) sx = 0; else if (sx >= kW) sx = kW - 1;
                        row[x] = row_copy[sx];
                    }
                }
            } else if (action == 2U) {
                fill_rect(bx, by, bw, bh, lv_color_black());
            } else {
                const bool red_blk = (h32(s ^ 0x7777U) & 1U) != 0U;
                const lv_color_t bg = red_blk ? lv_color_hex(0x440808) : lv_color_hex(0x003344);
                const lv_color_t sp = red_blk ? lv_color_hex(0xFF1A1A) : lv_color_hex(0x00E5FF);
                fill_rect(bx, by, bw, bh, bg, 140);
                draw_hline(bx, bx + bw - 1, by + bh / 2, sp);
            }
        }
    }

    // Structural hit: optical combiner shear, dynamic beam-splitter double-reflection
    // ghosting and transient flex-ribbon column glitches (Civil War Mark 46).
    void apply_structural_artifacts(uint32_t seed, uint8_t severity)
    {
        lv_color_t row_copy[kW];
        const lv_color_t black = lv_color_black();

        // Pass A: Optical combiner shear bands with top-row prism fringe
        const int bands = (severity >= 2) ? 4 : 2;
        for (int b = 0; b < bands; ++b) {
            const uint32_t s = seed ^ (static_cast<uint32_t>(b) * 0x9E3779B9U + 0x51EDU);
            const int y0 = 6 + static_cast<int>(h32(s) % 90U);
            const int bh = 1 + static_cast<int>(h32(s ^ 0x7F4AU) % 3U);
            int shift = 4 + static_cast<int>(h32(s ^ 0x27D4U) % 6U);
            if ((h32(s ^ 0x18E3U) & 1U) == 0U) shift = -shift;
            for (int y = y0; y < y0 + bh && y < kH; ++y) {
                lv_color_t *row = &buf_[y * kW];
                for (int x = 0; x < kW; ++x) row_copy[x] = row[x];
                for (int x = 0; x < kW; ++x) {
                    int sx = x + shift;
                    if (sx < 0) sx = 0; else if (sx >= kW) sx = kW - 1;
                    lv_color_t px = row_copy[sx];
                    if (y == y0) {
                        int rx = x + shift + 2;
                        if (rx < 0) rx = 0; else if (rx >= kW) rx = kW - 1;
                        px.ch.red = row_copy[rx].ch.red;
                    }
                    row[x] = px;
                }
            }
        }

        // Pass B: Dynamic beam-splitter double-reflection ghost band
        const int gh = (severity >= 2) ? 32 : 16;
        const int gy0 = 12 + static_cast<int>(h32(seed ^ 0x4A21U) % 62U);
        const int gy1 = (gy0 + gh) < kH ? (gy0 + gh) : kH;
        const int gdx = ((h32(seed ^ 0x5B13U) & 1U) != 0U) ? 3 : -3;
        for (int y = gy0; y < gy1; ++y) {
            lv_color_t *row = &buf_[y * kW];
            for (int x = 0; x < kW; ++x) row_copy[x] = row[x];
            for (int x = 0; x < kW; ++x) {
                const int sx = x - gdx;
                if (sx >= 0 && sx < kW) {
                    const lv_color_t src = row_copy[sx];
                    if (src.full != 0U) {
                        const lv_color_t g = lv_color_mix(black, src, 165);
                        if (g.ch.red > row[x].ch.red) row[x].ch.red = g.ch.red;
                        if (g.ch.green > row[x].ch.green) row[x].ch.green = g.ch.green;
                        if (g.ch.blue > row[x].ch.blue) row[x].ch.blue = g.ch.blue;
                    }
                }
            }
        }

        // Pass C: Transient flex-ribbon vertical driver column glitches
        const int cols = (severity >= 2) ? 4 : 2;
        for (int col = 0; col < cols; ++col) {
            const uint32_t s = seed ^ (static_cast<uint32_t>(col) * 0x85EBCA6BU + 0x3C6EU);
            const int x = ((h32(s) & 1U) != 0U)
                ? (138 + static_cast<int>(h32(s ^ 0x1111U) % 94U))
                : (8 + static_cast<int>(h32(s ^ 0x1111U) % 94U));
            const int y0 = 4 + static_cast<int>(h32(s ^ 0x2222U) % 32U);
            const int y1 = 62 + static_cast<int>(h32(s ^ 0x3333U) % 32U);
            const uint32_t mode = h32(s ^ 0x4444U) % 3U;
            if (mode <= 1U) {
                fill_rect(x, y0, 1, y1 - y0 + 1, black);
                set_px(x, y0, lv_color_hex(0xFF1A1A));
                set_px(x, y1, lv_color_hex(0xFF1A1A));
            } else {
                const lv_color_t trace = (col & 1) ? lv_color_hex(0x440808) : lv_color_hex(0x003848);
                const lv_color_t tip = (col & 1) ? lv_color_hex(0xFF1A1A) : lv_color_hex(0x00E5FF);
                draw_vline(x, y0, y1, trace);
                draw_vline(x, y0, y0 + 1, tip);
            }
        }
    }

    // Thermal hit: convective heat shimmer, warm phosphor shift on lit pixels and
    // rolling power-bus brownout sag band (Iron Man 3 Mark XLII).
    void apply_thermal_artifacts(uint32_t seed, uint8_t severity)
    {
        lv_color_t row_copy[kW];
        const lv_color_t black = lv_color_black();

        // Pass A: Convective horizontal heat shimmer
        const int h0 = (severity >= 2) ? 48 : 72;
        const float max_extra = (severity >= 2) ? 1.6f : 0.9f;
        for (int y = h0; y < kH; ++y) {
            lv_color_t *row = &buf_[y * kW];
            for (int x = 0; x < kW; ++x) row_copy[x] = row[x];
            const float frac = static_cast<float>(y - h0) / static_cast<float>(kH - h0);
            const float amp = 0.5f + frac * max_extra;
            const int wave = static_cast<int>(std::lround(
                std::sin(static_cast<float>(y) * 0.34f + static_cast<float>(seed & 255U) * 0.23f) * amp));
            for (int x = 0; x < kW; ++x) {
                int sx = x + wave;
                if (sx < 0) sx = 0; else if (sx >= kW) sx = kW - 1;
                row[x] = row_copy[sx];
            }
        }

        // Pass B: Thermal phosphor warm-shift (lit pixels only; black glass stays black)
        const int top_rows = (severity >= 2) ? 22 : 14;
        const int bot_rows = (severity >= 2) ? 38 : 24;
        const lv_color_t warm = lv_color_hex(0xFF3A00);
        const int max_shift = (severity >= 2) ? 148 : 96;
        const int mid_opa = (severity >= 2) ? 42 : 0;
        for (int y = 0; y < kH; ++y) {
            int opa = mid_opa;
            if (y < top_rows) {
                const int top_o = ((top_rows - y) * max_shift) / top_rows;
                if (top_o > opa) opa = top_o;
            }
            if (y >= kH - bot_rows) {
                const int bot_o = ((y - (kH - bot_rows) + 1) * max_shift) / bot_rows;
                if (bot_o > opa) opa = bot_o;
            }
            if (opa <= 0) continue;
            const uint8_t u8 = static_cast<uint8_t>(opa);
            lv_color_t *row = &buf_[y * kW];
            for (int x = 0; x < kW; ++x) {
                if (row[x].full != 0U) row[x] = lv_color_mix(warm, row[x], u8);
            }
        }

        // Pass C: Rolling power-bus brownout sag band
        const int sag_h = (severity >= 2) ? 30 : 20;
        const int sag_y = static_cast<int>((seed * 7U) % static_cast<uint32_t>(kH));
        const int peak_dim = (severity >= 2) ? 104 : 68;
        for (int dy = 0; dy < sag_h; ++dy) {
            const int y = (sag_y + dy) % kH;
            const int diff = dy * 2 - sag_h;
            const int dist = diff >= 0 ? diff : -diff;
            const int opa = (peak_dim * (sag_h - dist)) / sag_h;
            if (opa <= 0) continue;
            const uint8_t u8 = static_cast<uint8_t>(opa);
            lv_color_t *row = &buf_[y * kW];
            for (int x = 0; x < kW; ++x) {
                if (row[x].full != 0U) row[x] = lv_color_mix(black, row[x], u8);
            }
        }
    }

private:
    static inline bool find_row_span(const lv_color_t *row, int &first_x, int &last_x)
    {
        if ((reinterpret_cast<uintptr_t>(row) & 3U) == 0U) {
            const uint32_t *const r32 = reinterpret_cast<const uint32_t *>(row);
            int p_lo = -1;
            int p_hi = -1;
            for (int p = 0; p < kW / 2; p += 4) {
                if ((r32[p] | r32[p + 1] | r32[p + 2] | r32[p + 3]) == 0U) continue;
                for (int k = 0; k < 4; ++k) {
                    if (r32[p + k] != 0U) {
                        if (p_lo < 0) p_lo = p + k;
                        p_hi = p + k;
                    }
                }
            }
            if (p_lo < 0) return false;
            first_x = (row[p_lo * 2].full != 0U) ? (p_lo * 2) : (p_lo * 2 + 1);
            last_x = (row[p_hi * 2 + 1].full != 0U) ? (p_hi * 2 + 1) : (p_hi * 2);
            return true;
        }
        int f = kW;
        int l = -1;
        for (int x = 0; x < kW; ++x) {
            if (row[x].full != 0U) {
                if (f == kW) f = x;
                l = x;
            }
        }
        if (f >= kW) return false;
        first_x = f;
        last_x = l;
        return true;
    }

    static HUD_NOINLINE uint16_t eval_blur_px(const BlurPlan &plan,
                                              uint32_t t_rb, uint32_t t_g,
                                              uint32_t c_rb, uint32_t c_g)
    {
        if ((t_rb | t_g) == 0U) return 0U;
        const uint8_t *const core_lut = plan.core_lut;
        const uint8_t *const tr_lut = plan.tr_lut;
        const uint32_t max_cr = plan.max_cr;
        const uint32_t max_tr = plan.max_tr;
        const uint32_t tr_val = t_rb >> 16;
        uint32_t mr = 0U;
        if (tr_val != 0U) {
            const uint32_t cr_val = c_rb >> 16;
            const uint32_t cr = core_lut[cr_val < max_cr ? cr_val : max_cr];
            const uint32_t tr = tr_lut[tr_val < max_tr ? tr_val : max_tr];
            mr = cr > tr ? cr : tr;
        }
        uint32_t mg = 0U;
        if (t_g != 0U) {
            const uint32_t cg = core_lut[c_g < plan.max_cg ? c_g : plan.max_cg];
            const uint32_t tg = tr_lut[t_g < plan.max_tg ? t_g : plan.max_tg];
            mg = cg > tg ? cg : tg;
        }
        const uint32_t tb_val = t_rb & 0xFFFFU;
        uint32_t mb = 0U;
        if (tb_val != 0U) {
            const uint32_t cb_val = c_rb & 0xFFFFU;
            const uint32_t cb = core_lut[cb_val < max_cr ? cb_val : max_cr];
            const uint32_t tb = tr_lut[tb_val < max_tr ? tb_val : max_tr];
            mb = cb > tb ? cb : tb;
        }
        return static_cast<uint16_t>((mr << 11) | (mg << 5) | mb);
    }

    template <bool kTrackBounds>
    HUD_IRAM HUD_NOINLINE
    void blur_horiz_plan_pos(const BlurPlan &plan, int y_begin, int y_end,
                             uint8_t *out_ymin, uint8_t *out_ymax,
                             uint8_t *out_row_active, bool *out_any)
    {
        if (kTrackBounds) {
            std::memset(out_ymin, kH, kW);
            std::memset(out_ymax, 0, kW);
        }
        if (out_any) *out_any = false;
        if (y_begin < 0) y_begin = 0;
        if (y_end > kH) y_end = kH;
        if (y_begin >= y_end) return;

        const int blur_len = plan.blur_len;
        const int core_len = plan.core_len;

        uint16_t src_buf[kW + 66];
        std::memset(&src_buf[kW], 0, 66U * sizeof(uint16_t));
        bool any_written = false;

        for (int y = y_begin; y < y_end; ++y) {
            lv_color_t *const row = &buf_[y * kW];
            int first_x = 0, last_x = 0;
            if (!find_row_span(row, first_x, last_x)) {
                if (out_row_active) out_row_active[y] = 0U;
                continue;
            }

            const int out_lo = (first_x > blur_len) ? (first_x - blur_len) : 0;
            const int out_hi = last_x;
            const int copy_hi = (last_x + blur_len < kW) ? (last_x + blur_len) : (kW - 1);
            std::memcpy(&src_buf[out_lo], &row[out_lo],
                        static_cast<size_t>(copy_hi - out_lo + 1) * sizeof(uint16_t));

            uint32_t t_rb = 0U, t_g = 0U;
            uint32_t c_rb = 0U, c_g = 0U;
            int pre_hi = out_lo + blur_len - 1;
            if (pre_hi > last_x) pre_hi = last_x;
            int core_hi = out_lo + core_len - 1;
            if (core_hi > last_x) core_hi = last_x;
            for (int kx = first_x; kx <= pre_hi; ++kx) {
                const uint16_t sv = src_buf[kx];
                if (sv != 0U) {
                    const uint32_t rb = (static_cast<uint32_t>(sv & 0xF800U) << 5) | (sv & 0x001FU);
                    const uint32_t g = (sv >> 5) & 0x3FU;
                    t_rb += rb;
                    t_g += g;
                    if (kx <= core_hi) {
                        c_rb += rb;
                        c_g += g;
                    }
                }
            }

            bool row_out_lit = false;
            bool dirty = true;
            uint16_t cur_out = 0U;
            bool in_run = false;
            int run_lo = 0;
            const uint8_t y8 = static_cast<uint8_t>(y);
            auto flush_run = [&](int end_x) {
                if (kTrackBounds && in_run) {
                    uint8_t *ymn = &out_ymin[run_lo];
                    const int n = end_x - run_lo;
                    for (int k = 0; k < n; ++k) {
                        if (y8 < ymn[k]) ymn[k] = y8;
                    }
                    std::memset(&out_ymax[run_lo], y8, static_cast<size_t>(n));
                    in_run = false;
                }
            };

            const uint16_t *pt_in = &src_buf[out_lo + blur_len];
            const uint16_t *pc_in = &src_buf[out_lo + core_len];
            const uint16_t *p_out = &src_buf[out_lo];
            lv_color_t *dst = &row[out_lo];

            for (int ox = out_lo; ox <= out_hi; ) {
                if ((t_rb | t_g) == 0U && *pt_in == 0U) {
                    flush_run(ox);
                    do {
                        ++ox;
                        ++pt_in;
                    } while (ox <= out_hi && *pt_in == 0U);
                    if (ox > out_hi) break;
                    pc_in = &src_buf[ox + core_len];
                    p_out = &src_buf[ox];
                    dst = &row[ox];
                    dirty = true;
                    cur_out = 0U;
                }

                const uint16_t sv_t = *pt_in;
                if (HUD_UNLIKELY(sv_t != 0U)) {
                    t_rb += (static_cast<uint32_t>(sv_t & 0xF800U) << 5) | (sv_t & 0x001FU);
                    t_g += (sv_t >> 5) & 0x3FU;
                    dirty = true;
                }
                const uint16_t sv_c = *pc_in;
                if (HUD_UNLIKELY(sv_c != 0U)) {
                    c_rb += (static_cast<uint32_t>(sv_c & 0xF800U) << 5) | (sv_c & 0x001FU);
                    c_g += (sv_c >> 5) & 0x3FU;
                    dirty = true;
                }
                if (HUD_UNLIKELY(dirty)) {
                    cur_out = eval_blur_px(plan, t_rb, t_g, c_rb, c_g);
                    dirty = false;
                }
                dst->full = cur_out;
                if (HUD_UNLIKELY(cur_out != 0U)) {
                    row_out_lit = true;
                    if (kTrackBounds && !in_run) {
                        run_lo = ox;
                        in_run = true;
                    }
                } else {
                    flush_run(ox);
                }
                const uint16_t sv_0 = *p_out;
                if (HUD_UNLIKELY(sv_0 != 0U)) {
                    const uint32_t rb0 = (static_cast<uint32_t>(sv_0 & 0xF800U) << 5) | (sv_0 & 0x001FU);
                    const uint32_t g0 = (sv_0 >> 5) & 0x3FU;
                    t_rb -= rb0;
                    t_g -= g0;
                    c_rb -= rb0;
                    c_g -= g0;
                    dirty = true;
                }
                ++ox;
                ++pt_in;
                ++pc_in;
                ++p_out;
                ++dst;
            }
            flush_run(out_hi + 1);
            if (out_row_active) out_row_active[y] = row_out_lit ? 1U : 0U;
            if (row_out_lit) any_written = true;
        }
        if (out_any) *out_any = any_written;
    }

#if defined(__GNUC__)
    __attribute__((noinline))
#endif
    void blur_horiz_plan_neg(const BlurPlan &plan, int y_begin, int y_end,
                             uint8_t *out_ymin, uint8_t *out_ymax,
                             uint8_t *out_row_active, bool *out_any)
    {
        const bool track_bounds = (out_ymin != nullptr && out_ymax != nullptr);
        if (track_bounds) {
            std::memset(out_ymin, kH, kW);
            std::memset(out_ymax, 0, kW);
        }
        if (out_any) *out_any = false;
        if (y_begin < 0) y_begin = 0;
        if (y_end > kH) y_end = kH;
        if (y_begin >= y_end) return;

        const int blur_len = plan.blur_len;
        const int core_len = plan.core_len;
        const uint32_t max_cr = plan.max_cr;
        const uint32_t max_cg = plan.max_cg;
        const uint32_t max_tr = plan.max_tr;
        const uint32_t max_tg = plan.max_tg;
        const uint8_t *const core_lut = plan.core_lut;
        const uint8_t *const tr_lut = plan.tr_lut;

        uint16_t src_buf[kW + 66];
        std::memset(src_buf, 0, 64U * sizeof(uint16_t));
        uint16_t *const src_seg = src_buf + 64;
        bool any_written = false;

        for (int y = y_begin; y < y_end; ++y) {
            lv_color_t *const row = &buf_[y * kW];
            int first_x = 0, last_x = 0;
            if (!find_row_span(row, first_x, last_x)) {
                if (out_row_active) out_row_active[y] = 0U;
                continue;
            }

            const int out_lo = first_x;
            int out_hi = last_x + blur_len;
            if (out_hi >= kW) out_hi = kW - 1;
            const int copy_lo = (first_x > blur_len) ? (first_x - blur_len) : 0;
            std::memcpy(&src_seg[copy_lo], &row[copy_lo],
                        static_cast<size_t>(out_hi - copy_lo + 1) * sizeof(uint16_t));

            uint32_t t_rb = 0U, t_g = 0U;
            uint32_t c_rb = 0U, c_g = 0U;
            int pre_lo = out_hi - blur_len + 1;
            if (pre_lo < first_x) pre_lo = first_x;
            int core_lo = out_hi - core_len + 1;
            if (core_lo < first_x) core_lo = first_x;
            for (int kx = pre_lo; kx <= last_x; ++kx) {
                const uint16_t sv = src_seg[kx];
                if (sv != 0U) {
                    const uint32_t rb = (static_cast<uint32_t>(sv & 0xF800U) << 5) | (sv & 0x001FU);
                    const uint32_t g = (sv >> 5) & 0x3FU;
                    t_rb += rb;
                    t_g += g;
                    if (kx >= core_lo) {
                        c_rb += rb;
                        c_g += g;
                    }
                }
            }

            bool row_out_lit = false;
            bool dirty = true;
            uint16_t cur_out = 0U;
            const uint16_t *pt_in = &src_seg[out_hi - blur_len];
            const uint16_t *pc_in = &src_seg[out_hi - core_len];
            const uint16_t *p_out = &src_seg[out_hi];
            lv_color_t *dst = &row[out_hi];

            for (int ox = out_hi; ox >= out_lo; ) {
                if ((t_rb | t_g) == 0U && *pt_in == 0U) {
                    do {
                        --ox;
                        --pt_in;
                    } while (ox >= out_lo && *pt_in == 0U);
                    if (ox < out_lo) break;
                    pc_in = &src_seg[ox - core_len];
                    p_out = &src_seg[ox];
                    dst = &row[ox];
                    dirty = true;
                    cur_out = 0U;
                }

                const uint16_t sv_t = *pt_in;
                if (sv_t != 0U) {
                    t_rb += (static_cast<uint32_t>(sv_t & 0xF800U) << 5) | (sv_t & 0x001FU);
                    t_g += (sv_t >> 5) & 0x3FU;
                    dirty = true;
                }
                const uint16_t sv_c = *pc_in;
                if (sv_c != 0U) {
                    c_rb += (static_cast<uint32_t>(sv_c & 0xF800U) << 5) | (sv_c & 0x001FU);
                    c_g += (sv_c >> 5) & 0x3FU;
                    dirty = true;
                }
                if (dirty) {
                    cur_out = eval_blur_px(plan, t_rb, t_g, c_rb, c_g);
                    dirty = false;
                }
                dst->full = cur_out;
                if (cur_out != 0U) {
                    row_out_lit = true;
                    if (track_bounds) {
                        if (y < out_ymin[ox]) out_ymin[ox] = static_cast<uint8_t>(y);
                        out_ymax[ox] = static_cast<uint8_t>(y);
                    }
                }
                const uint16_t sv_0 = *p_out;
                if (sv_0 != 0U) {
                    const uint32_t rb0 = (static_cast<uint32_t>(sv_0 & 0xF800U) << 5) | (sv_0 & 0x001FU);
                    const uint32_t g0 = (sv_0 >> 5) & 0x3FU;
                    t_rb -= rb0;
                    t_g -= g0;
                    c_rb -= rb0;
                    c_g -= g0;
                    dirty = true;
                }
                --ox;
                --pt_in;
                --pc_in;
                --p_out;
                --dst;
            }
            if (out_row_active) out_row_active[y] = row_out_lit ? 1U : 0U;
            if (row_out_lit) any_written = true;
        }
        if (out_any) *out_any = any_written;
    }

#if defined(__GNUC__)
    __attribute__((noinline))
#endif
    void blur_horiz_fallback_rows(int blur_len, int trail_dir, int y_begin, int y_end)
    {
        const int core_len = blur_len / 3;
        const uint32_t div_core = 1U + static_cast<uint32_t>(core_len / 5);
        const uint32_t div_trail = 1U + static_cast<uint32_t>(blur_len / 3);
        const bool fast_div = (div_trail <= 81U);
        constexpr uint32_t kRecShift = 20U;
        const uint32_t inv_core = fast_div ? (((1U << kRecShift) + div_core - 1U) / div_core) : 0U;
        const uint32_t inv_trail = fast_div ? (((1U << kRecShift) + div_trail - 1U) / div_trail) : 0U;
        const uint32_t max_cr = 31U * div_core;
        const uint32_t max_cg = 63U * div_core;
        const uint32_t max_tr = 40U * div_trail;
        const uint32_t max_tg = 81U * div_trail;
        static const uint8_t kTrail200[81] = {
            0,0,1,2,3,3,4,5,6,7,7,8,9,10,10,11,12,13,14,14,15,16,17,18,18,19,20,
            21,21,22,23,24,25,25,26,27,28,29,29,30,31,32,32,33,34,35,36,36,37,38,
            39,40,40,41,42,43,43,44,45,46,47,47,48,49,50,50,51,52,53,54,54,55,56,
            57,58,58,59,60,61,61,62
        };

        uint16_t pr[kW + 1];
        uint16_t pg[kW + 1];
        uint16_t pb[kW + 1];

        for (int y = y_begin; y < y_end; ++y) {
            lv_color_t *row = &buf_[y * kW];
            int first_x = kW;
            int last_x = -1;
            for (int x = 0; x < kW; ++x) {
                if (row[x].full != 0U) {
                    if (first_x == kW) first_x = x;
                    last_x = x;
                }
            }
            if (first_x >= kW) continue;

            int x_lo, x_hi;
            if (trail_dir >= 0) {
                x_lo = first_x - blur_len;
                if (x_lo < 0) x_lo = 0;
                x_hi = last_x;
            } else {
                x_lo = first_x;
                x_hi = last_x + blur_len;
                if (x_hi >= kW) x_hi = kW - 1;
            }

            std::memset(pr, 0, sizeof(uint16_t) * static_cast<size_t>(first_x + 1));
            std::memset(pg, 0, sizeof(uint16_t) * static_cast<size_t>(first_x + 1));
            std::memset(pb, 0, sizeof(uint16_t) * static_cast<size_t>(first_x + 1));
            uint16_t sr = 0, sg = 0, sb = 0;
            for (int x = first_x; x <= last_x; ++x) {
                const uint16_t sv = row[x].full;
                if (sv != 0U) {
                    sr += static_cast<uint16_t>((sv >> 11) & 0x1FU);
                    sg += static_cast<uint16_t>((sv >> 5) & 0x3FU);
                    sb += static_cast<uint16_t>(sv & 0x1FU);
                }
                pr[x + 1] = sr;
                pg[x + 1] = sg;
                pb[x + 1] = sb;
            }
            for (int x = last_x + 2; x <= kW; ++x) {
                pr[x] = sr;
                pg[x] = sg;
                pb[x] = sb;
            }

            for (int x = x_lo; x <= x_hi; ++x) {
                int tw0 = x + ((trail_dir >= 0) ? 0 : -blur_len);
                int tw1 = tw0 + blur_len + 1;
                int cw0 = x + ((trail_dir >= 0) ? 0 : -core_len);
                int cw1 = cw0 + core_len + 1;
                if (tw0 < 0) tw0 = 0;
                if (tw1 > kW) tw1 = kW;
                if (cw0 < 0) cw0 = 0;
                if (cw1 > kW) cw1 = kW;
                const uint32_t t_r = pr[tw1] - pr[tw0];
                const uint32_t t_g = pg[tw1] - pg[tw0];
                const uint32_t t_b = pb[tw1] - pb[tw0];
                if ((t_r | t_g | t_b) == 0U) {
                    row[x].full = 0U;
                    continue;
                }
                const uint32_t c_r = pr[cw1] - pr[cw0];
                const uint32_t c_g = pg[cw1] - pg[cw0];
                const uint32_t c_b = pb[cw1] - pb[cw0];
                uint16_t cr, cg, cb, tr, tg, tb;
                if (fast_div) {
                    cr = (c_r >= max_cr) ? 31U : static_cast<uint16_t>((c_r * inv_core) >> kRecShift);
                    cg = (c_g >= max_cg) ? 63U : static_cast<uint16_t>((c_g * inv_core) >> kRecShift);
                    cb = (c_b >= max_cr) ? 31U : static_cast<uint16_t>((c_b * inv_core) >> kRecShift);
                    tr = (t_r >= max_tr) ? 31U : kTrail200[(t_r * inv_trail) >> kRecShift];
                    tg = (t_g >= max_tg) ? 63U : kTrail200[(t_g * inv_trail) >> kRecShift];
                    tb = (t_b >= max_tr) ? 31U : kTrail200[(t_b * inv_trail) >> kRecShift];
                } else {
                    const uint32_t qcr = c_r / div_core;
                    const uint32_t qcg = c_g / div_core;
                    const uint32_t qcb = c_b / div_core;
                    cr = qcr > 31U ? 31U : static_cast<uint16_t>(qcr);
                    cg = qcg > 63U ? 63U : static_cast<uint16_t>(qcg);
                    cb = qcb > 31U ? 31U : static_cast<uint16_t>(qcb);
                    const uint32_t qtr = ((t_r / div_trail) * 200U) / 255U;
                    const uint32_t qtg = ((t_g / div_trail) * 200U) / 255U;
                    const uint32_t qtb = ((t_b / div_trail) * 200U) / 255U;
                    tr = qtr > 31U ? 31U : static_cast<uint16_t>(qtr);
                    tg = qtg > 63U ? 63U : static_cast<uint16_t>(qtg);
                    tb = qtb > 31U ? 31U : static_cast<uint16_t>(qtb);
                }
                const uint16_t mr = cr > tr ? cr : tr;
                const uint16_t mg = cg > tg ? cg : tg;
                const uint16_t mb = cb > tb ? cb : tb;
                row[x].full = static_cast<uint16_t>((mr << 11) | (mg << 5) | mb);
            }
        }
    }

#if defined(__GNUC__)
    __attribute__((noinline))
#endif
    static void aa_slope_64(int32_t dx, uint32_t udy, int32_t start_dx,
                            int32_t &q, int32_t &r, int32_t &step_q, int32_t &step_r,
                            bool need_start, bool need_step)
    {
        if (need_start) {
            const int64_t num0 = static_cast<int64_t>(udy) * static_cast<int64_t>(start_dx);
            q = static_cast<int32_t>(num0 / dx);
            r = static_cast<int32_t>(num0 % dx);
        }
        if (need_step) {
            const int64_t inc = static_cast<int64_t>(udy) << 8;
            step_q = static_cast<int32_t>(inc / dx);
            step_r = static_cast<int32_t>(inc % dx);
        }
    }

    struct AaLineCtx {
        int xa;
        int xb;
        int32_t dx;
        int32_t y_cur;
        int32_t r;
        int32_t s_step_q;
        int32_t step_r;
        int32_t s_carry;
        int maj_stride;
        int min_stride;
        int min_min;
        int min_max;
        int spans;
        uint8_t cr;
        uint8_t cg;
        uint8_t cb;
        bool steep;
        bool max_blend;
        bool interior;
    };

    HUD_IRAM HUD_NOINLINE
    void draw_line_aa_span3_max_interior(const AaLineCtx &ctx)
    {
        const int count = ctx.xb - ctx.xa + 1;
        const int32_t dx = ctx.dx;
        int32_t y_cur = ctx.y_cur;
        int32_t r = ctx.r;
        const int32_t s_step_q = ctx.s_step_q;
        const int32_t step_r = ctx.step_r;
        const int32_t s_carry = ctx.s_carry;
        const int maj_stride = ctx.maj_stride;
        const int min_stride = ctx.min_stride;
        const uint8_t cr = ctx.cr;
        const uint8_t cg = ctx.cg;
        const uint8_t cb = ctx.cb;

        lv_color_t *maj_ptr = buf_ + ctx.xa * maj_stride;
        for (int i = 0; i < count; ++i, maj_ptr += maj_stride) {
            const int minor = y_cur >> 8;
            const int frac = y_cur & 255;
            const int c0 = 255 - frac;
            const int c1 = frac;
            const uint8_t pr0 = aa_channel(cr, c0);
            const uint8_t pg0 = aa_channel(cg, c0);
            const uint8_t pb0 = aa_channel(cb, c0);
            const uint8_t pr1 = aa_channel(cr, c1);
            const uint8_t pg1 = aa_channel(cg, c1);
            const uint8_t pb1 = aa_channel(cb, c1);
            const uint8_t prm = pr0 > pr1 ? pr0 : pr1;
            const uint8_t pgm = pg0 > pg1 ? pg0 : pg1;
            const uint8_t pbm = pb0 > pb1 ? pb0 : pb1;
            const uint16_t pkm = static_cast<uint16_t>((prm << 11) | (pgm << 5) | pbm);
            lv_color_t *const p = maj_ptr + minor * min_stride;
            if (c0 > 0) {
                plot_max_packed(p - min_stride,
                                static_cast<uint16_t>((pr0 << 11) | (pg0 << 5) | pb0), pr0, pg0, pb0);
            }
            plot_max_packed(p, pkm, prm, pgm, pbm);
            plot_max_packed(p + min_stride, pkm, prm, pgm, pbm);
            if (c1 > 0) {
                plot_max_packed(p + 2 * min_stride,
                                static_cast<uint16_t>((pr1 << 11) | (pg1 << 5) | pb1), pr1, pg1, pb1);
            }
            y_cur += s_step_q;
            r += step_r;
            if (r >= dx) {
                r -= dx;
                y_cur += s_carry;
            }
        }
    }

    HUD_IRAM HUD_NOINLINE
    void draw_line_aa_span3_max_clipped(const AaLineCtx &ctx)
    {
        const int count = ctx.xb - ctx.xa + 1;
        const int32_t dx = ctx.dx;
        int32_t y_cur = ctx.y_cur;
        int32_t r = ctx.r;
        const int32_t s_step_q = ctx.s_step_q;
        const int32_t step_r = ctx.step_r;
        const int32_t s_carry = ctx.s_carry;
        const int maj_stride = ctx.maj_stride;
        const int min_stride = ctx.min_stride;
        const uint8_t cr = ctx.cr;
        const uint8_t cg = ctx.cg;
        const uint8_t cb = ctx.cb;
        const int min_min = ctx.min_min;
        const int min_max = ctx.min_max;

        lv_color_t *maj_ptr = buf_ + ctx.xa * maj_stride;
        for (int i = 0; i < count; ++i, maj_ptr += maj_stride) {
            const int minor = y_cur >> 8;
            const int frac = y_cur & 255;
            const int c0 = 255 - frac;
            const int c1 = frac;
            const uint8_t pr0 = aa_channel(cr, c0);
            const uint8_t pg0 = aa_channel(cg, c0);
            const uint8_t pb0 = aa_channel(cb, c0);
            const uint8_t pr1 = aa_channel(cr, c1);
            const uint8_t pg1 = aa_channel(cg, c1);
            const uint8_t pb1 = aa_channel(cb, c1);
            const uint8_t prm = pr0 > pr1 ? pr0 : pr1;
            const uint8_t pgm = pg0 > pg1 ? pg0 : pg1;
            const uint8_t pbm = pb0 > pb1 ? pb0 : pb1;
            const uint16_t pkm = static_cast<uint16_t>((prm << 11) | (pgm << 5) | pbm);
            lv_color_t *const p = maj_ptr + minor * min_stride;
            if (c0 > 0 && minor - 1 >= min_min && minor - 1 <= min_max) {
                plot_max_packed(p - min_stride,
                                static_cast<uint16_t>((pr0 << 11) | (pg0 << 5) | pb0), pr0, pg0, pb0);
            }
            if (minor >= min_min && minor <= min_max) {
                plot_max_packed(p, pkm, prm, pgm, pbm);
            }
            if (minor + 1 >= min_min && minor + 1 <= min_max) {
                plot_max_packed(p + min_stride, pkm, prm, pgm, pbm);
            }
            if (c1 > 0 && minor + 2 >= min_min && minor + 2 <= min_max) {
                plot_max_packed(p + 2 * min_stride,
                                static_cast<uint16_t>((pr1 << 11) | (pg1 << 5) | pb1), pr1, pg1, pb1);
            }
            y_cur += s_step_q;
            r += step_r;
            if (r >= dx) {
                r -= dx;
                y_cur += s_carry;
            }
        }
    }

    HUD_IRAM HUD_NOINLINE
    void draw_line_aa_span1_interior(const AaLineCtx &ctx)
    {
        const int count = ctx.xb - ctx.xa + 1;
        const int32_t dx = ctx.dx;
        int32_t y_cur = ctx.y_cur;
        int32_t r = ctx.r;
        const int32_t s_step_q = ctx.s_step_q;
        const int32_t step_r = ctx.step_r;
        const int32_t s_carry = ctx.s_carry;
        const int maj_stride = ctx.maj_stride;
        const int min_stride = ctx.min_stride;
        const uint8_t cr = ctx.cr;
        const uint8_t cg = ctx.cg;
        const uint8_t cb = ctx.cb;
        const bool max_blend = ctx.max_blend;

        lv_color_t *maj_ptr = buf_ + ctx.xa * maj_stride;
        for (int i = 0; i < count; ++i, maj_ptr += maj_stride) {
            const int minor = y_cur >> 8;
            const int frac = y_cur & 255;
            const int c0 = 255 - frac;
            lv_color_t *const dst = maj_ptr + minor * min_stride;
            if (c0 > 0) {
                const uint8_t pr = aa_channel(cr, c0);
                const uint8_t pg = aa_channel(cg, c0);
                const uint8_t pb = aa_channel(cb, c0);
                const uint16_t pk = static_cast<uint16_t>((pr << 11) | (pg << 5) | pb);
                if (max_blend) plot_max_packed(dst, pk, pr, pg, pb);
                else dst->full = pk;
            }
            if (frac > 0) {
                const uint8_t pr = aa_channel(cr, frac);
                const uint8_t pg = aa_channel(cg, frac);
                const uint8_t pb = aa_channel(cb, frac);
                const uint16_t pk = static_cast<uint16_t>((pr << 11) | (pg << 5) | pb);
                if (max_blend) plot_max_packed(dst + min_stride, pk, pr, pg, pb);
                else (dst + min_stride)->full = pk;
            }
            y_cur += s_step_q;
            r += step_r;
            if (r >= dx) {
                r -= dx;
                y_cur += s_carry;
            }
        }
    }

    HUD_IRAM HUD_NOINLINE
    void draw_line_aa_span1_clipped(const AaLineCtx &ctx)
    {
        const int count = ctx.xb - ctx.xa + 1;
        const int32_t dx = ctx.dx;
        int32_t y_cur = ctx.y_cur;
        int32_t r = ctx.r;
        const int32_t s_step_q = ctx.s_step_q;
        const int32_t step_r = ctx.step_r;
        const int32_t s_carry = ctx.s_carry;
        const int maj_stride = ctx.maj_stride;
        const int min_stride = ctx.min_stride;
        const uint8_t cr = ctx.cr;
        const uint8_t cg = ctx.cg;
        const uint8_t cb = ctx.cb;
        const bool max_blend = ctx.max_blend;
        const int min_min = ctx.min_min;
        const int min_max = ctx.min_max;

        lv_color_t *maj_ptr = buf_ + ctx.xa * maj_stride;
        for (int i = 0; i < count; ++i, maj_ptr += maj_stride) {
            const int minor = y_cur >> 8;
            const int frac = y_cur & 255;
            const int c0 = 255 - frac;
            if (c0 > 0 && minor >= min_min && minor <= min_max) {
                const uint8_t pr = aa_channel(cr, c0);
                const uint8_t pg = aa_channel(cg, c0);
                const uint8_t pb = aa_channel(cb, c0);
                const uint16_t pk = static_cast<uint16_t>((pr << 11) | (pg << 5) | pb);
                lv_color_t *const dst = maj_ptr + minor * min_stride;
                if (max_blend) plot_max_packed(dst, pk, pr, pg, pb);
                else dst->full = pk;
            }
            if (frac > 0 && minor + 1 >= min_min && minor + 1 <= min_max) {
                const uint8_t pr = aa_channel(cr, frac);
                const uint8_t pg = aa_channel(cg, frac);
                const uint8_t pb = aa_channel(cb, frac);
                const uint16_t pk = static_cast<uint16_t>((pr << 11) | (pg << 5) | pb);
                lv_color_t *const dst = maj_ptr + (minor + 1) * min_stride;
                if (max_blend) plot_max_packed(dst, pk, pr, pg, pb);
                else dst->full = pk;
            }
            y_cur += s_step_q;
            r += step_r;
            if (r >= dx) {
                r -= dx;
                y_cur += s_carry;
            }
        }
    }

    HUD_NOINLINE
    void draw_line_aa_generic(const AaLineCtx &ctx)
    {
        const int xa = ctx.xa;
        const int xb = ctx.xb;
        const int32_t dx = ctx.dx;
        int32_t y_cur = ctx.y_cur;
        int32_t r = ctx.r;
        const int32_t s_step_q = ctx.s_step_q;
        const int32_t step_r = ctx.step_r;
        const int32_t s_carry = ctx.s_carry;
        const bool steep = ctx.steep;
        const int min_min = ctx.min_min;
        const int min_max = ctx.min_max;
        const uint8_t cr = ctx.cr;
        const uint8_t cg = ctx.cg;
        const uint8_t cb = ctx.cb;
        const int spans = ctx.spans;
        const bool max_blend = ctx.max_blend;

        for (int major = xa; major <= xb; ++major) {
            for (int w = 0; w < spans; ++w) {
                const int32_t off = w * 256 - (spans - 1) * 128;
                const int32_t y8 = y_cur + off;
                const int minor = y8 >> 8;
                const int frac = y8 & 255;
                const int c0 = 255 - frac;
                if (c0 > 0 && minor >= min_min && minor <= min_max) {
                    const uint8_t pr = aa_channel(cr, c0);
                    const uint8_t pg = aa_channel(cg, c0);
                    const uint8_t pb = aa_channel(cb, c0);
                    const uint16_t pk = static_cast<uint16_t>((pr << 11) | (pg << 5) | pb);
                    const int px = steep ? minor : major;
                    const int py = steep ? major : minor;
                    lv_color_t *const dst = &buf_[py * kW + px];
                    if (max_blend) plot_max_packed(dst, pk, pr, pg, pb);
                    else dst->full = pk;
                }
                if (frac > 0 && minor + 1 >= min_min && minor + 1 <= min_max) {
                    const uint8_t pr = aa_channel(cr, frac);
                    const uint8_t pg = aa_channel(cg, frac);
                    const uint8_t pb = aa_channel(cb, frac);
                    const uint16_t pk = static_cast<uint16_t>((pr << 11) | (pg << 5) | pb);
                    const int px = steep ? (minor + 1) : major;
                    const int py = steep ? major : (minor + 1);
                    lv_color_t *const dst = &buf_[py * kW + px];
                    if (max_blend) plot_max_packed(dst, pk, pr, pg, pb);
                    else dst->full = pk;
                }
            }
            y_cur += s_step_q;
            r += step_r;
            if (r >= dx) {
                r -= dx;
                y_cur += s_carry;
            }
        }
    }

    bool init_aa_slope_ctx(int32_t x0, int32_t y0, int32_t x1, int32_t y1,
                           bool steep, int xa, int xb, int min_min, int min_max,
                           lv_color_t color, int spans, bool max_blend,
                           AaLineCtx &ctx, int &m_lo_out, int &m_hi_out) const
    {
        const int32_t dx = x1 - x0;
        const int32_t dy = y1 - y0;
        const uint32_t udx = static_cast<uint32_t>(dx);
        const uint32_t udy = static_cast<uint32_t>(dy >= 0 ? dy : -dy);
        const int32_t start_dx = (xa << 8) - x0;
        int32_t q = 0;
        int32_t r = 0;
        int32_t step_q = 0;
        int32_t step_r = 0;
        bool need_start_64 = false;
        bool need_step_64 = false;
        if (start_dx == 0) {
            q = 0;
            r = 0;
        } else if (start_dx > 0 && static_cast<uint32_t>(start_dx) <= 65535U && udy <= 65535U) {
            const uint32_t num32 = udy * static_cast<uint32_t>(start_dx);
            const uint32_t q32 = num32 / udx;
            q = static_cast<int32_t>(q32);
            r = static_cast<int32_t>(num32 - q32 * udx);
        } else {
            need_start_64 = true;
        }
        if (udy < (1U << 24)) {
            const uint32_t inc32 = udy << 8;
            const uint32_t sq32 = inc32 / udx;
            step_q = static_cast<int32_t>(sq32);
            step_r = static_cast<int32_t>(inc32 - sq32 * udx);
        } else {
            need_step_64 = true;
        }
        if (need_start_64 || need_step_64) {
            aa_slope_64(dx, udy, start_dx, q, r, step_q, step_r, need_start_64, need_step_64);
        }

        const int m_lo = ((dy >= 0) ? y0 : y1) >> 8;
        const int m_hi = ((dy >= 0) ? y1 : y0) >> 8;
        m_lo_out = m_lo;
        m_hi_out = m_hi;
        ctx = AaLineCtx{
            xa, xb, dx,
            (dy >= 0) ? (y0 + q) : (y0 - q), r,
            (dy >= 0) ? step_q : -step_q, step_r,
            (dy >= 0) ? 1 : -1,
            steep ? kW : 1, steep ? 1 : kW, min_min, min_max, spans,
            static_cast<uint8_t>(color.ch.red),
            static_cast<uint8_t>(color.ch.green),
            static_cast<uint8_t>(color.ch.blue),
            steep, max_blend,
            (spans == 3) ? (m_lo >= min_min + 1 && m_hi <= min_max - 2)
                         : (spans == 1 && m_lo >= min_min && m_hi <= min_max - 1)
        };
        return true;
    }

    void draw_line_aa_glow_pair(int x0i, int y0i, int x1i, int y1i,
                                lv_color_t halo, lv_color_t core, int core_width)
    {
        if (x0i == x1i || y0i == y1i) {
            draw_line_aa(x0i, y0i, x1i, y1i, halo, 3, true);
            draw_line_aa(x0i, y0i, x1i, y1i, core, core_width, false);
            return;
        }
        int32_t x0 = static_cast<int32_t>(x0i) << 8;
        int32_t y0 = static_cast<int32_t>(y0i) << 8;
        int32_t x1 = static_cast<int32_t>(x1i) << 8;
        int32_t y1 = static_cast<int32_t>(y1i) << 8;
        const bool steep = (y1 > y0 ? y1 - y0 : y0 - y1) > (x1 > x0 ? x1 - x0 : x0 - x1);
        if (steep) {
            int32_t t = x0; x0 = y0; y0 = t;
            t = x1; x1 = y1; y1 = t;
        }
        if (x0 > x1) {
            int32_t t = x0; x0 = x1; x1 = t;
            t = y0; y0 = y1; y1 = t;
        }
        const int maj_min = steep ? clip_y0_ : clip_x0_;
        const int maj_max = (steep ? clip_y1_ : clip_x1_) - 1;
        const int min_min = steep ? clip_x0_ : clip_y0_;
        const int min_max = (steep ? clip_x1_ : clip_y1_) - 1;
        if (maj_min > maj_max || min_min > min_max) return;

        int xa = (x0 + 255) >> 8;
        int xb = x1 >> 8;
        if (xa < maj_min) xa = maj_min;
        if (xb > maj_max) xb = maj_max;
        if (xa > xb) return;

        AaLineCtx ctx{};
        int m_lo = 0, m_hi = 0;
        init_aa_slope_ctx(x0, y0, x1, y1, steep, xa, xb, min_min, min_max,
                          halo, 3, true, ctx, m_lo, m_hi);
        if (ctx.interior) draw_line_aa_span3_max_interior(ctx);
        else draw_line_aa_span3_max_clipped(ctx);

        const int core_spans = core_width < 1 ? 1 : core_width;
        ctx.cr = static_cast<uint8_t>(core.ch.red);
        ctx.cg = static_cast<uint8_t>(core.ch.green);
        ctx.cb = static_cast<uint8_t>(core.ch.blue);
        ctx.spans = core_spans;
        ctx.max_blend = false;
        ctx.interior = (core_spans == 1 && m_lo >= min_min && m_hi <= min_max - 1);
        if (core_spans == 1) {
            if (ctx.interior) draw_line_aa_span1_interior(ctx);
            else draw_line_aa_span1_clipped(ctx);
        } else {
            draw_line_aa_generic(ctx);
        }
    }

    void draw_line_aa_fixed(int32_t x0, int32_t y0, int32_t x1, int32_t y1,
                            lv_color_t color, int width, bool max_blend)
    {
        const bool steep = (y1 > y0 ? y1 - y0 : y0 - y1) > (x1 > x0 ? x1 - x0 : x0 - x1);
        if (steep) {
            int32_t t = x0; x0 = y0; y0 = t;
            t = x1; x1 = y1; y1 = t;
        }
        if (x0 > x1) {
            int32_t t = x0; x0 = x1; x1 = t;
            t = y0; y0 = y1; y1 = t;
        }
        const int32_t dx = x1 - x0;
        const int32_t dy = y1 - y0;
        if (dx == 0 && dy == 0) {
            const int px = steep ? (y0 >> 8) : (x0 >> 8);
            const int py = steep ? (x0 >> 8) : (y0 >> 8);
            if (px >= clip_x0_ && px < clip_x1_ && py >= clip_y0_ && py < clip_y1_) {
                set_px(px, py, color);
            }
            return;
        }

        const int maj_min = steep ? clip_y0_ : clip_x0_;
        const int maj_max = (steep ? clip_y1_ : clip_x1_) - 1;
        const int min_min = steep ? clip_x0_ : clip_y0_;
        const int min_max = (steep ? clip_x1_ : clip_y1_) - 1;
        if (maj_min > maj_max || min_min > min_max) return;

        int xa = (x0 + 255) >> 8;
        int xb = x1 >> 8;
        if (xa < maj_min) xa = maj_min;
        if (xb > maj_max) xb = maj_max;
        if (xa > xb) return;

        const uint8_t cr = color.ch.red;
        const uint8_t cg = color.ch.green;
        const uint8_t cb = color.ch.blue;
        const int spans = width < 1 ? 1 : width;

        if (dy == 0) {
            const int minor = y0 >> 8;
            const int frac = y0 & 255;
            if (frac == 0) {
                if (spans == 1) {
                    if (minor >= min_min && minor <= min_max) {
                        if (!steep) {
                            if (max_blend) draw_hline_max(xa, xb, minor, color);
                            else draw_hline(xa, xb, minor, color);
                        } else {
                            if (max_blend) draw_vline_max(minor, xa, xb, color);
                            else draw_vline(minor, xa, xb, color);
                        }
                    }
                    return;
                }
                if (spans == 3 && max_blend) {
                    for (int m = minor - 1; m <= minor + 1; ++m) {
                        if (m < min_min || m > min_max) continue;
                        if (!steep) draw_hline_max(xa, xb, m, color);
                        else draw_vline_max(m, xa, xb, color);
                    }
                    return;
                }
            }
            const int maj_stride = steep ? kW : 1;
            const int min_stride = steep ? 1 : kW;
            if (spans == 3 && max_blend) {
                const int c0 = 255 - frac;
                const int c1 = frac;
                const uint8_t pr0 = aa_channel(cr, c0);
                const uint8_t pg0 = aa_channel(cg, c0);
                const uint8_t pb0 = aa_channel(cb, c0);
                const uint8_t pr1 = aa_channel(cr, c1);
                const uint8_t pg1 = aa_channel(cg, c1);
                const uint8_t pb1 = aa_channel(cb, c1);
                const uint8_t prm = pr0 > pr1 ? pr0 : pr1;
                const uint8_t pgm = pg0 > pg1 ? pg0 : pg1;
                const uint8_t pbm = pb0 > pb1 ? pb0 : pb1;
                const uint16_t pk0 = static_cast<uint16_t>((pr0 << 11) | (pg0 << 5) | pb0);
                const uint16_t pkm = static_cast<uint16_t>((prm << 11) | (pgm << 5) | pbm);
                const uint16_t pk1 = static_cast<uint16_t>((pr1 << 11) | (pg1 << 5) | pb1);
                lv_color_t *p = buf_ + xa * maj_stride + minor * min_stride;
                for (int major = xa; major <= xb; ++major, p += maj_stride) {
                    if (c0 > 0 && minor - 1 >= min_min && minor - 1 <= min_max) plot_max_packed(p - min_stride, pk0, pr0, pg0, pb0);
                    if (minor >= min_min && minor <= min_max) plot_max_packed(p, pkm, prm, pgm, pbm);
                    if (minor + 1 >= min_min && minor + 1 <= min_max) plot_max_packed(p + min_stride, pkm, prm, pgm, pbm);
                    if (c1 > 0 && minor + 2 >= min_min && minor + 2 <= min_max) plot_max_packed(p + 2 * min_stride, pk1, pr1, pg1, pb1);
                }
                return;
            }
            if (spans == 1) {
                const int c0 = 255 - frac;
                const int c1 = frac;
                const uint8_t pr0 = aa_channel(cr, c0);
                const uint8_t pg0 = aa_channel(cg, c0);
                const uint8_t pb0 = aa_channel(cb, c0);
                const uint8_t pr1 = aa_channel(cr, c1);
                const uint8_t pg1 = aa_channel(cg, c1);
                const uint8_t pb1 = aa_channel(cb, c1);
                const uint16_t pk0 = static_cast<uint16_t>((pr0 << 11) | (pg0 << 5) | pb0);
                const uint16_t pk1 = static_cast<uint16_t>((pr1 << 11) | (pg1 << 5) | pb1);
                lv_color_t *p = buf_ + xa * maj_stride + minor * min_stride;
                for (int major = xa; major <= xb; ++major, p += maj_stride) {
                    if (c0 > 0 && minor >= min_min && minor <= min_max) {
                        if (max_blend) plot_max_packed(p, pk0, pr0, pg0, pb0);
                        else p->full = pk0;
                    }
                    if (c1 > 0 && minor + 1 >= min_min && minor + 1 <= min_max) {
                        if (max_blend) plot_max_packed(p + min_stride, pk1, pr1, pg1, pb1);
                        else (p + min_stride)->full = pk1;
                    }
                }
                return;
            }
        }

        AaLineCtx ctx{};
        int m_lo = 0, m_hi = 0;
        init_aa_slope_ctx(x0, y0, x1, y1, steep, xa, xb, min_min, min_max,
                          color, spans, max_blend, ctx, m_lo, m_hi);
        if (spans == 3 && max_blend) {
            if (ctx.interior) draw_line_aa_span3_max_interior(ctx);
            else draw_line_aa_span3_max_clipped(ctx);
        } else if (spans == 1) {
            if (ctx.interior) draw_line_aa_span1_interior(ctx);
            else draw_line_aa_span1_clipped(ctx);
        } else {
            draw_line_aa_generic(ctx);
        }
    }

    template <bool kMaxBlend, bool kOpaque>
    HUD_IRAM HUD_NOINLINE
    void cyl_warp_col(const CylPlan &plan, int x, int sy_min, int sy_max)
    {
        const lv_color_t *const src_sx = plan.src + plan.col_sx[x];
        lv_color_t *const dst_x = buf_ + x;
        const int yinv = static_cast<int>(plan.col_yinv_fp[x]);
        const int y_step = yinv - 256;
        const uint32_t eff_mul = kOpaque ? 65536U : plan.col_eff_mul[x];

        if (sy_max >= 67) {
            const int k_lo = (sy_min <= 67) ? 0 : cyl_div_yinv((sy_min - 67) * 256 - 128 + yinv - 1, yinv);
            int k_hi = cyl_div_yinv((sy_max - 67) * 256 + 127, yinv);
            if (k_hi > 67) k_hi = 67;
            if (k_lo <= k_hi) {
                const int acc0 = 128 + k_lo * yinv;
                const int sy0 = 67 + (acc0 >> 8);
                int frac = acc0 & 255;
                const lv_color_t *src_p = src_sx + sy0 * kW;
                lv_color_t *dst_p = dst_x + (67 + k_lo) * kW;
                const int count = k_hi - k_lo + 1;
                for (int i = 0; i < count; ++i) {
                    const uint16_t sv = src_p->full;
                    if (HUD_UNLIKELY(sv != 0U)) {
                        uint16_t v = sv;
                        uint32_t r = (sv >> 11) & 0x1FU;
                        uint32_t g = (sv >> 5) & 0x3FU;
                        uint32_t b = sv & 0x1FU;
                        if (!kOpaque) {
                            r = (r * eff_mul) >> 16;
                            g = (g * eff_mul) >> 16;
                            b = (b * eff_mul) >> 16;
                            v = static_cast<uint16_t>((r << 11) | (g << 5) | b);
                        }
                        if (!kMaxBlend) {
                            dst_p->full = v;
                        } else if (v != 0U) {
                            plot_max_packed(dst_p, v, r, g, b);
                        }
                    }
                    dst_p += kW;
                    frac += y_step;
                    src_p += kW;
                    if (frac >= 256) {
                        frac -= 256;
                        src_p += kW;
                    }
                }
            }
        }
        if (sy_min <= 66) {
            int k_lo = 0;
            if (sy_max < 66) {
                k_lo = cyl_div_yinv((67 - sy_max) * 256 - 128 + yinv - 1, yinv) - 1;
                if (k_lo < 0) k_lo = 0;
            }
            const int kp1_hi = cyl_div_yinv((67 - sy_min) * 256 + 127, yinv);
            int k_hi = kp1_hi - 1;
            if (k_hi > 66) k_hi = 66;
            if (k_lo <= k_hi) {
                const int acc0 = 128 + (k_lo + 1) * yinv;
                const int sy0 = 67 - (acc0 >> 8);
                int frac = acc0 & 255;
                const lv_color_t *src_p = src_sx + sy0 * kW;
                lv_color_t *dst_p = dst_x + (66 - k_lo) * kW;
                const int count = k_hi - k_lo + 1;
                for (int i = 0; i < count; ++i) {
                    const uint16_t sv = src_p->full;
                    if (HUD_UNLIKELY(sv != 0U)) {
                        uint16_t v = sv;
                        uint32_t r = (sv >> 11) & 0x1FU;
                        uint32_t g = (sv >> 5) & 0x3FU;
                        uint32_t b = sv & 0x1FU;
                        if (!kOpaque) {
                            r = (r * eff_mul) >> 16;
                            g = (g * eff_mul) >> 16;
                            b = (b * eff_mul) >> 16;
                            v = static_cast<uint16_t>((r << 11) | (g << 5) | b);
                        }
                        if (!kMaxBlend) {
                            dst_p->full = v;
                        } else if (v != 0U) {
                            plot_max_packed(dst_p, v, r, g, b);
                        }
                    }
                    dst_p -= kW;
                    frac += y_step;
                    src_p -= kW;
                    if (frac >= 256) {
                        frac -= 256;
                        src_p -= kW;
                    }
                }
            }
        }
    }

    template <bool kMaxBlend, bool kHasVbloom, bool kHasChroma>
    HUD_IRAM HUD_NOINLINE
    void cyl_eval_px(const CylPlan &plan, uint32_t eff_mul,
                     uint16_t sv, uint16_t uv, uint16_t dv, uint16_t gv,
                     lv_color_t *dst_p)
    {
        uint32_t r = 0U, g = 0U, b = 0U;
        if (sv != 0U) {
            r = (sv >> 11) & 0x1FU;
            g = (sv >> 5) & 0x3FU;
            b = sv & 0x1FU;
            if (kHasVbloom) {
                if (uv == sv) uv = 0U;
                if (dv == sv) dv = 0U;
            }
        }
        if (kHasVbloom && (uv | dv) != 0U) {
            uint32_t vr = 0U, vg = 0U, vb = 0U;
            if (uv == dv) {
                vr = (uv >> 11) & 0x1FU;
                vg = (uv >> 5) & 0x3FU;
                vb = uv & 0x1FU;
            } else {
                if (uv != 0U) {
                    vr = (uv >> 11) & 0x1FU;
                    vg = (uv >> 5) & 0x3FU;
                    vb = uv & 0x1FU;
                }
                if (dv != 0U) {
                    const uint32_t dr = (dv >> 11) & 0x1FU;
                    const uint32_t dg = (dv >> 5) & 0x3FU;
                    const uint32_t db = dv & 0x1FU;
                    if (dr > vr) vr = dr;
                    if (dg > vg) vg = dg;
                    if (db > vb) vb = db;
                }
            }
            const uint8_t *const vb_lut = plan.vb_lut;
            const uint32_t br = vb_lut[vr];
            const uint32_t bg = vb_lut[vg];
            const uint32_t bb = vb_lut[vb];
            if (br > r) r = br;
            if (bg > g) g = bg;
            if (bb > b) b = bb;
        }
        if (kHasChroma && gv != 0U) {
            const uint32_t lum_sum = ((gv >> 11) & 0x1FU) + (((gv >> 5) & 0x3FU) >> 1) + (gv & 0x1FU);
            const uint32_t lum = (lum_sum * 21846U) >> 16;
            const uint16_t cv = plan.chr_565[lum];
            const uint32_t cr = (cv >> 11) & 0x1FU;
            const uint32_t cg = (cv >> 5) & 0x3FU;
            const uint32_t cb = cv & 0x1FU;
            if (cr > r) r = cr;
            if (cg > g) g = cg;
            if (cb > b) b = cb;
        }
        if ((r | g | b) != 0U) {
            if (eff_mul < 65536U) {
                r = (r * eff_mul) >> 16;
                g = (g * eff_mul) >> 16;
                b = (b * eff_mul) >> 16;
            }
            const uint16_t v = static_cast<uint16_t>((r << 11) | (g << 5) | b);
            if (!kMaxBlend) {
                dst_p->full = v;
            } else if (v != 0U) {
                plot_max_packed(dst_p, v, r, g, b);
            }
        }
    }

    template <bool kMaxBlend, bool kHasVbloom, bool kHasChroma>
    HUD_IRAM HUD_NOINLINE
    void cyl_project_col(const CylPlan &plan, int x, int sy_min, int sy_max)
    {
        const lv_color_t *const src_sx = plan.src + plan.col_sx[x];
        const lv_color_t *const src_gsx = kHasChroma ? (plan.src + plan.col_gsx[x]) : nullptr;
        lv_color_t *const dst_x = buf_ + x;
        const int yinv = static_cast<int>(plan.col_yinv_fp[x]);
        const int y_step = yinv - 256;
        const uint32_t eff_mul = plan.col_eff_mul[x];
        const bool padded_src = plan.padded_src;

        if (sy_max >= 67) {
            const int k_lo = (sy_min <= 67) ? 0 : cyl_div_yinv((sy_min - 67) * 256 - 128 + yinv - 1, yinv);
            int k_hi = cyl_div_yinv((sy_max - 67) * 256 + 127, yinv);
            if (k_hi > 67) k_hi = 67;
            if (k_lo <= k_hi) {
                const int acc0 = 128 + k_lo * yinv;
                int sy = 67 + (acc0 >> 8);
                int frac = acc0 & 255;
                const lv_color_t *src_p = src_sx + sy * kW;
                const lv_color_t *gsx_p = kHasChroma ? (src_gsx + sy * kW) : nullptr;
                lv_color_t *dst_p = dst_x + (67 + k_lo) * kW;
                const int count = k_hi - k_lo + 1;
                if (padded_src || !kHasVbloom) {
                    for (int i = 0; i < count; ++i) {
                        const uint16_t sv = src_p->full;
                        const uint16_t uv = kHasVbloom ? src_p[-kW].full : 0U;
                        const uint16_t dv = kHasVbloom ? src_p[kW].full : 0U;
                        const uint16_t gv = kHasChroma ? gsx_p->full : 0U;
                        if (HUD_UNLIKELY((sv | uv | dv | gv) != 0U)) {
                            cyl_eval_px<kMaxBlend, kHasVbloom, kHasChroma>(plan, eff_mul, sv, uv, dv, gv, dst_p);
                        }
                        dst_p += kW;
                        frac += y_step;
                        src_p += kW;
                        if (kHasChroma) gsx_p += kW;
                        if (frac >= 256) {
                            frac -= 256;
                            src_p += kW;
                            if (kHasChroma) gsx_p += kW;
                        }
                    }
                } else {
                    for (int i = 0; i < count; ++i) {
                        const uint16_t sv = src_p->full;
                        const uint16_t uv = (sy > 0) ? src_p[-kW].full : 0U;
                        const uint16_t dv = (sy + 1 < kH) ? src_p[kW].full : 0U;
                        const uint16_t gv = kHasChroma ? gsx_p->full : 0U;
                        if (HUD_UNLIKELY((sv | uv | dv | gv) != 0U)) {
                            cyl_eval_px<kMaxBlend, kHasVbloom, kHasChroma>(plan, eff_mul, sv, uv, dv, gv, dst_p);
                        }
                        dst_p += kW;
                        frac += y_step;
                        src_p += kW;
                        if (kHasChroma) gsx_p += kW;
                        int step = 1;
                        if (frac >= 256) {
                            frac -= 256;
                            src_p += kW;
                            if (kHasChroma) gsx_p += kW;
                            step = 2;
                        }
                        sy += step;
                    }
                }
            }
        }
        if (sy_min <= 66) {
            int k_lo = 0;
            if (sy_max < 66) {
                k_lo = cyl_div_yinv((67 - sy_max) * 256 - 128 + yinv - 1, yinv) - 1;
                if (k_lo < 0) k_lo = 0;
            }
            const int kp1_hi = cyl_div_yinv((67 - sy_min) * 256 + 127, yinv);
            int k_hi = kp1_hi - 1;
            if (k_hi > 66) k_hi = 66;
            if (k_lo <= k_hi) {
                const int acc0 = 128 + (k_lo + 1) * yinv;
                int sy = 67 - (acc0 >> 8);
                int frac = acc0 & 255;
                const lv_color_t *src_p = src_sx + sy * kW;
                const lv_color_t *gsx_p = kHasChroma ? (src_gsx + sy * kW) : nullptr;
                lv_color_t *dst_p = dst_x + (66 - k_lo) * kW;
                const int count = k_hi - k_lo + 1;
                if (padded_src || !kHasVbloom) {
                    for (int i = 0; i < count; ++i) {
                        const uint16_t sv = src_p->full;
                        const uint16_t uv = kHasVbloom ? src_p[-kW].full : 0U;
                        const uint16_t dv = kHasVbloom ? src_p[kW].full : 0U;
                        const uint16_t gv = kHasChroma ? gsx_p->full : 0U;
                        if (HUD_UNLIKELY((sv | uv | dv | gv) != 0U)) {
                            cyl_eval_px<kMaxBlend, kHasVbloom, kHasChroma>(plan, eff_mul, sv, uv, dv, gv, dst_p);
                        }
                        dst_p -= kW;
                        frac += y_step;
                        src_p -= kW;
                        if (kHasChroma) gsx_p -= kW;
                        if (frac >= 256) {
                            frac -= 256;
                            src_p -= kW;
                            if (kHasChroma) gsx_p -= kW;
                        }
                    }
                } else {
                    for (int i = 0; i < count; ++i) {
                        const uint16_t sv = src_p->full;
                        const uint16_t uv = (sy > 0) ? src_p[-kW].full : 0U;
                        const uint16_t dv = (sy + 1 < kH) ? src_p[kW].full : 0U;
                        const uint16_t gv = kHasChroma ? gsx_p->full : 0U;
                        if (HUD_UNLIKELY((sv | uv | dv | gv) != 0U)) {
                            cyl_eval_px<kMaxBlend, kHasVbloom, kHasChroma>(plan, eff_mul, sv, uv, dv, gv, dst_p);
                        }
                        dst_p -= kW;
                        frac += y_step;
                        src_p -= kW;
                        if (kHasChroma) gsx_p -= kW;
                        int step = 1;
                        if (frac >= 256) {
                            frac -= 256;
                            src_p -= kW;
                            if (kHasChroma) gsx_p -= kW;
                            step = 2;
                        }
                        sy -= step;
                    }
                }
            }
        }
    }

    HUD_NOINLINE
    void cyl_eval_px_flash(const CylPlan &plan, uint32_t eff_mul, bool use_vbloom, bool has_gsx,
                           uint16_t sv, uint16_t uv, uint16_t dv, uint16_t gv, lv_color_t *dst_p)
    {
        uint32_t r = 0U, g = 0U, b = 0U;
        if (sv != 0U) {
            r = (sv >> 11) & 0x1FU;
            g = (sv >> 5) & 0x3FU;
            b = sv & 0x1FU;
            if (use_vbloom) {
                if (uv == sv) uv = 0U;
                if (dv == sv) dv = 0U;
            }
        }
        if (use_vbloom && (uv | dv) != 0U) {
            uint32_t vr = 0U, vg = 0U, vb = 0U;
            if (uv == dv) {
                vr = (uv >> 11) & 0x1FU;
                vg = (uv >> 5) & 0x3FU;
                vb = uv & 0x1FU;
            } else {
                if (uv != 0U) {
                    vr = (uv >> 11) & 0x1FU;
                    vg = (uv >> 5) & 0x3FU;
                    vb = uv & 0x1FU;
                }
                if (dv != 0U) {
                    const uint32_t dr = (dv >> 11) & 0x1FU;
                    const uint32_t dg = (dv >> 5) & 0x3FU;
                    const uint32_t db = dv & 0x1FU;
                    if (dr > vr) vr = dr;
                    if (dg > vg) vg = dg;
                    if (db > vb) vb = db;
                }
            }
            const uint8_t *const vb_lut = plan.vb_lut;
            const uint32_t br = vb_lut[vr];
            const uint32_t bg = vb_lut[vg];
            const uint32_t bb = vb_lut[vb];
            if (br > r) r = br;
            if (bg > g) g = bg;
            if (bb > b) b = bb;
        }
        if (has_gsx && gv != 0U) {
            const uint32_t lum_sum = ((gv >> 11) & 0x1FU) + (((gv >> 5) & 0x3FU) >> 1) + (gv & 0x1FU);
            const uint32_t lum = (lum_sum * 21846U) >> 16;
            const uint16_t cv = plan.chr_565[lum];
            const uint32_t cr = (cv >> 11) & 0x1FU;
            const uint32_t cg = (cv >> 5) & 0x3FU;
            const uint32_t cb = cv & 0x1FU;
            if (cr > r) r = cr;
            if (cg > g) g = cg;
            if (cb > b) b = cb;
        }
        if ((r | g | b) != 0U) {
            r = plan.wf_r[r];
            g = plan.wf_g[g];
            b = plan.wf_r[b];
            if (eff_mul < 65536U) {
                r = (r * eff_mul) >> 16;
                g = (g * eff_mul) >> 16;
                b = (b * eff_mul) >> 16;
            }
            const uint16_t v = static_cast<uint16_t>((r << 11) | (g << 5) | b);
            if (!plan.max_blend) {
                dst_p->full = v;
            } else if (v != 0U) {
                plot_max_packed(dst_p, v, r, g, b);
            }
        }
    }

    HUD_NOINLINE
    void cyl_project_col_flash(const CylPlan &plan, int x, int sy_min, int sy_max,
                               bool use_vbloom, bool has_gsx)
    {
        const lv_color_t *const src_sx = plan.src + plan.col_sx[x];
        const lv_color_t *const src_gsx = has_gsx ? (plan.src + plan.col_gsx[x]) : nullptr;
        lv_color_t *const dst_x = buf_ + x;
        const int yinv = static_cast<int>(plan.col_yinv_fp[x]);
        const int y_step = yinv - 256;
        const uint32_t eff_mul = plan.col_eff_mul[x];
        const uint8_t *const row_active = plan.row_active;
        const bool padded_src = plan.padded_src;

        if (sy_max >= 67) {
            const int k_lo = (sy_min <= 67) ? 0 : cyl_div_yinv((sy_min - 67) * 256 - 128 + yinv - 1, yinv);
            int k_hi = cyl_div_yinv((sy_max - 67) * 256 + 127, yinv);
            if (k_hi > 67) k_hi = 67;
            if (k_lo <= k_hi) {
                const int acc0 = 128 + k_lo * yinv;
                int sy = 67 + (acc0 >> 8);
                int frac = acc0 & 255;
                const lv_color_t *src_p = src_sx + sy * kW;
                const lv_color_t *gsx_p = has_gsx ? (src_gsx + sy * kW) : nullptr;
                lv_color_t *dst_p = dst_x + (67 + k_lo) * kW;
                const int count = k_hi - k_lo + 1;
                for (int i = 0; i < count; ++i) {
                    if (row_active[sy]) {
                        const uint16_t sv = src_p->full;
                        const uint16_t uv = use_vbloom ? ((padded_src || sy > 0) ? src_p[-kW].full : 0U) : 0U;
                        const uint16_t dv = use_vbloom ? ((padded_src || sy + 1 < kH) ? src_p[kW].full : 0U) : 0U;
                        const uint16_t gv = has_gsx ? gsx_p->full : 0U;
                        if (HUD_UNLIKELY((sv | uv | dv | gv) != 0U)) {
                            cyl_eval_px_flash(plan, eff_mul, use_vbloom, has_gsx, sv, uv, dv, gv, dst_p);
                        }
                    }
                    dst_p += kW;
                    frac += y_step;
                    src_p += kW;
                    if (has_gsx) gsx_p += kW;
                    int step = 1;
                    if (frac >= 256) {
                        frac -= 256;
                        src_p += kW;
                        if (has_gsx) gsx_p += kW;
                        step = 2;
                    }
                    sy += step;
                }
            }
        }
        if (sy_min <= 66) {
            int k_lo = 0;
            if (sy_max < 66) {
                k_lo = cyl_div_yinv((67 - sy_max) * 256 - 128 + yinv - 1, yinv) - 1;
                if (k_lo < 0) k_lo = 0;
            }
            const int kp1_hi = cyl_div_yinv((67 - sy_min) * 256 + 127, yinv);
            int k_hi = kp1_hi - 1;
            if (k_hi > 66) k_hi = 66;
            if (k_lo <= k_hi) {
                const int acc0 = 128 + (k_lo + 1) * yinv;
                int sy = 67 - (acc0 >> 8);
                int frac = acc0 & 255;
                const lv_color_t *src_p = src_sx + sy * kW;
                const lv_color_t *gsx_p = has_gsx ? (src_gsx + sy * kW) : nullptr;
                lv_color_t *dst_p = dst_x + (66 - k_lo) * kW;
                const int count = k_hi - k_lo + 1;
                for (int i = 0; i < count; ++i) {
                    if (row_active[sy]) {
                        const uint16_t sv = src_p->full;
                        const uint16_t uv = use_vbloom ? ((padded_src || sy > 0) ? src_p[-kW].full : 0U) : 0U;
                        const uint16_t dv = use_vbloom ? ((padded_src || sy + 1 < kH) ? src_p[kW].full : 0U) : 0U;
                        const uint16_t gv = has_gsx ? gsx_p->full : 0U;
                        if (HUD_UNLIKELY((sv | uv | dv | gv) != 0U)) {
                            cyl_eval_px_flash(plan, eff_mul, use_vbloom, has_gsx, sv, uv, dv, gv, dst_p);
                        }
                    }
                    dst_p -= kW;
                    frac += y_step;
                    src_p -= kW;
                    if (has_gsx) gsx_p -= kW;
                    int step = 1;
                    if (frac >= 256) {
                        frac -= 256;
                        src_p -= kW;
                        if (has_gsx) gsx_p -= kW;
                        step = 2;
                    }
                    sy -= step;
                }
            }
        }
    }

    HUD_NOINLINE
    void cyl_project_col_chroma_only(const CylPlan &plan, int x, int sy_min, int sy_max)
    {
        const lv_color_t *const src_gsx = plan.src + plan.col_gsx[x];
        lv_color_t *const dst_x = buf_ + x;
        const int yinv = static_cast<int>(plan.col_yinv_fp[x]);
        const int y_step = yinv - 256;
        const uint8_t eff_opa = plan.col_opa[x];
        const uint32_t eff_mul = plan.col_eff_mul[x];
        const uint8_t white_flash_opa = plan.white_flash_opa;
        const bool max_blend = plan.max_blend;
        const uint8_t *const wf_r = plan.wf_r;
        const uint8_t *const wf_g = plan.wf_g;
        const uint16_t *const chr_565 = plan.chr_565;

        auto emit_chroma = [&](uint16_t gv, lv_color_t *dst_p) {
            const uint32_t lum_sum = ((gv >> 11) & 0x1FU) + (((gv >> 5) & 0x3FU) >> 1) + (gv & 0x1FU);
            const uint32_t lum = (lum_sum * 21846U) >> 16;
            const uint16_t cv = chr_565[lum];
            uint32_t r = (cv >> 11) & 0x1FU;
            uint32_t g = (cv >> 5) & 0x3FU;
            uint32_t b = cv & 0x1FU;
            if ((r | g | b) == 0U) return;
            if (white_flash_opa > 0U) {
                r = wf_r[r];
                g = wf_g[g];
                b = wf_r[b];
            }
            if (eff_opa < 255U) {
                r = (r * eff_mul) >> 16;
                g = (g * eff_mul) >> 16;
                b = (b * eff_mul) >> 16;
            }
            const uint16_t v = static_cast<uint16_t>((r << 11) | (g << 5) | b);
            if (!max_blend) {
                dst_p->full = v;
            } else if (v != 0U) {
                plot_max_packed(dst_p, v, r, g, b);
            }
        };

        if (sy_max >= 67) {
            const int k_lo = (sy_min <= 67) ? 0 : cyl_div_yinv((sy_min - 67) * 256 - 128 + yinv - 1, yinv);
            int k_hi = cyl_div_yinv((sy_max - 67) * 256 + 127, yinv);
            if (k_hi > 67) k_hi = 67;
            if (k_lo <= k_hi) {
                const int acc0 = 128 + k_lo * yinv;
                const int sy0 = 67 + (acc0 >> 8);
                int frac = acc0 & 255;
                const lv_color_t *gsx_p = src_gsx + sy0 * kW;
                lv_color_t *dst_p = dst_x + (67 + k_lo) * kW;
                const int count = k_hi - k_lo + 1;
                for (int i = 0; i < count; ++i) {
                    const uint16_t gv = gsx_p->full;
                    if (HUD_UNLIKELY(gv != 0U)) emit_chroma(gv, dst_p);
                    dst_p += kW;
                    frac += y_step;
                    gsx_p += kW;
                    if (frac >= 256) {
                        frac -= 256;
                        gsx_p += kW;
                    }
                }
            }
        }
        if (sy_min <= 66) {
            int k_lo = 0;
            if (sy_max < 66) {
                k_lo = cyl_div_yinv((67 - sy_max) * 256 - 128 + yinv - 1, yinv) - 1;
                if (k_lo < 0) k_lo = 0;
            }
            const int kp1_hi = cyl_div_yinv((67 - sy_min) * 256 + 127, yinv);
            int k_hi = kp1_hi - 1;
            if (k_hi > 66) k_hi = 66;
            if (k_lo <= k_hi) {
                const int acc0 = 128 + (k_lo + 1) * yinv;
                const int sy0 = 67 - (acc0 >> 8);
                int frac = acc0 & 255;
                const lv_color_t *gsx_p = src_gsx + sy0 * kW;
                lv_color_t *dst_p = dst_x + (66 - k_lo) * kW;
                const int count = k_hi - k_lo + 1;
                for (int i = 0; i < count; ++i) {
                    const uint16_t gv = gsx_p->full;
                    if (HUD_UNLIKELY(gv != 0U)) emit_chroma(gv, dst_p);
                    dst_p -= kW;
                    frac += y_step;
                    gsx_p -= kW;
                    if (frac >= 256) {
                        frac -= 256;
                        gsx_p -= kW;
                    }
                }
            }
        }
    }

    struct DmgElem {
        bool drop;
        int jx;
        int jy;
        bool fault;
    };

    static uint32_t h32(uint32_t x)
    {
        x ^= x >> 16;
        x *= 0x7FEB352DU;
        x ^= x >> 15;
        x *= 0x846CA68BU;
        x ^= x >> 16;
        return x;
    }

    DmgElem next_dmg_elem()
    {
        const uint32_t id = dmg_elem_++;
        const uint32_t period = 53U + (id % 5U) * 23U;
        const uint32_t step = dmg_now_ms_ / period;
        const uint32_t r = h32(step * 0x9E3779B9U ^ (id * 0x85EBCA6BU));

        bool drop = false;
        int jx = 0, jy = 0;
        bool fault = false;
        if (dmg_style_ == 0U) {
            // Structural: optics/emitter impact dropouts and crisp shear offsets.
            drop = (r % 100U) < (dmg_heavy_ ? 24U : 8U);
            if (((r >> 12) % 100U) < (dmg_heavy_ ? 58U : 26U)) {
                const int mx = 2 + static_cast<int>((r >> 18) % 4U);
                const int my = 1 + static_cast<int>((r >> 21) % 3U);
                jx = static_cast<int>(std::lround(static_cast<float>((r & 0x400U) ? mx : -mx) * dmg_scale_));
                jy = static_cast<int>(std::lround(static_cast<float>((r & 0x800U) ? my : -my) * dmg_scale_));
            }
            fault = ((r >> 24) % 100U) < (dmg_heavy_ ? 34U : 14U);
        } else if (dmg_style_ == 1U) {
            // Thermal: convective vertical heat wobble and warm overload faults.
            drop = (r % 100U) < (dmg_heavy_ ? 12U : 4U);
            if (((r >> 12) % 100U) < (dmg_heavy_ ? 62U : 30U)) {
                const int mx = ((r >> 18) & 1U) ? 1 : 0;
                const int my = 1 + static_cast<int>((r >> 21) % 2U);
                if (mx != 0) {
                    jx = static_cast<int>(std::lround(static_cast<float>((r & 0x400U) ? mx : -mx) * dmg_scale_));
                }
                jy = static_cast<int>(std::lround(static_cast<float>((r & 0x800U) ? my : -my) * dmg_scale_));
            }
            fault = ((r >> 24) % 100U) < (dmg_heavy_ ? 62U : 32U);
        } else {
            // Signal: horizontal sync slips and heavy word corruption.
            drop = (r % 100U) < (dmg_heavy_ ? 28U : 9U);
            if (((r >> 12) % 100U) < (dmg_heavy_ ? 56U : 24U)) {
                const int mx = 2 + static_cast<int>((r >> 18) % 4U);
                jx = static_cast<int>(std::lround(static_cast<float>((r & 0x400U) ? mx : -mx) * dmg_scale_));
            }
            fault = ((r >> 24) % 100U) < (dmg_heavy_ ? 46U : 18U);
        }
        return {drop, jx, jy, fault};
    }

    lv_color_t dmg_tint(lv_color_t c, bool fault) const
    {
        if (!fault) return c;
        if (dmg_style_ == 0U) {
            return (dmg_elem_ & 1U) ? lv_color_hex(0xFFB000) : lv_color_hex(0xFF1A1A);
        }
        if (dmg_style_ == 1U) {
            return (dmg_elem_ & 1U) ? lv_color_hex(0xFF6A00) : lv_color_hex(0xFF2200);
        }
        return (dmg_elem_ & 1U) ? lv_color_hex(0xFF1A1A) : lv_color_hex(0x00E5FF);
    }
    struct Glyph5x7 {
        char ch;
        uint8_t rows[7];
    };

    static const Glyph5x7 *glyph_5x7(char ch)
    {
        if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');
        static const Glyph5x7 kGlyphs[] = {
            {'0', {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}},
            {'1', {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}},
            {'2', {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}},
            {'3', {0x0E, 0x11, 0x01, 0x06, 0x01, 0x11, 0x0E}},
            {'4', {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}},
            {'5', {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}},
            {'6', {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}},
            {'7', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}},
            {'8', {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}},
            {'9', {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}},
            {'+', {0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00}},
            {'-', {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}},
            {'.', {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C}},
            {':', {0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00}},
            {'%', {0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03}},
            {'*', {0x00, 0x0A, 0x04, 0x1F, 0x04, 0x0A, 0x00}},
            {'>', {0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08}},
            {'<', {0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02}},
            {'M', {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}},
            {'G', {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0E}},
            {'C', {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}},
            {' ', {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}},
        };
        for (const Glyph5x7 &g : kGlyphs) {
            if (g.ch == ch) return &g;
        }
        static const Glyph5x7 kBlank = {' ', {0, 0, 0, 0, 0, 0, 0}};
        return &kBlank;
    }

    static const uint8_t *glyph_3x5(char ch)
    {
        if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');
        static constexpr uint8_t kBlank[5] = {0, 0, 0, 0, 0};
        static constexpr uint8_t kAlpha[26][5] = {
            {2,5,7,5,5}, {6,5,6,5,6}, {3,4,4,4,3}, {6,5,5,5,6}, {7,4,6,4,7}, // A-E
            {7,4,6,4,4}, {3,4,5,5,3}, {5,5,7,5,5}, {7,2,2,2,7}, {1,1,1,5,2}, // F-J
            {5,5,6,5,5}, {4,4,4,4,7}, {5,7,7,5,5}, {6,5,5,5,5}, {2,5,5,5,2}, // K-O
            {6,5,6,4,4}, {2,5,5,7,3}, {6,5,6,5,5}, {3,4,2,1,6}, {7,2,2,2,2}, // P-T
            {5,5,5,5,7}, {5,5,5,5,2}, {5,5,7,7,5}, {5,5,2,5,5}, {5,5,2,2,2}, // U-Y
            {7,1,2,4,7}                                                      // Z
        };
        static constexpr uint8_t kDigit[10][5] = {
            {7,5,5,5,7}, {2,6,2,2,7}, {6,1,2,4,7}, {6,1,6,1,6}, {5,5,7,1,1}, // 0-4
            {7,4,6,1,6}, {3,4,7,5,7}, {7,1,2,2,2}, {7,5,7,5,7}, {7,5,7,1,6}  // 5-9
        };
        if (ch >= 'A' && ch <= 'Z') return kAlpha[ch - 'A'];
        if (ch >= '0' && ch <= '9') return kDigit[ch - '0'];

        static constexpr uint8_t kColon[5]   = {0,2,0,2,0};
        static constexpr uint8_t kDot[5]     = {0,0,0,0,2};
        static constexpr uint8_t kComma[5]   = {0,0,0,2,4};
        static constexpr uint8_t kDash[5]    = {0,0,7,0,0};
        static constexpr uint8_t kPlus[5]    = {0,2,7,2,0};
        static constexpr uint8_t kSlash[5]   = {1,1,2,4,4};
        static constexpr uint8_t kPct[5]     = {5,1,2,4,5};
        static constexpr uint8_t kBang[5]    = {2,2,2,0,2};
        static constexpr uint8_t kDeg[5]     = {6,6,0,0,0};
        static constexpr uint8_t kLt[5]      = {1,2,4,2,1};
        static constexpr uint8_t kGt[5]      = {4,2,1,2,4};
        static constexpr uint8_t kUnder[5]   = {0,0,0,0,7};
        switch (ch) {
            case ':': return kColon;
            case '.': return kDot;
            case ',': return kComma;
            case '-': return kDash;
            case '+': return kPlus;
            case '/': return kSlash;
            case '%': return kPct;
            case '!': return kBang;
            case '*': return kDeg; // ASCII shorthand for degree symbol
            case '<': return kLt;
            case '>': return kGt;
            case '_': return kUnder;
            default:  return kBlank;
        }
    }

    static lv_color_t scale_color(lv_color_t c, float scale)
    {
        lv_color_t out;
        out.ch.red = scale_channel(c.ch.red, scale);
        out.ch.green = scale_channel(c.ch.green, scale);
        out.ch.blue = scale_channel(c.ch.blue, scale);
        return out;
    }

    lv_color_t *buf_;
    int clip_x0_ = 0;
    int clip_y0_ = 0;
    int clip_x1_ = kW;
    int clip_y1_ = kH;
    bool dmg_active_ = false;
    bool dmg_in_prim_ = false;
    bool dmg_heavy_ = false;
    uint32_t dmg_now_ms_ = 0;
    uint32_t dmg_elem_ = 0;
    float dmg_scale_ = 0.0f;
    uint8_t dmg_style_ = 0;
    bool aa_lines_ = false;
    float halo_scale_ = 1.0f;
    bool halo_enabled_ = true;
    int aa_width_ = 1;
};

} // namespace hud_canvas
