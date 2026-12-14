/**
 * Minimal LVGL 8.x host stub for the HUD render tests.
 * Only the canvas/object calls used by hud_ui.cpp are provided; no display,
 * input, style engine or filesystem code is needed.
 */
#pragma once

#include <cstdint>

typedef union {
    struct {
        uint16_t blue : 5;
        uint16_t green : 6;
        uint16_t red : 5;
    } ch;
    uint16_t full;
} lv_color_t;

typedef struct lv_obj_t {
    int unused;
} lv_obj_t;

constexpr int LV_PART_MAIN = 0;
constexpr int LV_OPA_COVER = 255;
constexpr int LV_IMG_CF_TRUE_COLOR = 0;
constexpr uint32_t LV_OBJ_FLAG_SCROLLABLE = 0x0001U;
constexpr uint32_t LV_OBJ_FLAG_CLICKABLE = 0x0002U;

static inline lv_color_t lv_color_make(uint8_t r, uint8_t g, uint8_t b)
{
    lv_color_t c;
    c.ch.red = static_cast<uint16_t>(r >> 3);
    c.ch.green = static_cast<uint16_t>(g >> 2);
    c.ch.blue = static_cast<uint16_t>(b >> 3);
    return c;
}

static inline lv_color_t lv_color_hex(uint32_t hex)
{
    return lv_color_make(static_cast<uint8_t>((hex >> 16) & 0xFFU),
                         static_cast<uint8_t>((hex >> 8) & 0xFFU),
                         static_cast<uint8_t>(hex & 0xFFU));
}

static inline lv_color_t lv_color_black()
{
    lv_color_t c;
    c.full = 0;
    return c;
}

static inline lv_color_t lv_color_white()
{
    lv_color_t c;
    c.full = 0xFFFFU;
    return c;
}

// Same bit-sliced formula as LVGL 8 lv_color_mix().
static inline lv_color_t lv_color_mix(lv_color_t fg, lv_color_t bg, uint8_t opa)
{
    if (opa >= 255) return fg;
    const uint32_t m = (static_cast<uint32_t>(opa) + 4U) >> 3;
    const uint32_t f = (static_cast<uint32_t>(fg.full) |
                        (static_cast<uint32_t>(fg.full) << 16)) & 0x7E0F81FU;
    const uint32_t b = (static_cast<uint32_t>(bg.full) |
                        (static_cast<uint32_t>(bg.full) << 16)) & 0x7E0F81FU;
    const uint32_t res = ((((f - b) * m) >> 5) + b) & 0x7E0F81FU;
    lv_color_t out;
    out.full = static_cast<uint16_t>((res >> 16) | res);
    return out;
}

lv_obj_t *lv_scr_act();
lv_obj_t *lv_canvas_create(lv_obj_t *parent);
void lv_obj_remove_style_all(lv_obj_t *obj);
void lv_obj_set_style_bg_color(lv_obj_t *obj, lv_color_t color, int part);
void lv_obj_set_style_bg_opa(lv_obj_t *obj, int opa, int part);
void lv_obj_clear_flag(lv_obj_t *obj, uint32_t flags);
void lv_canvas_set_buffer(lv_obj_t *obj, void *buffer, int width, int height, int cf);
void lv_obj_set_pos(lv_obj_t *obj, int x, int y);
void lv_obj_invalidate(lv_obj_t *obj);

/** Last buffer passed to lv_canvas_set_buffer(), for host frame tests. */
lv_color_t *lv_stub_buffer();
