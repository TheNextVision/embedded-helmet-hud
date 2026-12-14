#include "lvgl.h"

namespace {
lv_obj_t g_scr{};
lv_obj_t g_canvas{};
lv_color_t *g_buffer = nullptr;
}

lv_obj_t *lv_scr_act()
{
    return &g_scr;
}

lv_obj_t *lv_canvas_create(lv_obj_t *parent)
{
    (void)parent;
    return &g_canvas;
}

void lv_obj_remove_style_all(lv_obj_t *obj) { (void)obj; }
void lv_obj_set_style_bg_color(lv_obj_t *obj, lv_color_t color, int part) { (void)obj; (void)color; (void)part; }
void lv_obj_set_style_bg_opa(lv_obj_t *obj, int opa, int part) { (void)obj; (void)opa; (void)part; }
void lv_obj_clear_flag(lv_obj_t *obj, uint32_t flags) { (void)obj; (void)flags; }
void lv_obj_set_pos(lv_obj_t *obj, int x, int y) { (void)obj; (void)x; (void)y; }
void lv_obj_invalidate(lv_obj_t *obj) { (void)obj; }

void lv_canvas_set_buffer(lv_obj_t *obj, void *buffer, int width, int height, int cf)
{
    (void)obj;
    (void)width;
    (void)height;
    (void)cf;
    g_buffer = static_cast<lv_color_t *>(buffer);
}

lv_color_t *lv_stub_buffer()
{
    return g_buffer;
}
