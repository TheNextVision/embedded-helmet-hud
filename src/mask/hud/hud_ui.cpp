/**
 * @file hud_ui.cpp
 * 9-Mode Iron Man HUD rendered into a single 240x135 RGB565 lv_canvas.
 */
#include "hud_ui.hpp"
#include "hud_canvas.hpp"
#include "hud_alive.hpp"
#include "hud_parallax.hpp"
#include "hud_readout.hpp"
#include "hud_status.hpp"
#include "hud_alert.hpp"
#include "hud_gesture.hpp"
#include "hud_telemetry.hpp"
#include "hud_switch_contract.hpp"

#include <lvgl.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#ifdef ARDUINO
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <soc/soc_memory_layout.h>
#ifdef MASK_BOARD_ESP32S3
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#endif
#endif

namespace {

using hud_canvas::Canvas;
using hud_canvas::TextAlign;
using hud_canvas::kH;
using hud_canvas::kPi;
using hud_canvas::kW;
using hud_ui::frame_spark_y;
using hud_ui::suit_text_y;
using hud_ui::kFrameSparkRefMs;
using hud_ui::kFrameSparkSamples;
using hud_ui::kSuitOscH;
using hud_ui::kSuitOscW;
using hud_ui::kSuitOscX;
using hud_ui::kSuitOscY;
using hud_ui::kSuitSparkStep;
using hud_ui::kSuitSparkX;
using hud_ui::kSuitTextX;

constexpr int kCx = 120;
constexpr int kCy = 67;
constexpr float kDegToRad = kPi / 180.0f;
constexpr float kFocal240 = 155.0f;
constexpr int kTofMaxMm = 2000;
// One shared proximity warning for every mode: it fires below 300 mm and only
// clears again above 320 mm, so a distance that hovers at the limit cannot
// flicker the alert. The numbers live in hud_status.hpp beside the ToF status
// rule so the Lab and firmware cannot drift.
constexpr int kProxEnterMm = hud_status::kProxEnterMm;
constexpr int kProxExitMm = hud_status::kProxExitMm;
// ToF history: 48 samples at a fixed 62.5 ms step (3 s window).

constexpr uint32_t kBootDurationMs = 1550;
constexpr uint32_t kOpenDurationMs = 580;
constexpr uint32_t kOpenPreviewHoldMs = 300;
constexpr uint32_t kGlitchDurationMs = 280;
constexpr uint32_t kLockDurationMs = 3500;
constexpr uint32_t kBannerDurationMs = 1300;
// Mode switch: Avengers-inspired horizontal whip-out, scanline wipe,
// high-velocity whip-in and circular reticle lock-on. The shared contract owns
// the timing, shifts, blur lengths, scanlines, reticle and accent colours.
constexpr uint32_t kSwitchTotalMs = hud_switch::kTotalMs;
constexpr uint32_t kSwitchBannerMs = hud_switch::kBannerMs;

lv_color_t g_canvas_buf[kW * kH];
lv_obj_t *g_canvas_obj = nullptr;

// One scratch RGB565 frame (64.8 KB) lets the mode switch smear the outgoing
// and incoming faces independently. S3 takes PSRAM; the other boards take one
// heap block on the first switch. Host tests and the emulator use a static
// frame. If the allocation fails, the switch falls back to a plain fade.
lv_color_t *g_switch_buf_raw = nullptr;
lv_color_t *g_switch_buf = nullptr;
bool g_switch_alloc_tried = false;
// A mode request during a running switch starts from the frame on screen, not
// from a freshly rendered face at rest.
bool g_restart_snapshot = false;
#if !defined(ARDUINO)
static lv_color_t g_switch_static[kW * (kH + 2)];
#endif

bool ensure_switch_buffer()
{
    if (g_switch_buf) return true;
    if (g_switch_alloc_tried) return false;
    g_switch_alloc_tried = true;
    // One extra guard row above and below the frame keeps padded cylindrical
    // reads branchless on row 0 and row kH - 1.
    constexpr size_t kBufBytes = sizeof(lv_color_t) * kW * (kH + 2);
#if defined(ARDUINO) && defined(MASK_BOARD_ESP32S3)
    void *mem = nullptr;
    const size_t free_int = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (free_int >= kBufBytes + 48U * 1024U) {
        mem = heap_caps_malloc(kBufBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    }
    if (!mem) {
        mem = heap_caps_malloc(kBufBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    if (!mem) mem = heap_caps_malloc(kBufBytes, MALLOC_CAP_8BIT);
    g_switch_buf_raw = static_cast<lv_color_t *>(mem);
#elif defined(ARDUINO)
    g_switch_buf_raw = static_cast<lv_color_t *>(
        heap_caps_malloc(kBufBytes, MALLOC_CAP_8BIT));
#else
    (void)kBufBytes;
    g_switch_buf_raw = g_switch_static;
#endif
    if (g_switch_buf_raw) {
        std::memset(g_switch_buf_raw, 0, sizeof(lv_color_t) * kW * (kH + 2));
        g_switch_buf = g_switch_buf_raw + kW;
#ifdef ARDUINO
        Serial.printf("[HUD] mode switch: 65.8 KB guarded scratch frame ready in %s (%u KB heap free)\n",
                      esp_ptr_external_ram(g_switch_buf_raw) ? "PSRAM" : "SRAM",
                      static_cast<unsigned>(ESP.getFreeHeap() / 1024U));
#endif
    } else {
#ifdef ARDUINO
        Serial.println("[HUD] mode switch: no scratch frame, fade fallback");
#endif
    }
    return g_switch_buf != nullptr;
}

Canvas::BlurPlan g_blur_plans[3]{};
uint8_t g_blur_plan_rr = 0U;
Canvas::CylPlan g_cyl_plan{};
uint8_t g_layer_ymin[kW]{};
uint8_t g_layer_ymax[kW]{};
uint8_t g_layer_row_active[kH]{};
bool g_layer_bounds_valid = false;
bool g_layer_any_px = false;
bool g_switch_worker_enabled = true;
#ifdef ARDUINO
uint32_t g_perf_prep_us = 0;
uint32_t g_perf_wait_c0_us = 0;
#endif

#if defined(ARDUINO) && defined(MASK_BOARD_ESP32S3)
uint8_t g_bot_ymin[kW]{};
uint8_t g_bot_ymax[kW]{};
bool g_worker_scan_any = false;

struct SwitchJob {
    enum Kind : uint8_t { kNone = 0, kBlurPlan, kCylFlat, kCylScan, kCylWarp, kCylCols };
    Kind kind;
    Canvas *canvas;
    const Canvas::BlurPlan *blur_plan;
    const Canvas::CylPlan *cyl_plan;
    const lv_color_t *scan_src;
    uint8_t *ymin;
    uint8_t *ymax;
    uint8_t *row_active;
    bool track_bounds;
    int begin;
    int end;
    TaskHandle_t caller;
};

TaskHandle_t g_worker_task = nullptr;
bool g_worker_init_tried = false;
SwitchJob g_worker_job{};

void switch_worker_task(void *arg)
{
    (void)arg;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        const SwitchJob job = g_worker_job;
        if (job.kind == SwitchJob::kBlurPlan && job.canvas && job.blur_plan) {
            bool bot_any = false;
            job.canvas->blur_horiz_plan_rows(
                *job.blur_plan, job.begin, job.end,
                job.track_bounds ? job.ymin : nullptr,
                job.track_bounds ? job.ymax : nullptr,
                job.track_bounds ? job.row_active : nullptr,
                job.track_bounds ? &bot_any : nullptr);
            g_worker_scan_any = bot_any;
        } else if (job.kind == SwitchJob::kCylFlat && job.canvas && job.cyl_plan) {
            job.canvas->cyl_flat_rows(*job.cyl_plan, job.begin, job.end);
        } else if (job.kind == SwitchJob::kCylScan && job.scan_src) {
            g_worker_scan_any = Canvas::cyl_scan_bounds_rows(
                job.scan_src, job.ymin, job.ymax, job.begin, job.end, job.row_active);
        } else if (job.kind == SwitchJob::kCylWarp && job.canvas && job.cyl_plan) {
            job.canvas->cyl_warp_cols(*job.cyl_plan, job.begin, job.end);
        } else if (job.kind == SwitchJob::kCylCols && job.canvas && job.cyl_plan) {
            job.canvas->cyl_project_cols(*job.cyl_plan, job.begin, job.end);
        }
        if (job.caller) {
            xTaskNotifyGive(job.caller);
        }
    }
}

bool ensure_switch_worker()
{
    if (!g_switch_worker_enabled) return false;
    if (g_worker_task) return true;
    if (g_worker_init_tried) return false;
    g_worker_init_tried = true;
    if (heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) <= 32U * 1024U) {
        return false;
    }
    TaskHandle_t handle = nullptr;
    const BaseType_t ok = xTaskCreatePinnedToCore(
        switch_worker_task, "hud-worker", 6144U, nullptr, 2, &handle, 0);
    if (ok == pdPASS && handle) {
        g_worker_task = handle;
        return true;
    }
    return false;
}
#endif

void switch_blur(Canvas &target, int blur_len, int trail_dir, bool track_bounds = false)
{
    if (blur_len <= 0) {
        g_layer_bounds_valid = false;
        return;
    }
    if (blur_len > 64) {
        g_layer_bounds_valid = false;
        target.blur_horiz_inplace_rows(blur_len, trail_dir, 0, kH);
        return;
    }
#ifdef ARDUINO
    const uint32_t prep_t0 = micros();
#endif
    int slot = -1;
    for (int i = 0; i < 3; ++i) {
        if (g_blur_plans[i].blur_len == blur_len && g_blur_plans[i].trail_dir == trail_dir) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        slot = static_cast<int>(g_blur_plan_rr);
        g_blur_plan_rr = static_cast<uint8_t>((g_blur_plan_rr + 1U) % 3U);
        target.blur_prepare(g_blur_plans[slot], blur_len, trail_dir, false);
    }
    const Canvas::BlurPlan &active_plan = g_blur_plans[slot];
#ifdef ARDUINO
    g_perf_prep_us += micros() - prep_t0;
#endif
#if defined(ARDUINO) && defined(MASK_BOARD_ESP32S3)
    if (ensure_switch_worker()) {
        constexpr int kSplitY = kH / 2;
        ulTaskNotifyTake(pdTRUE, 0);
        g_worker_job.kind = SwitchJob::kBlurPlan;
        g_worker_job.canvas = &target;
        g_worker_job.blur_plan = &active_plan;
        g_worker_job.cyl_plan = nullptr;
        g_worker_job.scan_src = nullptr;
        g_worker_job.ymin = track_bounds ? g_bot_ymin : nullptr;
        g_worker_job.ymax = track_bounds ? g_bot_ymax : nullptr;
        g_worker_job.row_active = track_bounds ? g_layer_row_active : nullptr;
        g_worker_job.track_bounds = track_bounds;
        g_worker_job.begin = kSplitY;
        g_worker_job.end = kH;
        g_worker_job.caller = xTaskGetCurrentTaskHandle();
        xTaskNotifyGive(g_worker_task);
        bool top_any = false;
        target.blur_horiz_plan_rows(
            active_plan, 0, kSplitY,
            track_bounds ? g_layer_ymin : nullptr,
            track_bounds ? g_layer_ymax : nullptr,
            track_bounds ? g_layer_row_active : nullptr,
            track_bounds ? &top_any : nullptr);
        const uint32_t w0 = micros();
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        g_perf_wait_c0_us += micros() - w0;
        if (track_bounds) {
            g_layer_any_px = Canvas::cyl_merge_bounds(
                g_layer_ymin, g_layer_ymax, top_any, g_bot_ymin, g_bot_ymax, g_worker_scan_any);
            g_layer_bounds_valid = true;
        } else {
            g_layer_bounds_valid = false;
        }
        return;
    }
#endif
    target.blur_horiz_plan_rows(
        active_plan, 0, kH,
        track_bounds ? g_layer_ymin : nullptr,
        track_bounds ? g_layer_ymax : nullptr,
        track_bounds ? g_layer_row_active : nullptr,
        track_bounds ? &g_layer_any_px : nullptr);
    g_layer_bounds_valid = track_bounds;
}

void switch_cyl(Canvas &dst, const lv_color_t *src, float yaw_rad, float bend,
                int chroma_off, lv_color_t tint_col, uint8_t opa,
                uint8_t white_flash_opa, uint8_t vbloom_opa, bool max_blend,
                bool use_cached_bounds = false, bool dst_already_clear = false)
{
    if (!src) {
        g_layer_bounds_valid = false;
        if (!max_blend && !dst_already_clear) dst.clear(lv_color_black());
        return;
    }
    if (opa == 0U && !max_blend) {
        g_layer_bounds_valid = false;
        if (!dst_already_clear) dst.clear(lv_color_black());
        return;
    }
    if (opa == 0U && max_blend) {
        g_layer_bounds_valid = false;
        return;
    }

#ifdef ARDUINO
    const uint32_t prep_t0 = micros();
#endif
    bool bounds_ready = false;
    if (use_cached_bounds && g_layer_bounds_valid) {
        g_layer_bounds_valid = false;
        if (!g_layer_any_px) {
            if (!max_blend && !dst_already_clear) dst.clear(lv_color_black());
#ifdef ARDUINO
            g_perf_prep_us += micros() - prep_t0;
#endif
            return;
        }
        std::memcpy(g_cyl_plan.col_ymin, g_layer_ymin, kW);
        std::memcpy(g_cyl_plan.col_ymax, g_layer_ymax, kW);
        std::memcpy(g_cyl_plan.row_active, g_layer_row_active, kH);
        bounds_ready = true;
    } else {
        g_layer_bounds_valid = false;
#if defined(ARDUINO) && defined(MASK_BOARD_ESP32S3)
        const float b_clamped = bend < 0.0f ? 0.0f : (bend > 1.0f ? 1.0f : bend);
        const bool flat_no_fx = std::fabs(yaw_rad) < 0.0005f && b_clamped < 0.0005f &&
                                chroma_off == 0 && vbloom_opa == 0;
        if (!flat_no_fx && ensure_switch_worker()) {
            constexpr int kSplitY = kH / 2;
            ulTaskNotifyTake(pdTRUE, 0);
            g_worker_job.kind = SwitchJob::kCylScan;
            g_worker_job.canvas = nullptr;
            g_worker_job.blur_plan = nullptr;
            g_worker_job.cyl_plan = nullptr;
            g_worker_job.scan_src = src;
            g_worker_job.ymin = g_bot_ymin;
            g_worker_job.ymax = g_bot_ymax;
            g_worker_job.row_active = g_cyl_plan.row_active;
            g_worker_job.track_bounds = false;
            g_worker_job.begin = kSplitY;
            g_worker_job.end = kH;
            g_worker_job.caller = xTaskGetCurrentTaskHandle();
            xTaskNotifyGive(g_worker_task);
            const bool top_any = Canvas::cyl_scan_bounds_rows(
                src, g_cyl_plan.col_ymin, g_cyl_plan.col_ymax,
                0, kSplitY, g_cyl_plan.row_active);
            const uint32_t w0 = micros();
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            g_perf_wait_c0_us += micros() - w0;
            if (!Canvas::cyl_merge_bounds(g_cyl_plan.col_ymin, g_cyl_plan.col_ymax,
                                          top_any, g_bot_ymin, g_bot_ymax, g_worker_scan_any)) {
                if (!max_blend && !dst_already_clear) dst.clear(lv_color_black());
                g_perf_prep_us += micros() - prep_t0;
                return;
            }
            bounds_ready = true;
        }
#endif
    }

    const bool need_work = dst.cyl_prepare(
        g_cyl_plan, src, yaw_rad, bend, chroma_off, tint_col, opa,
        white_flash_opa, vbloom_opa, max_blend, bounds_ready, dst_already_clear,
        src == g_switch_buf);
#ifdef ARDUINO
    g_perf_prep_us += micros() - prep_t0;
#endif
    if (!need_work) return;

#if defined(ARDUINO) && defined(MASK_BOARD_ESP32S3)
    if (g_cyl_plan.is_flat) {
        if (ensure_switch_worker()) {
            constexpr int kSplitY = kH / 2;
            ulTaskNotifyTake(pdTRUE, 0);
            g_worker_job.kind = SwitchJob::kCylFlat;
            g_worker_job.canvas = &dst;
            g_worker_job.blur_plan = nullptr;
            g_worker_job.cyl_plan = &g_cyl_plan;
            g_worker_job.begin = kSplitY;
            g_worker_job.end = kH;
            g_worker_job.caller = xTaskGetCurrentTaskHandle();
            xTaskNotifyGive(g_worker_task);
            dst.cyl_flat_rows(g_cyl_plan, 0, kSplitY);
            const uint32_t w0 = micros();
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            g_perf_wait_c0_us += micros() - w0;
            return;
        }
        dst.cyl_flat_rows(g_cyl_plan, 0, kH);
        return;
    }
    const bool warp_only = (vbloom_opa == 0U && chroma_off == 0 && white_flash_opa == 0U);
    const int span = g_cyl_plan.x_hi - g_cyl_plan.x_lo + 1;
    if (span >= 24 && ensure_switch_worker()) {
        const int mid = g_cyl_plan.x_mid;
        ulTaskNotifyTake(pdTRUE, 0);
        g_worker_job.kind = warp_only ? SwitchJob::kCylWarp : SwitchJob::kCylCols;
        g_worker_job.canvas = &dst;
        g_worker_job.blur_plan = nullptr;
        g_worker_job.cyl_plan = &g_cyl_plan;
        g_worker_job.begin = mid;
        g_worker_job.end = g_cyl_plan.x_hi + 1;
        g_worker_job.caller = xTaskGetCurrentTaskHandle();
        xTaskNotifyGive(g_worker_task);
        if (warp_only) dst.cyl_warp_cols(g_cyl_plan, g_cyl_plan.x_lo, mid);
        else dst.cyl_project_cols(g_cyl_plan, g_cyl_plan.x_lo, mid);
        const uint32_t w0 = micros();
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        g_perf_wait_c0_us += micros() - w0;
        return;
    }
    if (warp_only) dst.cyl_warp_cols(g_cyl_plan, g_cyl_plan.x_lo, g_cyl_plan.x_hi + 1);
    else dst.cyl_project_cols(g_cyl_plan, g_cyl_plan.x_lo, g_cyl_plan.x_hi + 1);
    return;
#endif
    if (g_cyl_plan.is_flat) {
        dst.cyl_flat_rows(g_cyl_plan, 0, kH);
    } else if (vbloom_opa == 0U && chroma_off == 0 && white_flash_opa == 0U) {
        dst.cyl_warp_cols(g_cyl_plan, g_cyl_plan.x_lo, g_cyl_plan.x_hi + 1);
    } else {
        dst.cyl_project_cols(g_cyl_plan, g_cyl_plan.x_lo, g_cyl_plan.x_hi + 1);
    }
}

hud_ui::HudSettings g_settings{};
hud_parallax::ParallaxFilter g_parallax;

uint32_t g_last_now_ms = 0;
bool g_clock_valid = false;
uint8_t g_clock_hour = 0;
hud_readout::Readout g_tof_ro;
hud_readout::Readout g_g_ro;
hud_readout::Readout g_hdg_ro;
uint32_t g_boot_until_ms = 0;
uint32_t g_glitch_until_ms = 0;
uint32_t g_lock_until_ms = 0;
uint32_t g_banner_until_ms = 0;
int g_locked_dist_mm = 1200;
hud_alert::Stack g_alerts{};
hud_alert::MonitorState g_alert_mon{};
hud_gesture::State g_gesture{};
hud_gesture::Output g_gesture_out{};
int8_t g_gesture_mode_dir = 0;

float g_mark3_rot_rad = 0.0f;
float g_mark42_rot_rad = 0.0f;

bool g_prox_active = false;
float g_prox_phase = 0.0f;

constexpr int kTofHistSamples = 48;
int16_t g_tof_hist[kTofHistSamples] = {};
int g_tof_hist_head = 0;
int32_t g_tof_hist_slot = -1;


bool g_was_faceplate_open = false;
uint32_t g_open_start_ms = 0;
bool g_open_preview_active = false;
uint32_t g_open_preview_start_ms = 0;
float g_last_open_p = 0.0f;

hud_ui::HudMode g_displayed_mode = hud_ui::HudMode::Mark46;
hud_ui::HudMode g_prev_mode = hud_ui::HudMode::Mark46;
uint32_t g_switch_start_ms = 0;
bool g_switch_active = false;
uint32_t g_banner_start_ms = 0;
bool g_ota_busy = false;
bool g_switch_perf_enabled = false;
bool g_switch_perf_ready = false;
hud_ui::SwitchPerfSample g_switch_perf_sample{};

constexpr int kOscSamples = 44;
float g_osc_x[kOscSamples] = {};
hud_ui::FrameTimeWindow g_frame_window;
float g_osc_y[kOscSamples] = {};
float g_osc_z[kOscSamples] = {};

struct AnimFx {
    float open_p = 0.0f;
    float ez = 0.0f;
    bool booting = false;
    float boot_p = 1.0f;
    float z_outer = 1.0f;
    float z_mid = 1.0f;
    float z_inner = 1.0f;
    float boot_rot_rad = 0.0f;
    float open_rot_rad = 0.0f;
    float split_t = 1.0f;
    float bar_h_t = 1.0f;
    float bar_fill_t = 1.0f;
    float top_t = 1.0f;
    float detail_t = 1.0f;
    float white_mix = 0.0f;
    uint8_t center_opa = 255;
    uint8_t flank_opa = 255;
    uint8_t periph_opa = 255;
};

// Palette helpers
lv_color_t c_black()    { return lv_color_black(); }
lv_color_t c_white()    { return lv_color_white(); }
lv_color_t c_cyan()     { return lv_color_hex(0x00E5FF); }
lv_color_t c_cyan_d()   { return lv_color_hex(0x00B4D8); }
lv_color_t c_blue()     { return lv_color_hex(0x0044AA); }
lv_color_t c_blue_d()   { return lv_color_hex(0x002B55); }
lv_color_t c_red()      { return lv_color_hex(0xFF1A1A); }
lv_color_t c_crimson()  { return lv_color_hex(0xD50000); }
lv_color_t c_red_h()    { return lv_color_hex(0x4D0000); }
lv_color_t c_amber()    { return lv_color_hex(0xFF6A00); }
lv_color_t c_amber_h()  { return lv_color_hex(0x441800); }
lv_color_t c_mint()     { return lv_color_hex(0x00FF88); }
lv_color_t c_mint_h()   { return lv_color_hex(0x004428); }
lv_color_t c_stealth()  { return lv_color_hex(0xFF8C00); }
lv_color_t c_stealth_d(){ return lv_color_hex(0x663800); }
lv_color_t c_ice()      { return lv_color_hex(0xB8ECFF); }
lv_color_t c_ice_d()    { return lv_color_hex(0x4A9CC4); }
lv_color_t c_ice_h()    { return lv_color_hex(0x1B4658); }
lv_color_t c_gold()     { return lv_color_hex(0xFFB000); }
lv_color_t c_gold_d()   { return lv_color_hex(0x7A4E00); }
lv_color_t c_gold_h()   { return lv_color_hex(0x3A2400); }
lv_color_t c_mk42_gold()  { return lv_color_hex(0xFFC44D); }
lv_color_t c_mk42_gold_d(){ return lv_color_hex(0x8A5C12); }
lv_color_t c_mk42_gold_h(){ return lv_color_hex(0x422A04); }
lv_color_t c_mk42_cyan()  { return lv_color_hex(0x38D9FF); }
lv_color_t c_mk42_cyan_d(){ return lv_color_hex(0x005577); }

lv_color_t dim_col(lv_color_t col, uint8_t opa)
{
    if (opa >= 255) return col;
    if (opa == 0) return lv_color_black();
    return lv_color_mix(col, lv_color_black(), opa);
}

lv_color_t status_tone_color(hud_status::Tone tone)
{
    const unsigned idx = static_cast<unsigned>(tone);
    if (idx >= 5U) return c_cyan();
    return lv_color_hex(hud_status::kToneRgb[idx]);
}

float clamp01(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

float linstep(float a, float b, float x)
{
    return clamp01((x - a) / (b - a));
}

float smoothstep(float a, float b, float x)
{
    const float t = linstep(a, b, x);
    return t * t * (3.0f - 2.0f * t);
}

float ease_out_cubic(float u)
{
    const float inv = 1.0f - clamp01(u);
    return 1.0f - inv * inv * inv;
}

float overshoot_scale(float u, float peak)
{
    u = clamp01(u);
    if (u <= 0.62f) {
        const float k = ease_out_cubic(u / 0.62f);
        return 0.14f + (peak - 0.14f) * k;
    }
    const float k = smoothstep(0.62f, 1.0f, u);
    return peak + (1.0f - peak) * k;
}

lv_color_t scale_rgb(uint8_t r, uint8_t g, uint8_t b, float f)
{
    const float cf = clamp01(f);
    return lv_color_make(
        static_cast<uint8_t>(std::lround(static_cast<float>(r) * cf)),
        static_cast<uint8_t>(std::lround(static_cast<float>(g) * cf)),
        static_cast<uint8_t>(std::lround(static_cast<float>(b) * cf)));
}

lv_color_t tint_col(lv_color_t col, uint8_t opa, float white_mix)
{
    if (white_mix > 0.01f) {
        const uint8_t wm = static_cast<uint8_t>(std::lround(clamp01(white_mix) * 255.0f));
        col = lv_color_mix(lv_color_hex(0xD8FFFF), col, wm);
    }
    return dim_col(col, opa);
}

AnimFx make_open_fx(float p)
{
    AnimFx fx{};
    if (p <= 0.0f) return fx;
    if (p > 1.0f) p = 1.0f;
    fx.open_p = p;
    fx.ez = p * p * (0.35f + 0.65f * p);
    fx.z_outer = 1.0f + 9.5f * fx.ez;
    fx.z_mid   = 1.0f + 8.5f * fx.ez;
    fx.z_inner = 1.0f + 7.5f * fx.ez;
    fx.open_rot_rad = 0.65f * fx.ez;
    const float pf = (1.0f - p) * 255.0f;
    fx.periph_opa = static_cast<uint8_t>(pf < 0.0f ? 0.0f : (pf > 255.0f ? 255.0f : pf));
    fx.flank_opa = fx.periph_opa;
    if (p <= 0.72f) {
        fx.center_opa = 255;
    } else {
        const float cf = (1.0f - (p - 0.72f) / 0.28f) * 255.0f;
        fx.center_opa = static_cast<uint8_t>(cf < 0.0f ? 0.0f : (cf > 255.0f ? 255.0f : cf));
    }
    return fx;
}

AnimFx boot_fx_mark7(float p)
{
    AnimFx fx{};
    p = clamp01(p);
    fx.booting = true;
    fx.boot_p = p;
    fx.z_inner = overshoot_scale(linstep(0.25f, 0.56f, p), 1.10f);
    fx.z_mid   = overshoot_scale(linstep(0.27f, 0.60f, p), 1.15f);
    fx.z_outer = overshoot_scale(linstep(0.30f, 0.66f, p), 1.18f);
    fx.boot_rot_rad = (1.0f - ease_out_cubic(linstep(0.26f, 0.62f, p))) * 1.15f;
    fx.center_opa = static_cast<uint8_t>(std::lround(255.0f * smoothstep(0.24f, 0.34f, p)));
    fx.white_mix  = (1.0f - smoothstep(0.28f, 0.60f, p)) * 0.85f;
    fx.split_t    = ease_out_cubic(linstep(0.42f, 0.74f, p));
    fx.bar_h_t    = smoothstep(0.44f, 0.70f, p);
    fx.bar_fill_t = smoothstep(0.60f, 0.88f, p);
    fx.flank_opa  = static_cast<uint8_t>(std::lround(255.0f * smoothstep(0.40f, 0.52f, p)));
    fx.top_t      = ease_out_cubic(linstep(0.44f, 0.72f, p));
    fx.detail_t   = smoothstep(0.54f, 0.84f, p);
    fx.periph_opa = static_cast<uint8_t>(std::lround(255.0f * smoothstep(0.66f, 0.92f, p)));
    return fx;
}

// J.A.R.V.I.S. Neural Iris: concentric neural rings and dual iris shutters wake
// before the reticle locks in and the periphery sweeps open.
AnimFx boot_fx_jarvis(float p)
{
    AnimFx fx{};
    p = clamp01(p);
    fx.booting = true;
    fx.boot_p = p;
    fx.z_inner = overshoot_scale(linstep(0.22f, 0.54f, p), 1.14f);
    fx.z_mid   = overshoot_scale(linstep(0.25f, 0.58f, p), 1.18f);
    fx.z_outer = overshoot_scale(linstep(0.28f, 0.64f, p), 1.22f);
    fx.boot_rot_rad = -(1.0f - ease_out_cubic(linstep(0.22f, 0.64f, p))) * 2.6f;
    fx.center_opa = static_cast<uint8_t>(std::lround(255.0f * smoothstep(0.22f, 0.36f, p)));
    fx.white_mix  = (1.0f - smoothstep(0.24f, 0.54f, p)) * 0.85f;
    fx.split_t    = ease_out_cubic(linstep(0.38f, 0.72f, p));
    fx.bar_h_t    = smoothstep(0.40f, 0.68f, p);
    fx.bar_fill_t = smoothstep(0.54f, 0.86f, p);
    fx.flank_opa  = static_cast<uint8_t>(std::lround(255.0f * smoothstep(0.36f, 0.50f, p)));
    fx.top_t      = ease_out_cubic(linstep(0.42f, 0.74f, p));
    fx.detail_t   = smoothstep(0.50f, 0.82f, p);
    fx.periph_opa = static_cast<uint8_t>(std::lround(255.0f * smoothstep(0.58f, 0.88f, p)));
    return fx;
}

// Arc Reactor Overdrive: dark capacitor charge until p=0.34, then hard ignition
// slam from oversized scale with high-voltage discharge.
AnimFx boot_fx_surge(float p)
{
    AnimFx fx{};
    p = clamp01(p);
    fx.booting = true;
    fx.boot_p = p;
    const float on = ease_out_cubic(linstep(0.34f, 0.48f, p));
    const float zoom = 1.42f - 0.42f * on;
    fx.z_inner = zoom;
    fx.z_mid   = zoom + 0.02f;
    fx.z_outer = zoom + 0.05f;
    fx.boot_rot_rad = (1.0f - on) * 1.1f;
    fx.center_opa = static_cast<uint8_t>(std::lround(255.0f * smoothstep(0.34f, 0.39f, p)));
    fx.white_mix  = (1.0f - smoothstep(0.35f, 0.56f, p)) * 1.0f;
    fx.split_t    = ease_out_cubic(linstep(0.40f, 0.58f, p));
    fx.bar_h_t    = smoothstep(0.42f, 0.56f, p);
    fx.bar_fill_t = smoothstep(0.46f, 0.68f, p);
    fx.flank_opa  = static_cast<uint8_t>(std::lround(255.0f * smoothstep(0.40f, 0.48f, p)));
    fx.top_t      = ease_out_cubic(linstep(0.44f, 0.60f, p));
    fx.detail_t   = smoothstep(0.48f, 0.66f, p);
    fx.periph_opa = static_cast<uint8_t>(std::lround(255.0f * smoothstep(0.50f, 0.66f, p)));
    return fx;
}

// Nano weave: a slow spiral assembly with the strongest overshoot of the set.
AnimFx boot_fx_nano(float p)
{
    AnimFx fx{};
    p = clamp01(p);
    fx.booting = true;
    fx.boot_p = p;
    fx.z_inner = overshoot_scale(linstep(0.10f, 0.55f, p), 1.25f);
    fx.z_mid   = overshoot_scale(linstep(0.12f, 0.60f, p), 1.30f);
    fx.z_outer = overshoot_scale(linstep(0.16f, 0.66f, p), 1.35f);
    fx.boot_rot_rad = (1.0f - ease_out_cubic(linstep(0.10f, 0.70f, p))) * 4.0f;
    fx.center_opa = static_cast<uint8_t>(std::lround(255.0f * smoothstep(0.14f, 0.30f, p)));
    fx.white_mix  = (1.0f - smoothstep(0.20f, 0.55f, p)) * 0.55f;
    fx.split_t    = ease_out_cubic(linstep(0.34f, 0.78f, p));
    fx.bar_h_t    = smoothstep(0.36f, 0.66f, p);
    fx.bar_fill_t = smoothstep(0.55f, 0.88f, p);
    fx.flank_opa  = static_cast<uint8_t>(std::lround(255.0f * smoothstep(0.30f, 0.46f, p)));
    fx.top_t      = ease_out_cubic(linstep(0.38f, 0.74f, p));
    fx.detail_t   = smoothstep(0.48f, 0.82f, p);
    fx.periph_opa = static_cast<uint8_t>(std::lround(255.0f * smoothstep(0.64f, 0.94f, p)));
    return fx;
}

// Mark 42 Modular Lock-On: optical laser sweeps converge while modular pieces
// snap into place around the holographic core.
AnimFx boot_fx_mark42(float p)
{
    AnimFx fx{};
    p = clamp01(p);
    fx.booting = true;
    fx.boot_p = p;
    fx.z_inner = overshoot_scale(linstep(0.24f, 0.52f, p), 1.12f);
    fx.z_mid   = overshoot_scale(linstep(0.28f, 0.58f, p), 1.16f);
    fx.z_outer = overshoot_scale(linstep(0.32f, 0.66f, p), 1.20f);
    fx.boot_rot_rad = (1.0f - ease_out_cubic(linstep(0.24f, 0.58f, p))) * 1.45f;
    fx.center_opa = static_cast<uint8_t>(std::lround(255.0f * smoothstep(0.24f, 0.34f, p)));
    fx.white_mix  = (1.0f - smoothstep(0.26f, 0.54f, p)) * 0.80f;
    fx.split_t    = ease_out_cubic(linstep(0.38f, 0.70f, p));
    fx.bar_h_t    = smoothstep(0.42f, 0.68f, p);
    fx.bar_fill_t = smoothstep(0.56f, 0.86f, p);
    fx.flank_opa  = static_cast<uint8_t>(std::lround(255.0f * smoothstep(0.36f, 0.48f, p)));
    fx.top_t      = ease_out_cubic(linstep(0.44f, 0.72f, p));
    fx.detail_t   = smoothstep(0.52f, 0.82f, p);
    fx.periph_opa = static_cast<uint8_t>(std::lround(255.0f * smoothstep(0.62f, 0.90f, p)));
    return fx;
}

AnimFx make_boot_fx(float p)
{
    switch (g_settings.boot_style) {
        case hud_ui::BootStyle::JarvisWake: return boot_fx_jarvis(p);
        case hud_ui::BootStyle::PowerSurge: return boot_fx_surge(p);
        case hud_ui::BootStyle::NanoWeave:  return boot_fx_nano(p);
        case hud_ui::BootStyle::Mark42:     return boot_fx_mark42(p);
        default: return boot_fx_mark7(p);
    }
}

bool timer_active(uint32_t now_ms, uint32_t until_ms)
{
    return until_ms != 0 && static_cast<int32_t>(until_ms - now_ms) > 0;
}

int clamp_int(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

// Accent colour of a mode, used by the mode-switch edge line. The RGB values
// come from the shared switch contract so the Lab cannot use a different band.
lv_color_t mode_accent(hud_ui::HudMode m)
{
    const uint8_t index = static_cast<uint8_t>(m);
    const uint32_t rgb = index < hud_switch::kAccentCount
        ? hud_switch::kAccentRgb[index]
        : hud_switch::kAccentRgb[0];
    return lv_color_hex(rgb);
}

const char *mode_short_name(hud_ui::HudMode m)
{
    switch (m) {
        case hud_ui::HudMode::Mark46:     return "MK46.PRO";
        case hud_ui::HudMode::Combat:     return "COMBAT.RED";
        case hud_ui::HudMode::Flight:     return "FLIGHT.IMU";
        case hud_ui::HudMode::Radar:      return "RF.SCAN";
        case hud_ui::HudMode::SuitCore3D: return "3D.CORE";
        case hud_ui::HudMode::Stealth:       return "STEALTH";
        case hud_ui::HudMode::Mark2:         return "MK2.TEST";
        case hud_ui::HudMode::Mark3:         return "MK3.CLASSIC";
        case hud_ui::HudMode::Mark42:        return "MK42.XLII";
        default:                             return "HUD";
    }
}

void draw_flank_bar(Canvas &c, int x, int y, int w, int h, int pct,
                    lv_color_t frame_col, lv_color_t fill_col, lv_color_t tick_col,
                    bool right_side, bool show_ticks = true)
{
    pct = clamp_int(pct, 0, 100);
    c.draw_rect(x, y, w, h, frame_col);
    const int fill_h = ((h - 4) * pct) / 100;
    const int top_y = y + h - 2 - fill_h;
    for (int py = top_y; py < y + h - 2; ++py) {
        if ((py & 1) == 0 || pct > 85) {
            c.draw_hline(x + 2, x + w - 3, py, fill_col);
        }
    }
    if (show_ticks) {
        for (int i = 0; i < 9; ++i) {
            const int ty = y + (i * (h - 1)) / 8;
            const int len = (i % 2 == 0) ? 4 : 2;
            if (right_side) c.draw_hline(kW - len, kW - 1, ty, tick_col);
            else            c.draw_hline(0, len - 1, ty, tick_col);
        }
    }
}

// Named text slots. Every mode uses these five rows; new code must reuse them
// instead of inventing another offset.
constexpr int kSlotLeftX = 4;
constexpr int kSlotRightX = 236;
constexpr int kSlotTopY = 3;
constexpr int kSlotRow2Y = 11;
constexpr int kSlotBottomY = 126;

// Shared parallax layer geometry. All modes use the same depth multipliers, so
// the layer math lives in one place; a mode only draws differently.
struct ModeFrame {
    float p_damp;
    int l0x, l1x, l1y, l2x, l2y, l3x, l3y;
};

inline ModeFrame make_mode_frame(hud_parallax::Offset p, const AnimFx &fx,
                                 float k0 = 0.25f, float k1 = 0.65f, float k3 = 1.35f)
{
    ModeFrame f;
    f.p_damp = (1.0f - fx.open_p) * (fx.booting ? smoothstep(0.60f, 0.95f, fx.boot_p) : 1.0f);
    f.l0x = kCx + static_cast<int>(std::lround(p.x * k0 * f.p_damp));
    f.l1x = kCx + static_cast<int>(std::lround(p.x * k1 * f.p_damp));
    f.l1y = kCy + static_cast<int>(std::lround(p.y * k1 * f.p_damp));
    f.l2x = kCx + static_cast<int>(std::lround(p.x * f.p_damp));
    f.l2y = kCy + static_cast<int>(std::lround(p.y * f.p_damp));
    f.l3x = kCx + static_cast<int>(std::lround(p.x * k3 * f.p_damp));
    f.l3y = kCy + static_cast<int>(std::lround(p.y * k3 * f.p_damp));
    return f;
}

// Palette of one flank-bar pair (left core/halo, right core/halo, track).
struct FlankPalette {
    lv_color_t l_core, l_halo, r_core, r_halo, track;
};

// The split-in flank bars: same geometry in every mode, different palette.
void draw_flank_pair(Canvas &c, const AnimFx &fx, int l_pct, int r_pct, const FlankPalette &pal)
{
    const int lx = clamp_int(static_cast<int>(std::lround(92.0f - 86.0f * fx.split_t)), 6, kW - 12);
    const int rx = clamp_int(static_cast<int>(std::lround(142.0f + 86.0f * fx.split_t)), 6, kW - 12);
    const int bh = clamp_int(static_cast<int>(std::lround(88.0f * fx.bar_h_t)), 8, 88);
    const int by = kCy - bh / 2;
    const bool show_ticks = fx.split_t > 0.85f;
    draw_flank_bar(c, lx, by, 6, bh, l_pct, pal.l_core, pal.l_halo, pal.track, false, show_ticks);
    draw_flank_bar(c, rx, by, 6, bh, r_pct, pal.r_core, pal.r_halo, pal.track, true, show_ticks);
}

void draw_compass_tape(Canvas &c, int cx, int y, float heading_deg,
                       lv_color_t col_main, lv_color_t col_dim, uint8_t opa, float reveal_t = 1.0f)
{
    if (opa == 0 || reveal_t <= 0.05f) return;
    const lv_color_t cm = dim_col(col_main, opa);
    const lv_color_t cd = dim_col(col_dim, opa);
    const lv_color_t cw = dim_col(c_white(), opa);
    const int clip_w = clamp_int(static_cast<int>(std::lround(92.0f * clamp01(reveal_t))), 4, 92);
    c.set_clip(cx - clip_w / 2, y - 2, clip_w, 12);
    const float px_per_deg = 1.2f;
    const int base = static_cast<int>(std::floor(heading_deg / 15.0f)) * 15;
    for (int d = base - 45; d <= base + 45; d += 15) {
        int wrap = d % 360;
        if (wrap < 0) wrap += 360;
        const int dx = cx + static_cast<int>(std::lround((static_cast<float>(d) - heading_deg) * px_per_deg));
        const bool cardinal = (wrap % 45 == 0);
        c.draw_vline(dx, y, y + (cardinal ? 2 : 1), cardinal ? cm : cd);
        if (cardinal) {
            char buf[8];
            if (wrap == 0) std::snprintf(buf, sizeof(buf), "N");
            else if (wrap == 90) std::snprintf(buf, sizeof(buf), "E");
            else if (wrap == 180) std::snprintf(buf, sizeof(buf), "S");
            else if (wrap == 270) std::snprintf(buf, sizeof(buf), "W");
            else std::snprintf(buf, sizeof(buf), "%d", wrap);
            c.draw_text(dx, y + 4, buf, cm, TextAlign::Center);
        }
    }
    c.clear_clip();
    c.draw_vline(cx, y - 2, y - 1, cw);
}

void format_clock(const hud_ui::HudInput &in, char *buf, size_t len)
{
    if (in.clock_valid) {
        std::snprintf(buf, len, "%02u:%02u", in.clock_hour, in.clock_min);
    } else {
        const uint32_t sec = in.now_ms / 1000U;
        const uint32_t min = (sec / 60U) % 100U;
        const uint32_t s = sec % 60U;
        std::snprintf(buf, len, "%02lu:%02lu",
                      static_cast<unsigned long>(min), static_cast<unsigned long>(s));
    }
}

// Shared "parking sensor" proximity visuals: closing frame, chasing edge
// chevrons, pulsing perimeter hazard vignette, scrolling hazard stripes,
// contracting collision shockwave ring and pulsing distance pill.
void draw_proximity_fx(Canvas &c, const hud_ui::HudInput &in, const AnimFx &fx)
{
    if (!g_prox_active || fx.booting || fx.open_p > 0.0f) return;
    if (!in.distance_in_range) return;

    const float s = clamp01(static_cast<float>(kProxEnterMm - in.distance_mm) / 250.0f);
    const float pulse = 0.5f + 0.5f * std::sin(g_prox_phase);
    const bool stealth = (g_settings.mode == hud_ui::HudMode::Stealth);
    float opa_f = 110.0f + 145.0f * pulse;
    if (stealth) opa_f *= 0.6f;
    const uint8_t opa = static_cast<uint8_t>(clamp_int(static_cast<int>(std::lround(opa_f)), 0, 255));

    // 1. Pulsing perimeter hazard vignette (4-row additive-max glow)
    const float vig_scale = (0.28f + 0.72f * s) * (0.45f + 0.55f * pulse) * (stealth ? 0.45f : 0.90f);
    for (int row = 0; row < 4; ++row) {
        const float rf = static_cast<float>(4 - row) / 4.0f;
        const lv_color_t vc = stealth
            ? scale_rgb(255, 140, 0, vig_scale * rf)
            : scale_rgb(255, static_cast<uint8_t>(std::lround(36.0f * s)), 0, vig_scale * rf);
        c.draw_hline_max(0, kW - 1, row, vc);
        c.draw_hline_max(0, kW - 1, kH - 1 - row, vc);
    }

    // 2. Animated scrolling diagonal hazard stripes on top/bottom center edges
    const int stripe_shift = static_cast<int>(std::lround((g_prox_phase / (2.0f * kPi)) * 8.0f));
    const lv_color_t stripe_col = dim_col(stealth ? c_stealth() : (s > 0.5f ? c_amber() : c_red()),
                                          static_cast<uint8_t>(opa * 3U / 4U));
    for (int x = 58; x <= 182; ++x) {
        const int dist_c = std::abs(x - kCx);
        const int pat = ((dist_c - stripe_shift) & 7);
        if (pat < 3) {
            c.draw_hline(x, x, 0, stripe_col);
            c.draw_hline(x, x, 1, stripe_col);
            c.draw_hline(x, x, kH - 2, stripe_col);
            c.draw_hline(x, x, kH - 1, stripe_col);
        }
    }

    // 3. Contracting collision shockwave ring
    const float u_ring = g_prox_phase / (2.0f * kPi);
    const float ring_r = 58.0f - 42.0f * u_ring;
    const float ring_a = std::sin(u_ring * kPi) * (0.35f + 0.65f * s) * (stealth ? 0.50f : 0.85f);
    if (ring_a > 0.04f) {
        const lv_color_t rc = stealth ? scale_rgb(255, 140, 0, ring_a)
                                      : scale_rgb(255, static_cast<uint8_t>(std::lround(110.0f * s)), 0, ring_a);
        c.draw_arc(static_cast<float>(kCx), static_cast<float>(kCy), ring_r,
                   0.0f, kPi * 2.0f, rc, c_black(), false, 24);
    }

    // 4. Primary closing frame: 112 x 51 px at 300 mm -> 64 x 36 px at 50 mm
    const int hw = static_cast<int>(std::lround(112.0f + (64.0f - 112.0f) * s));
    const int hh = static_cast<int>(std::lround(51.0f + (36.0f - 51.0f) * s));
    const lv_color_t core = dim_col(stealth ? c_stealth() : c_red(), opa);
    c.draw_corner_brackets(kCx, kCy, hw, hh, 9, core,
                           stealth ? c_black() : dim_col(c_red_h(), opa),
                           !stealth && g_settings.glow);

    if (s > 0.45f) {
        const lv_color_t ic = dim_col(stealth ? c_stealth() : c_amber(), opa);
        c.draw_corner_brackets(kCx, kCy, hw - 5, hh - 4, 5, ic, c_black(), false);
    }

    // 5. Triple-layer chasing edge chevrons (primary at x=3..8 preserved for tests)
    c.draw_line(3, kCy - 4, 8, kCy, core);
    c.draw_line(8, kCy, 3, kCy + 4, core);
    c.draw_line(kW - 4, kCy - 4, kW - 9, kCy, core);
    c.draw_line(kW - 9, kCy, kW - 4, kCy + 4, core);

    for (int k = 1; k <= 2; ++k) {
        const float wave = 0.5f + 0.5f * std::sin(g_prox_phase - static_cast<float>(k) * 1.4f);
        const uint8_t copa = static_cast<uint8_t>(clamp_int(
            static_cast<int>(std::lround((70.0f + 185.0f * wave) * (stealth ? 0.55f : 1.0f))), 0, 255));
        const lv_color_t cc = dim_col((k == 2 && s > 0.5f && !stealth) ? c_amber() : (stealth ? c_stealth() : c_red()), copa);
        const int ox = k * 5;
        c.draw_line(3 + ox, kCy - 4, 8 + ox, kCy, cc);
        c.draw_line(8 + ox, kCy, 3 + ox, kCy + 4, cc);
        c.draw_line(kW - 4 - ox, kCy - 4, kW - 9 - ox, kCy, cc);
        c.draw_line(kW - 9 - ox, kCy, kW - 4 - ox, kCy + 4, cc);
    }

    // 6. Pulsing PROX // XXXMM hazard pill + severity fill bar
    char pbuf[20];
    std::snprintf(pbuf, sizeof(pbuf), "PROX %dMM", in.distance_mm);
    const lv_color_t pill_col = dim_col(stealth ? c_stealth() : ((s > 0.6f && pulse > 0.5f) ? c_amber() : c_red()), opa);
    c.fill_rect(82, 13, 76, 11, c_black(), 215);
    c.draw_rect(82, 13, 76, 11, pill_col);
    c.draw_text(kCx, 15, pbuf, dim_col(stealth ? c_stealth() : c_white(), opa), TextAlign::Center);
    const int bar_w = clamp_int(static_cast<int>(std::lround(74.0f * s)), 2, 74);
    c.fill_rect(83, 22, bar_w, 1, pill_col);
}

// 48 x 6 px ToF sparkline. One column per 62.5 ms sample, 0..2000 mm over the
// height, the 300 mm warning level dotted, out-of-range samples as gaps.
void draw_tof_sparkline(Canvas &c, int cx, int y, uint8_t opa)
{
    if (opa == 0) return;
    const int w = kTofHistSamples;
    const int h = 6;
    const int x0 = cx - w / 2;
    const int y1 = y + h - 1;
    const int thr_row = (kProxEnterMm * (h - 1) + kTofMaxMm / 2) / kTofMaxMm;
    const lv_color_t thr = dim_col(c_red_h(), opa);
    for (int i = 0; i < w; i += 3) c.set_px(x0 + i, y1 - thr_row, thr);

    int prev_y = -1;
    for (int i = 0; i < w; ++i) {
        const int16_t v = g_tof_hist[(g_tof_hist_head + i) % w];
        if (v < 0) { prev_y = -1; continue; }
        const int row = (static_cast<int>(v) * (h - 1) + kTofMaxMm / 2) / kTofMaxMm;
        const int py = y1 - clamp_int(row, 0, h - 1);
        const lv_color_t col = dim_col(v < kProxEnterMm ? c_red() : c_cyan_d(), opa);
        if (prev_y < 0) {
            c.set_px(x0 + i, py, col);
        } else {
            c.draw_vline(x0 + i, prev_y < py ? prev_y : py, prev_y > py ? prev_y : py, col);
        }
        prev_y = py;
    }
}

void draw_readout_big(Canvas &c, int x, int y, const char *cur, const char *prev,
                      const hud_readout::Readout &r, uint32_t now_ms,
                      lv_color_t color, TextAlign align)
{
    if (r.init && now_ms >= r.change_ms &&
        (now_ms - r.change_ms) < hud_readout::kRollMs &&
        prev != nullptr && std::strcmp(cur, prev) != 0) {
        c.draw_text_big_roll(x, y, cur, prev,
                             hud_readout::roll_progress(r, now_ms), color, align);
    } else {
        c.draw_text_big(x, y, cur, color, align);
    }
}

lv_color_t tof_trend_color(uint32_t now_ms, lv_color_t base)
{
    const int t = hud_readout::trend(g_tof_ro, now_ms);
    if (t > 0) return c_cyan();
    if (t < 0) return c_amber();
    return base;
}

void sync_readouts(const hud_ui::HudInput &in)
{
    int hdg = static_cast<int>(std::lround(in.heading_deg)) % 360;
    if (hdg < 0) hdg += 360;
    hud_readout::init(g_tof_ro, in.distance_in_range ? in.distance_mm : 0, in.now_ms);
    hud_readout::init(g_g_ro, hud_readout::g_centi(in.g_force), in.now_ms);
    hud_readout::init(g_hdg_ro, hdg, in.now_ms);
}

// Shared Mark 46 telemetry arc geometry for the normal frame.
void draw_mark46_arcs(Canvas &c, int l1x, int l1y, float z_outer,
                      float a1, float a2, lv_color_t arc1, lv_color_t arc2,
                      lv_color_t arc2h, bool glow)
{
    c.draw_arc(static_cast<float>(l1x), static_cast<float>(l1y), 44.0f * z_outer, a1, a1 + 0.9f, arc1, c_black(), false, 14);
    c.draw_arc(static_cast<float>(l1x), static_cast<float>(l1y), 44.0f * z_outer, a1 + kPi, a1 + kPi + 0.9f, arc1, c_black(), false, 14);
    c.draw_arc(static_cast<float>(l1x), static_cast<float>(l1y), 38.0f * z_outer, a2, a2 + 0.6f, arc2, arc2h, glow, 10);
    c.draw_arc(static_cast<float>(l1x), static_cast<float>(l1y), 38.0f * z_outer, a2 + 2.1f, a2 + 2.8f, arc2, arc2h, glow, 10);
}

void draw_mark3_tick_ring(Canvas &c, int l1x, int l1y, float ring_r, float z_mid,
                          float rot, lv_color_t gc, lv_color_t gd)
{
    c.draw_arc(static_cast<float>(l1x), static_cast<float>(l1y), ring_r, 0.0f, kPi * 2.0f, gd, gd, false, 20);
    for (int i = 0; i < 24; ++i) {
        const float a = rot + (kPi * 2.0f * static_cast<float>(i)) / 24.0f;
        const bool major = (i % 3) == 0;
        const float r0 = ring_r;
        const float r1 = ring_r + (major ? 5.0f : 2.5f) * z_mid;
        c.draw_line(static_cast<int>(std::lround(static_cast<float>(l1x) + std::cos(a) * r0)),
                    static_cast<int>(std::lround(static_cast<float>(l1y) + std::sin(a) * r0)),
                    static_cast<int>(std::lround(static_cast<float>(l1x) + std::cos(a) * r1)),
                    static_cast<int>(std::lround(static_cast<float>(l1y) + std::sin(a) * r1)),
                    major ? gc : gd);
    }
}

void draw_radar_sweep(Canvas &c, int rx, int ry, float rad, float sweep, lv_color_t color)
{
    c.draw_line(rx, ry,
                rx + static_cast<int>(std::lround(std::cos(sweep) * rad)),
                ry + static_cast<int>(std::lround(std::sin(sweep) * rad)),
                color);
}

void render_mark46(Canvas &c, const hud_ui::HudInput &in, hud_parallax::Offset p, float t_sec, const AnimFx &fx)
{
    const bool glow = g_settings.glow;
    const float roll_rad = in.roll_deg * kDegToRad;
    const ModeFrame mf = make_mode_frame(p, fx);
    const int l0x = mf.l0x;
    const int l1x = mf.l1x;
    const int l1y = mf.l1y;
    const int l2x = mf.l2x;
    const int l2y = mf.l2y;
    const int l3x = mf.l3x;
    const int l3y = mf.l3y;

    const int top_y = 4 + static_cast<int>(std::lround(22.0f * (1.0f - fx.top_t)));
    draw_compass_tape(c, l0x, top_y, static_cast<float>(g_hdg_ro.disp),
                      tint_col(c_cyan(), 255, fx.white_mix * 0.4f),
                      tint_col(c_blue(), 255, fx.white_mix * 0.4f),
                      fx.booting ? fx.flank_opa : fx.periph_opa,
                      fx.top_t);

    if (fx.center_opa > 0) {
        // Counter-rotating broken telemetry arcs (spin in on boot, accelerate out on open)
        const float a1 = t_sec * 0.45f + fx.boot_rot_rad + fx.open_rot_rad;
        const float a2 = -t_sec * 0.70f - fx.boot_rot_rad - fx.open_rot_rad;
        const lv_color_t arc1_c = tint_col(c_blue(), fx.center_opa, fx.white_mix);
        const lv_color_t arc2_c = tint_col(c_cyan_d(), fx.center_opa, fx.white_mix);
        const lv_color_t arc2_h = tint_col(c_blue_d(), fx.center_opa, fx.white_mix * 0.5f);
        draw_mark46_arcs(c, l1x, l1y, fx.z_outer, a1, a2,
                         arc1_c, arc2_c, arc2_h, glow);

        // Symmetric crimson outer hex + inner cyan hex + inward arrows
        const float rcx = static_cast<float>(l2x);
        const float rcy = static_cast<float>(l2y - 2);
        const float rot_out = -roll_rad * 0.35f - fx.boot_rot_rad * 0.75f;
        const float rot_in  = -roll_rad * 0.35f + fx.boot_rot_rad * 0.50f;
        c.draw_hex(rcx, rcy, 19.0f * fx.z_mid, 19.0f * fx.z_mid, rot_out,
                   tint_col(c_red(), fx.center_opa, fx.white_mix),
                   tint_col(c_red_h(), fx.center_opa, fx.white_mix * 0.4f),
                   glow, fx.open_p < 0.35f && !fx.booting && fx.center_opa > 200);
        c.draw_hex(rcx, rcy, 11.0f * fx.z_inner, 11.0f * fx.z_inner, rot_in,
                   tint_col(c_cyan(), fx.center_opa, fx.white_mix),
                   tint_col(c_blue_d(), fx.center_opa, fx.white_mix * 0.4f),
                   glow, false);

        const lv_color_t arr_c = tint_col(c_cyan(), fx.center_opa, fx.white_mix);
        for (int i = 0; i < 6; ++i) {
            const float a = (kPi / 3.0f) * static_cast<float>(i) - kPi * 0.5f + rot_out;
            const float vx = std::cos(a) * 19.0f * fx.z_mid;
            const float vy = std::sin(a) * 19.0f * fx.z_mid;
            const float mag = std::sqrt(vx * vx + vy * vy);
            const float scale = mag > 1.0f ? ((4.5f * fx.z_mid) / mag) : 0.0f;
            c.draw_line(static_cast<int>(std::lround(rcx + vx)),
                        static_cast<int>(std::lround(rcy + vy)),
                        static_cast<int>(std::lround(rcx + vx * (1.0f - scale))),
                        static_cast<int>(std::lround(rcy + vy * (1.0f - scale))),
                        arr_c);
        }

        // Center white crosshair with scaling gap
        const int cg = static_cast<int>(std::lround(4.0f * fx.z_inner));
        const int ca = static_cast<int>(std::lround(12.0f * fx.z_inner));
        const lv_color_t cw = dim_col(c_white(), fx.center_opa);
        c.draw_vline(l2x, l2y - 2 - ca, l2y - 2 - cg, cw);
        c.draw_vline(l2x, l2y - 2 + cg, l2y - 2 + ca, cw);
        c.draw_hline(l2x - ca, l2x - cg, l2y - 2, cw);
        c.draw_hline(l2x + cg, l2x + ca, l2y - 2, cw);
    }

    const bool lock_active = timer_active(in.now_ms, g_lock_until_ms) && !fx.booting;
    if (fx.center_opa > 0) {
        const int hw = static_cast<int>(std::lround((lock_active ? 18.0f : 42.0f) * fx.z_outer));
        const int hh = static_cast<int>(std::lround((lock_active ? 12.0f : 27.0f) * fx.z_outer));
        const int arm = static_cast<int>(std::lround(7.0f * fx.z_mid));
        c.draw_corner_brackets(l3x, l3y - 2, hw, hh, arm,
                               tint_col(c_red(), fx.center_opa, fx.white_mix),
                               tint_col(c_red_h(), fx.center_opa, fx.white_mix * 0.4f), glow);
    }

    if (fx.flank_opa > 0) {
        const int imu_act = clamp_int(
            static_cast<int>(std::fabs(in.g_force - 1.0f) * 55.0f +
                             std::fabs(in.yaw_dps) * 0.55f +
                             std::fabs(in.pitch_dps) * 0.45f),
            6, 100);
        const int l_pct = static_cast<int>(std::lround(static_cast<float>(imu_act) * fx.bar_fill_t));
        const int r_pct = static_cast<int>(std::lround(static_cast<float>((in.distance_mm * 100) / kTofMaxMm) * fx.bar_fill_t));

        draw_flank_pair(c, fx, l_pct, r_pct,
                        FlankPalette{tint_col(c_blue(), fx.flank_opa, fx.white_mix * 0.5f),
                                     tint_col(c_cyan(), fx.flank_opa, fx.white_mix * 0.5f),
                                     tint_col(c_crimson(), fx.flank_opa, fx.white_mix * 0.5f),
                                     tint_col(c_red(), fx.flank_opa, fx.white_mix * 0.5f),
                                     dim_col(c_blue_d(), fx.flank_opa)});
    }

    if (fx.booting || fx.periph_opa > 0) {
        const hud_status::Snapshot status = hud_status::classify(
            in.imu_available, in.distance_in_range, g_prox_active,
            in.wifi_clients, in.eye_on, in.clock_valid);
        const hud_status::State states[hud_status::kHexCount] = {
            status.imu, status.tof, status.ap, status.eyes, status.clock};
        const hud_status::Channel channels[hud_status::kHexCount] = {
            hud_status::Channel::Imu, hud_status::Channel::Tof,
            hud_status::Channel::Ap, hud_status::Channel::Eyes,
            hud_status::Channel::Clock};
        for (int i = 0; i < hud_status::kHexCount; ++i) {
            const float hu = fx.booting
                ? hud_status::reveal(i, fx.boot_p)
                : 1.0f;
            if (hu <= 0.05f) continue;
            const uint8_t hopa = fx.booting
                ? static_cast<uint8_t>(std::lround(255.0f * hu))
                : fx.periph_opa;
            if (hopa == 0) continue;
            const float px = static_cast<float>(hud_status::kHexX[i]) +
                             hud_status::kRevealSlideXPx * (1.0f - hu);
            const float py = static_cast<float>(hud_status::kHexY[i]) -
                             hud_status::kRevealSlideYPx * (1.0f - hu);
            const hud_status::Tone tn = hud_status::tone(channels[i], states[i]);
            const lv_color_t base = status_tone_color(tn);
            const lv_color_t col = dim_col(base, hopa);
            // Clock unsynced blinks at 1 Hz. Keep a dim amber outline so the
            // slot never looks like a missing subsystem; only the C blinks.
            const bool clock_dark = (i == 4 && states[i] == hud_status::State::Degraded &&
                                     !hud_status::clock_visible(in.now_ms));
            const lv_color_t hex_col = clock_dark
                ? dim_col(base, static_cast<uint8_t>((static_cast<unsigned>(hopa) * 96U) / 255U))
                : col;
            const int lx = static_cast<int>(std::lround(px));
            const int ly = static_cast<int>(std::lround(py));
            c.draw_hex(px, py, hud_status::kHexRadiusPx * hu,
                       hud_status::kHexRadiusPx * hu, 0.0f, hex_col, c_black(), false, false);
            if (clock_dark) continue;
            char letter[2] = {hud_status::kLetters[i], '\0'};
            c.draw_text(lx, ly + hud_status::kLetterOffsetY, letter, col,
                        TextAlign::Center);
        }
    }

    if (fx.periph_opa > 0) {
        char dist_buf[20];
        char dist_prev[20];
        if (!in.distance_in_range) {
            std::snprintf(dist_buf, sizeof(dist_buf), ">2000 MM");
            std::snprintf(dist_prev, sizeof(dist_prev), ">2000 MM");
        } else {
            std::snprintf(dist_buf, sizeof(dist_buf), "%d MM", g_tof_ro.disp);
            std::snprintf(dist_prev, sizeof(dist_prev), "%d MM", g_tof_ro.prev_disp);
        }
        draw_readout_big(c, l2x, l2y + 18, dist_buf, dist_prev, g_tof_ro, in.now_ms,
                         dim_col(tof_trend_color(in.now_ms, c_white()), fx.periph_opa),
                         TextAlign::Center);

        char clk[16];
        format_clock(in, clk, sizeof(clk));
        char top_r[24];
        std::snprintf(top_r, sizeof(top_r), "%s / %.1fC", clk, in.temp_c);

        c.draw_text(kSlotLeftX, kSlotTopY, "MK46.PRO", dim_col(c_cyan(), fx.periph_opa));
        if (lock_active) {
            char lk[24];
            std::snprintf(lk, sizeof(lk), "RNG.LOCK %d", g_locked_dist_mm);
            c.draw_text(kSlotLeftX, kSlotRow2Y, lk, dim_col(c_red(), fx.periph_opa));
        } else if (g_prox_active) {
            c.draw_text(kSlotLeftX, kSlotRow2Y, "PROX <300MM", dim_col(c_red(), fx.periph_opa));
        } else {
            c.draw_text(kSlotLeftX, kSlotRow2Y, in.imu_available ? "IMU // ACTV" : "SIM // ACTV", dim_col(c_cyan_d(), fx.periph_opa));
        }
        c.draw_text(kSlotRightX, kSlotTopY, top_r, dim_col(c_cyan(), fx.periph_opa), TextAlign::Right);
        c.draw_text(kSlotRightX, kSlotRow2Y, in.eye_on ? "EYES: ON" : "EYES: OFF", dim_col(c_cyan_d(), fx.periph_opa), TextAlign::Right);
        c.draw_text(kSlotRightX, kSlotBottomY, in.wifi_clients > 0 ? "AP: LINK" : "AP: RDY", dim_col(c_cyan(), fx.periph_opa), TextAlign::Right);
        draw_tof_sparkline(c, l2x, l2y + 27, fx.periph_opa);
    }
}

void render_mark2(Canvas &c, const hud_ui::HudInput &in, hud_parallax::Offset p, float t_sec, const AnimFx &fx)
{
    const bool glow = g_settings.glow;
    const float roll_rad = in.roll_deg * kDegToRad;
    const float pitch_rad = in.pitch_deg * kDegToRad;
    const ModeFrame mf = make_mode_frame(p, fx);
    const int l0x = mf.l0x;
    const int l1x = mf.l1x;
    const int l1y = mf.l1y;
    const int l2x = mf.l2x;
    const int l2y = mf.l2y;
    const int l3x = mf.l3x;
    const int l3y = mf.l3y;

    const int top_y = 4 + static_cast<int>(std::lround(22.0f * (1.0f - fx.top_t)));
    draw_compass_tape(c, l0x, top_y, static_cast<float>(g_hdg_ro.disp),
                      tint_col(c_ice(), 255, fx.white_mix * 0.4f),
                      tint_col(c_ice_d(), 255, fx.white_mix * 0.4f),
                      fx.booting ? fx.flank_opa : fx.periph_opa,
                      fx.top_t);

    if (fx.center_opa > 0) {
        const lv_color_t ic = tint_col(c_ice(), fx.center_opa, fx.white_mix);
        const lv_color_t id = tint_col(c_ice_d(), fx.center_opa, fx.white_mix * 0.5f);
        const lv_color_t ih = tint_col(c_ice_h(), fx.center_opa, fx.white_mix * 0.4f);

        // Graded calibration ruler ring with slowly rotating 40-step ticks.
        const float rot_a = t_sec * 0.20f + fx.boot_rot_rad * 0.9f + fx.open_rot_rad * 0.5f;
        c.draw_arc(static_cast<float>(l1x), static_cast<float>(l1y), 44.0f * fx.z_outer,
                   0.0f, kPi * 2.0f, id, ih, false, 44);
        for (int i = 0; i < 40; ++i) {
            const float a = rot_a + (kPi * 2.0f * static_cast<float>(i)) / 40.0f;
            const bool major = (i % 5) == 0;
            const float r0 = 44.0f * fx.z_outer;
            const float r1 = r0 + (major ? 4.0f : 2.0f) * fx.z_mid;
            c.draw_line(static_cast<int>(std::lround(static_cast<float>(l1x) + std::cos(a) * r0)),
                        static_cast<int>(std::lround(static_cast<float>(l1y) + std::sin(a) * r0)),
                        static_cast<int>(std::lround(static_cast<float>(l1x) + std::cos(a) * r1)),
                        static_cast<int>(std::lround(static_cast<float>(l1y) + std::sin(a) * r1)),
                        major ? ic : id);
        }

        // Four counter-rotating calibration arcs on the middle ring.
        const float rot_b = -t_sec * 0.30f - fx.boot_rot_rad * 0.6f - fx.open_rot_rad;
        for (int q = 0; q < 4; ++q) {
            const float a = rot_b + static_cast<float>(q) * (kPi * 0.5f);
            c.draw_arc(static_cast<float>(l1x), static_cast<float>(l1y), 35.0f * fx.z_outer,
                       a, a + 0.55f, ic, ih, glow, 12);
        }

        // Inner calibration circle with cardinal reference ticks.
        c.draw_arc(static_cast<float>(l2x), static_cast<float>(l2y), 16.0f * fx.z_mid,
                   0.0f, kPi * 2.0f, id, ih, false, 20);
        for (int q = 0; q < 4; ++q) {
            const float a = static_cast<float>(q) * (kPi * 0.5f) - roll_rad * 0.25f;
            c.draw_line(static_cast<int>(std::lround(static_cast<float>(l2x) + std::cos(a) * 16.0f * fx.z_mid)),
                        static_cast<int>(std::lround(static_cast<float>(l2y) + std::sin(a) * 16.0f * fx.z_mid)),
                        static_cast<int>(std::lround(static_cast<float>(l2x) + std::cos(a) * 21.0f * fx.z_inner)),
                        static_cast<int>(std::lround(static_cast<float>(l2y) + std::sin(a) * 21.0f * fx.z_inner)),
                        ic);
        }

        // Blueprint test horizon: roll-stabilized reference line from the real IMU attitude.
        const float hz_dy = static_cast<float>(clamp_int(
            static_cast<int>(std::lround(-std::tan(pitch_rad) * kFocal240)), -44, 44)) * fx.z_mid;
        const float hcr = std::cos(-roll_rad);
        const float hsr = std::sin(-roll_rad);
        auto hz_pt = [&](float lx, int &ox, int &oy) {
            ox = l2x + static_cast<int>(std::lround(lx * hcr - hz_dy * hsr));
            oy = l2y + static_cast<int>(std::lround(lx * hsr + hz_dy * hcr));
        };
        int hx0, hy0, hx1, hy1;
        hz_pt(-52.0f * fx.z_outer, hx0, hy0);
        hz_pt(-12.0f * fx.z_inner, hx1, hy1);
        c.draw_line_glow(hx0, hy0, hx1, hy1, ic, ih, glow);
        hz_pt(12.0f * fx.z_inner, hx0, hy0);
        hz_pt(52.0f * fx.z_outer, hx1, hy1);
        c.draw_line_glow(hx0, hy0, hx1, hy1, ic, ih, glow);
        hz_pt(-52.0f * fx.z_outer, hx0, hy0);
        c.draw_line(hx0, hy0, hx0 + static_cast<int>(std::lround(3.0f * hcr)),
                    hy0 + static_cast<int>(std::lround(3.0f * hsr)), ic);
        hz_pt(52.0f * fx.z_outer, hx1, hy1);
        c.draw_line(hx1, hy1, hx1 - static_cast<int>(std::lround(3.0f * hcr)),
                    hy1 - static_cast<int>(std::lround(3.0f * hsr)), ic);

        // Crisp numeric pitch / roll / G-load test readouts under the reticle.
        char buf[24];
        std::snprintf(buf, sizeof(buf), "P%+03d R%+03d",
                      static_cast<int>(std::lround(in.pitch_deg)),
                      static_cast<int>(std::lround(in.roll_deg)));
        c.draw_text(l2x, l2y + 20, buf, dim_col(c_ice(), fx.center_opa), TextAlign::Center);
        char gtxt[8];
        hud_readout::format_g1(gtxt, sizeof(gtxt), g_g_ro.disp);
        std::snprintf(buf, sizeof(buf), "G %s", gtxt);
        c.draw_text(l2x, l2y + 27, buf, dim_col(c_white(), fx.center_opa), TextAlign::Center);

        // Minimal white crosshair and blueprint corner framing.
        const int cg = clamp_int(static_cast<int>(std::lround(3.0f * fx.z_inner)), 2, 8);
        const int ca = clamp_int(static_cast<int>(std::lround(10.0f * fx.z_inner)), 6, 24);
        const lv_color_t cw = dim_col(c_white(), fx.center_opa);
        c.draw_vline(l2x, l2y - ca, l2y - cg, cw);
        c.draw_vline(l2x, l2y + cg, l2y + ca, cw);
        c.draw_hline(l2x - ca, l2x - cg, l2y, cw);
        c.draw_hline(l2x + cg, l2x + ca, l2y, cw);
        c.fill_rect(l2x - 1, l2y - 1, 2, 2, cw);

        c.draw_corner_brackets(l3x, l3y,
                               static_cast<int>(std::lround(34.0f * fx.z_outer)),
                               static_cast<int>(std::lround(24.0f * fx.z_outer)),
                               static_cast<int>(std::lround(6.0f * fx.z_mid)),
                               tint_col(c_ice_d(), fx.center_opa, fx.white_mix * 0.4f), ih, glow);
    }

    if (fx.flank_opa > 0) {
        const int imu_act = clamp_int(
            static_cast<int>(std::lround(std::fabs(in.g_force - 1.0f) * 55.0f +
                                         std::fabs(in.yaw_dps) * 0.55f +
                                         std::fabs(in.pitch_dps) * 0.45f)),
            6, 100);
        const int imu_n = (imu_act * 14 + 50) / 100;
        const bool tof_ok = in.distance_in_range;
        const int dist_pct = tof_ok ? clamp_int((in.distance_mm * 100) / kTofMaxMm, 0, 100) : 0;
        const int dist_n = (dist_pct * 14 + 50) / 100;

        // Raw telemetry tick ladders: left IMU activity, right ToF distance.
        for (int side = 0; side < 2; ++side) {
            const bool right = (side == 1);
            const int lit_total = right ? dist_n : imu_n;
            for (int i = 0; i < 14; ++i) {
                const float tu = fx.booting
                    ? smoothstep(0.42f + static_cast<float>(i) * 0.018f,
                                 0.58f + static_cast<float>(i) * 0.018f, fx.boot_p)
                    : 1.0f;
                if (tu <= 0.05f) continue;
                const int lit_n = fx.booting
                    ? static_cast<int>(std::lround(static_cast<float>(lit_total) * fx.bar_fill_t))
                    : lit_total;
                const bool lit = i < lit_n;
                const int ty = 18 + i * 7;
                const int len = ((i % 4) == 0) ? 5 : 3;
                const uint8_t topa = static_cast<uint8_t>(std::lround(tu * static_cast<float>(fx.flank_opa)));
                const lv_color_t tc = dim_col(lit ? c_ice() : c_ice_h(), topa);
                if (right) c.draw_hline(kW - len, kW - 1, ty, tc);
                else       c.draw_hline(0, len - 1, ty, tc);
            }
        }
    }

    if (fx.periph_opa > 0) {
        char tof_buf[20];
        if (!in.distance_in_range) std::snprintf(tof_buf, sizeof(tof_buf), "TOF >2000");
        else std::snprintf(tof_buf, sizeof(tof_buf), "TOF %dMM", g_tof_ro.disp);
        c.draw_text(kSlotLeftX, kSlotTopY, "MK2.TEST", dim_col(c_ice(), fx.periph_opa));
        c.draw_text(kSlotLeftX, kSlotRow2Y, tof_buf, dim_col(g_prox_active ? c_red() : c_ice_d(), fx.periph_opa));

        char clk[16];
        format_clock(in, clk, sizeof(clk));
        c.draw_text(kSlotRightX, kSlotTopY, clk, dim_col(c_ice(), fx.periph_opa), TextAlign::Right);
        char tmp_buf[16];
        std::snprintf(tmp_buf, sizeof(tmp_buf), "%.1fC", in.temp_c);
        c.draw_text(kSlotRightX, kSlotRow2Y, tmp_buf, dim_col(c_ice_d(), fx.periph_opa), TextAlign::Right);
        c.draw_text(4, 126, "RAW TLM", dim_col(c_ice_d(), fx.periph_opa));
        const bool prox = g_prox_active;
        const char *rng_txt = !in.distance_in_range ? "RNG FAR" : (prox ? "PROX <300" : "RNG OK");
        c.draw_text(kSlotRightX, kSlotBottomY, rng_txt,
                    dim_col(prox ? c_red() : (!in.distance_in_range ? c_ice_d() : c_ice()), fx.periph_opa),
                    TextAlign::Right);
    }

    // Minimal red frost / HIGH G caution flash from the real accelerometer G-load.
    const bool high_g = (in.g_force > 2.2f);
    if (high_g && fx.periph_opa > 0 && !fx.booting) {
        const bool blink = ((in.now_ms / 160U) & 1U) == 0U;
        if (blink) {
            const lv_color_t fr = dim_col(c_red(), fx.periph_opa);
            const lv_color_t fh = dim_col(c_red_h(), fx.periph_opa);
            const int corner_x[4] = {0, kW - 1, 0, kW - 1};
            const int corner_y[4] = {0, 0, kH - 1, kH - 1};
            for (int i = 0; i < 4; ++i) {
                const int dx = (i & 1) ? -1 : 1;
                const int dy = (i & 2) ? -1 : 1;
                const int len = 9 + i * 2;
                c.draw_line(corner_x[i], corner_y[i],
                            corner_x[i] + dx * len, corner_y[i] + dy * (len / 3), fr);
                c.draw_line(corner_x[i], corner_y[i],
                            corner_x[i] + dx * (len / 3), corner_y[i] + dy * len, fr);
                c.draw_line(corner_x[i] + dx * 3, corner_y[i] + dy * 5,
                            corner_x[i] + dx * 7, corner_y[i] + dy * 2, fh);
                c.draw_line(corner_x[i] + dx * 5, corner_y[i] + dy * 3,
                            corner_x[i] + dx * 2, corner_y[i] + dy * 7, fh);
            }
            c.fill_rect(kCx - 50, 16, 100, 11, c_black(), 210);
            c.draw_rect(kCx - 50, 16, 100, 11, dim_col(c_red(), fx.periph_opa));
            c.draw_text(kCx, 19, "HIGH G // LIMIT", dim_col(c_white(), fx.periph_opa), TextAlign::Center);
        }
    }
}

void draw_mark3_bracket(Canvas &c, int x0, int y0, int sx, int sy, int arm,
                        uint8_t opa)
{
    if (arm < 10 || opa == 0) return;
    const lv_color_t gc = dim_col(c_gold(), opa);
    const lv_color_t gd = dim_col(c_gold_d(), opa);
    const lv_color_t cc = dim_col(c_cyan_d(), opa);
    c.draw_line_glow(x0, y0 + sy * arm, x0, y0, gc, gc, false);
    c.draw_line_glow(x0, y0, x0 + sx * arm, y0, gc, gc, false);
    c.draw_line(x0 + sx * 3, y0 + sy * 3, x0 + sx * 3, y0 + sy * (arm - 4), gd);
    c.draw_line(x0 + sx * 3, y0 + sy * 3, x0 + sx * (arm - 4), y0 + sy * 3, gd);
    c.draw_line(x0 + sx * 3, y0 + sy * 9, x0 + sx * 9, y0 + sy * 3, gc);
    c.draw_line(x0 + sx * (arm - 7), y0, x0 + sx * (arm - 7), y0 + sy * 3, cc);
    c.draw_line(x0, y0 + sy * (arm - 7), x0 + sx * 3, y0 + sy * (arm - 7), cc);
}

void draw_mark3_gauge(Canvas &c, int cx, int cy, float a_from, float a_to, bool from_end,
                      float reveal, float fill, lv_color_t fill_col, lv_color_t halo,
                      uint8_t opa, float scale)
{
    if (opa == 0 || reveal <= 0.01f) return;
    const float r = 68.0f * scale;
    const float span = a_to - a_from;
    const float rev_start = from_end ? (a_to - span * reveal) : a_from;
    const float rev_end = from_end ? a_to : (a_from + span * reveal);
    const lv_color_t tr = dim_col(c_gold_d(), opa);
    const lv_color_t fc = dim_col(fill_col, opa);
    // Trimmed step counts keep Mark III inside the measured host frame budget.
    c.draw_arc(static_cast<float>(cx), static_cast<float>(cy), r - 2.0f,
               rev_start, rev_end, tr, tr, false, 4);
    c.draw_arc(static_cast<float>(cx), static_cast<float>(cy), r + 2.0f,
               rev_start, rev_end, tr, tr, false, 4);

    const float fv = (fill < reveal) ? fill : reveal;
    if (fv > 0.02f) {
        const float fill_start = from_end ? (a_to - span * fv) : a_from;
        const float fill_end = from_end ? a_to : (a_from + span * fv);
        c.draw_arc(static_cast<float>(cx), static_cast<float>(cy), r - 2.0f,
                   fill_start, fill_end, fc, dim_col(halo, opa), g_settings.glow, 4);
        c.draw_arc(static_cast<float>(cx), static_cast<float>(cy), r + 2.0f,
                   fill_start, fill_end, fc, fc, false, 4);
        const float tip = from_end ? fill_start : fill_end;
        const float ex = std::cos(tip);
        const float ey = std::sin(tip);
        c.draw_line(static_cast<int>(std::lround(static_cast<float>(cx) + ex * (r - 5.0f))),
                    static_cast<int>(std::lround(static_cast<float>(cy) + ey * (r - 5.0f))),
                    static_cast<int>(std::lround(static_cast<float>(cx) + ex * (r + 5.0f))),
                    static_cast<int>(std::lround(static_cast<float>(cy) + ey * (r + 5.0f))),
                    dim_col(c_white(), opa));
    }

    for (int i = 0; i <= 4; ++i) {
        const float a = rev_start + (rev_end - rev_start) * (static_cast<float>(i) / 4.0f);
        const float t0 = r + 5.0f;
        const float t1 = r + 8.0f;
        c.draw_line(static_cast<int>(std::lround(static_cast<float>(cx) + std::cos(a) * t0)),
                    static_cast<int>(std::lround(static_cast<float>(cy) + std::sin(a) * t0)),
                    static_cast<int>(std::lround(static_cast<float>(cx) + std::cos(a) * t1)),
                    static_cast<int>(std::lround(static_cast<float>(cy) + std::sin(a) * t1)),
                    tr);
    }
}

void render_mark3(Canvas &c, const hud_ui::HudInput &in, hud_parallax::Offset p, const AnimFx &fx)
{
    const float p_damp = (1.0f - fx.open_p) * (fx.booting ? smoothstep(0.60f, 0.95f, fx.boot_p) : 1.0f);

    const int gx = kCx + static_cast<int>(std::lround(p.x * 0.35f * p_damp));
    const int gy = kCy + static_cast<int>(std::lround(p.y * 0.35f * p_damp));
    const int l1x = kCx + static_cast<int>(std::lround(p.x * 0.65f * p_damp));
    const int l1y = kCy + static_cast<int>(std::lround(p.y * 0.65f * p_damp));
    const int l2x = kCx + static_cast<int>(std::lround(p.x * p_damp));
    const int l2y = kCy + static_cast<int>(std::lround(p.y * p_damp));

    const int imu_act = clamp_int(
        static_cast<int>(std::lround(std::fabs(in.g_force - 1.0f) * 55.0f +
                                     std::fabs(in.yaw_dps) * 0.55f +
                                     std::fabs(in.pitch_dps) * 0.45f)),
        0, 100);
    const bool tof_ok = in.distance_in_range;
    const int dist_pct = tof_ok ? clamp_int((in.distance_mm * 100) / kTofMaxMm, 0, 100) : 0;
    const float reveal = fx.booting ? fx.split_t : 1.0f;
    const float fill_t = fx.booting ? fx.bar_fill_t : 1.0f;
    const float load_fill = (static_cast<float>(imu_act) / 100.0f) * fill_t;
    const float tof_fill = (static_cast<float>(dist_pct) / 100.0f) * fill_t;

    // Dual curved edge gauges: left = IMU activity, right = ToF distance.
    if (fx.flank_opa > 0) {
        draw_mark3_gauge(c, gx, gy, 2.20f, 4.08f, false, reveal, load_fill,
                         c_gold(), c_gold_h(), fx.flank_opa, fx.z_outer);
        draw_mark3_gauge(c, gx, gy, 5.343f, 7.223f, true, reveal, tof_fill,
                         c_cyan(), c_blue_d(), fx.flank_opa, fx.z_outer);
    }

    // Machined corner framing.
    if (fx.periph_opa > 0) {
        const int arm = clamp_int(
            static_cast<int>(std::lround(22.0f * (fx.booting ? fx.top_t : 1.0f))), 0, 22);
        const int hx = static_cast<int>(std::lround(112.0f * fx.z_outer));
        const int vy = static_cast<int>(std::lround(57.0f * fx.z_outer));
        draw_mark3_bracket(c, kCx - hx, kCy - vy, 1, 1, arm, fx.periph_opa);
        draw_mark3_bracket(c, kCx + hx, kCy - vy, -1, 1, arm, fx.periph_opa);
        draw_mark3_bracket(c, kCx - hx, kCy + vy, 1, -1, arm, fx.periph_opa);
        draw_mark3_bracket(c, kCx + hx, kCy + vy, -1, -1, arm, fx.periph_opa);
    }

    // Classic circular reticle with segmented ticks driven by the measured gyro rates.
    if (fx.center_opa > 0) {
        const lv_color_t gc = tint_col(c_gold(), fx.center_opa, fx.white_mix);
        const lv_color_t gd = tint_col(c_gold_d(), fx.center_opa, fx.white_mix * 0.5f);
        const lv_color_t cc = tint_col(c_cyan(), fx.center_opa, fx.white_mix);

        const float rot = g_mark3_rot_rad + fx.boot_rot_rad * 0.8f + fx.open_rot_rad;
        const float rot2 = -g_mark3_rot_rad * 0.55f - fx.boot_rot_rad * 0.5f - fx.open_rot_rad * 0.7f;
        const float ring_r = 30.0f * fx.z_mid;

        draw_mark3_tick_ring(c, l1x, l1y, ring_r, fx.z_mid, rot, gc, gd);
        for (int q = 0; q < 4; ++q) {
            const float a = rot2 + static_cast<float>(q) * (kPi * 0.5f);
            c.draw_arc(static_cast<float>(l2x), static_cast<float>(l2y), 20.0f * fx.z_inner,
                       a, a + 0.55f, cc, cc, false, 6);
        }

        const int cg = clamp_int(static_cast<int>(std::lround(4.0f * fx.z_inner)), 2, 10);
        const int ca = clamp_int(static_cast<int>(std::lround(11.0f * fx.z_inner)), 5, 28);
        const lv_color_t cw = dim_col(c_white(), fx.center_opa);
        c.draw_vline(l2x, l2y - ca, l2y - cg, cw);
        c.draw_vline(l2x, l2y + cg, l2y + ca, cw);
        c.draw_hline(l2x - ca, l2x - cg, l2y, cw);
        c.draw_hline(l2x + cg, l2x + ca, l2y, cw);
        c.fill_rect(l2x - 1, l2y - 1, 2, 2, cw);
    }

    if (fx.periph_opa > 0) {
        char buf[28];
        c.draw_text(kCx, 3, "MK3.CLASSIC", dim_col(c_gold(), fx.periph_opa), TextAlign::Center);
        char clk[16];
        format_clock(in, clk, sizeof(clk));
        std::snprintf(buf, sizeof(buf), "%s / %.1fC", clk, in.temp_c);
        c.draw_text(kCx, 11, buf, dim_col(c_gold_d(), fx.periph_opa), TextAlign::Center);

        c.draw_text(14, 44, "IMU", dim_col(c_gold(), fx.periph_opa));
        std::snprintf(buf, sizeof(buf), "%d%%", imu_act);
        c.draw_text_big(30, 42, buf, dim_col(c_gold(), fx.periph_opa));
        c.draw_text(14, 53, "G", dim_col(c_white(), fx.periph_opa));
        char g_prev[16];
        hud_readout::format_g2(buf, sizeof(buf), g_g_ro.disp);
        hud_readout::format_g2(g_prev, sizeof(g_prev), g_g_ro.prev_disp);
        draw_readout_big(c, 30, 51, buf, g_prev, g_g_ro, in.now_ms,
                         dim_col(c_white(), fx.periph_opa), TextAlign::Left);

        c.draw_text(226, 44, "TOF", dim_col(c_gold_d(), fx.periph_opa), TextAlign::Right);
        char tof_prev[16];
        if (tof_ok) {
            std::snprintf(buf, sizeof(buf), "%d", g_tof_ro.disp);
            std::snprintf(tof_prev, sizeof(tof_prev), "%d", g_tof_ro.prev_disp);
        } else {
            std::snprintf(buf, sizeof(buf), ">2000");
            std::snprintf(tof_prev, sizeof(tof_prev), ">2000");
        }
        draw_readout_big(c, 226, 51, buf, tof_prev, g_tof_ro, in.now_ms,
                         dim_col(tof_ok ? tof_trend_color(in.now_ms, c_cyan()) : c_cyan_d(),
                                 fx.periph_opa), TextAlign::Right);

        std::snprintf(buf, sizeof(buf), "P%+03d R%+03d",
                      static_cast<int>(std::lround(in.pitch_deg)),
                      static_cast<int>(std::lround(in.roll_deg)));
        c.draw_text(kCx, 124, buf, dim_col(c_gold_d(), fx.periph_opa), TextAlign::Center);
    }
}

void render_mark42(Canvas &c, const hud_ui::HudInput &in, hud_parallax::Offset p, const AnimFx &fx)
{
    const bool glow = g_settings.glow;
    const float roll_rad = in.roll_deg * kDegToRad;
    const float p_damp = (1.0f - fx.open_p) * (fx.booting ? smoothstep(0.60f, 0.95f, fx.boot_p) : 1.0f);
    const int l0x = kCx + static_cast<int>(std::lround(p.x * 0.25f * p_damp));
    const int gx  = kCx + static_cast<int>(std::lround(p.x * 0.40f * p_damp));
    const int gy  = kCy + static_cast<int>(std::lround(p.y * 0.40f * p_damp));
    const int l1x = kCx + static_cast<int>(std::lround(p.x * 0.70f * p_damp));
    const int l1y = kCy + static_cast<int>(std::lround(p.y * 0.70f * p_damp));
    const int l2x = kCx + static_cast<int>(std::lround(p.x * p_damp));
    const int l2y = kCy + static_cast<int>(std::lround(p.y * p_damp));

    const int top_y = 4 + static_cast<int>(std::lround(18.0f * (1.0f - fx.top_t)));
    draw_compass_tape(c, l0x, top_y, static_cast<float>(g_hdg_ro.disp),
                      tint_col(c_mk42_gold(), 255, fx.white_mix * 0.4f),
                      tint_col(c_mk42_gold_d(), 255, fx.white_mix * 0.4f),
                      fx.booting ? fx.flank_opa : fx.periph_opa,
                      fx.top_t);

    const int imu_act = clamp_int(
        static_cast<int>(std::lround(std::fabs(in.g_force - 1.0f) * 55.0f +
                                     std::fabs(in.yaw_dps) * 0.55f +
                                     std::fabs(in.pitch_dps) * 0.45f)),
        0, 100);
    const bool tof_ok = in.distance_in_range;
    const int dist_pct = tof_ok ? clamp_int((in.distance_mm * 100) / kTofMaxMm, 0, 100) : 0;

    // Holographic modular side wings (angled Cantina Creative frames + real IMU/ToF bars).
    if (fx.flank_opa > 0) {
        const lv_color_t wg = dim_col(c_mk42_gold(), fx.flank_opa);
        const lv_color_t wgd = dim_col(c_mk42_gold_d(), fx.flank_opa);
        const lv_color_t wgh = dim_col(c_mk42_gold_h(), fx.flank_opa);
        const lv_color_t wc = dim_col(c_mk42_cyan(), fx.flank_opa);
        const lv_color_t wcd = dim_col(c_mk42_cyan_d(), fx.flank_opa);
        const int slide = fx.booting ? static_cast<int>(std::lround(34.0f * (1.0f - fx.split_t))) : 0;
        const int bh_half = clamp_int(static_cast<int>(std::lround(30.0f * (fx.booting ? fx.bar_h_t : 1.0f))), 6, 30);
        const int wy0 = gy - bh_half;
        const int wy1 = gy + bh_half;

        const int lx0 = clamp_int(gx - 114 + slide, 4, kCx - 46);
        const int lx1 = lx0 + 40;
        c.draw_line_glow(lx0 + 6, wy0, lx1 - 6, wy0, wg, wgh, glow);
        c.draw_line(lx1 - 6, wy0, lx1, wy0 + 6, wgd);
        c.draw_line(lx0, wy0 + 6, lx0 + 6, wy0, wg);
        c.draw_line_glow(lx0, wy0 + 6, lx0, wy1 - 6, wg, wgh, glow);
        c.draw_line(lx0, wy1 - 6, lx0 + 6, wy1, wg);
        c.draw_line_glow(lx0 + 6, wy1, lx1 - 6, wy1, wg, wgh, glow);
        c.draw_line(lx1 - 6, wy1, lx1, wy1 - 6, wgd);

        const int rx1 = clamp_int(gx + 114 - slide, kCx + 46, kW - 5);
        const int rx0 = rx1 - 40;
        c.draw_line_glow(rx0 + 6, wy0, rx1 - 6, wy0, wg, wgh, glow);
        c.draw_line(rx0 + 6, wy0, rx0, wy0 + 6, wgd);
        c.draw_line(rx1 - 6, wy0, rx1, wy0 + 6, wg);
        c.draw_line_glow(rx1, wy0 + 6, rx1, wy1 - 6, wg, wgh, glow);
        c.draw_line(rx1, wy1 - 6, rx1 - 6, wy1, wg);
        c.draw_line_glow(rx0 + 6, wy1, rx1 - 6, wy1, wg, wgh, glow);
        c.draw_line(rx0, wy1 - 6, rx0 + 6, wy1, wgd);

        const float fill_t = fx.booting ? fx.bar_fill_t : 1.0f;
        const int l_lit = static_cast<int>(std::lround((static_cast<float>(imu_act) / 100.0f) * fill_t * 10.0f));
        const int r_lit = static_cast<int>(std::lround((static_cast<float>(dist_pct) / 100.0f) * fill_t * 10.0f));
        const lv_color_t r_col = g_prox_active ? dim_col(c_red(), fx.flank_opa) : wc;
        for (int i = 0; i < 10; ++i) {
            const int sy = wy1 - 6 - i * 5;
            if (sy <= wy0 + 4) break;
            c.fill_rect(lx0 + 4, sy, 4, 3, (i < l_lit) ? wg : wgh);
            c.fill_rect(rx1 - 8, sy, 4, 3, (i < r_lit) ? r_col : wcd);
        }
    }

    // Center modular reticle & holographic targeting diamond.
    if (fx.center_opa > 0) {
        const lv_color_t gc = tint_col(c_mk42_gold(), fx.center_opa, fx.white_mix);
        const lv_color_t gd = tint_col(c_mk42_gold_d(), fx.center_opa, fx.white_mix * 0.5f);
        const lv_color_t gh = tint_col(c_mk42_gold_h(), fx.center_opa, fx.white_mix * 0.3f);
        const lv_color_t cc = tint_col(c_mk42_cyan(), fx.center_opa, fx.white_mix);
        const lv_color_t cd = tint_col(c_mk42_cyan_d(), fx.center_opa, fx.white_mix * 0.4f);
        const lv_color_t cw = dim_col(c_white(), fx.center_opa);

        const float rot1 = g_mark42_rot_rad + fx.boot_rot_rad * 0.7f + fx.open_rot_rad;
        const float rot2 = -g_mark42_rot_rad * 0.6f - fx.boot_rot_rad * 0.5f - fx.open_rot_rad * 0.7f;
        const float r_out = 32.0f * fx.z_mid;

        for (int i = 0; i < 6; ++i) {
            const float a = rot1 + (kPi * 2.0f * static_cast<float>(i)) / 6.0f;
            const bool gold_seg = (i & 1) == 0;
            const float span = gold_seg ? 0.62f : 0.42f;
            c.draw_arc(static_cast<float>(l1x), static_cast<float>(l1y), r_out,
                       a, a + span, gold_seg ? gc : cc, gold_seg ? gh : cd, glow, 8);
            const float na = a + span * 0.5f;
            const float nr0 = r_out + 1.0f;
            const float nr1 = r_out + 4.5f * fx.z_mid;
            c.draw_line(static_cast<int>(std::lround(static_cast<float>(l1x) + std::cos(na) * nr0)),
                        static_cast<int>(std::lround(static_cast<float>(l1y) + std::sin(na) * nr0)),
                        static_cast<int>(std::lround(static_cast<float>(l1x) + std::cos(na) * nr1)),
                        static_cast<int>(std::lround(static_cast<float>(l1y) + std::sin(na) * nr1)),
                        gold_seg ? gd : cc);
        }

        // Inner asymmetrical modular brackets rotating counter to outer ring.
        const float r_in = 17.0f * fx.z_inner;
        for (int q = 0; q < 4; ++q) {
            const float a = rot2 + static_cast<float>(q) * (kPi * 0.5f) + 0.35f;
            c.draw_arc(static_cast<float>(l2x), static_cast<float>(l2y), r_in,
                       a, a + 0.48f, gc, gh, glow, 6);
            const int px = l2x + static_cast<int>(std::lround(std::cos(a) * (r_in + 3.0f * fx.z_inner)));
            const int py = l2y + static_cast<int>(std::lround(std::sin(a) * (r_in + 3.0f * fx.z_inner)));
            c.fill_rect(px, py, 2, 2, cc);
        }

        // Roll-coupled horizon stabilizer ticks flanking the inner reticle.
        const float hcr = std::cos(-roll_rad);
        const float hsr = std::sin(-roll_rad);
        for (int s = -1; s <= 1; s += 2) {
            const float r0 = static_cast<float>(s) * 10.0f * fx.z_inner;
            const float r1 = static_cast<float>(s) * 23.0f * fx.z_inner;
            c.draw_line_glow(l2x + static_cast<int>(std::lround(r0 * hcr)),
                             l2y + static_cast<int>(std::lround(r0 * hsr)),
                             l2x + static_cast<int>(std::lround(r1 * hcr)),
                             l2y + static_cast<int>(std::lround(r1 * hsr)),
                             cc, cd, glow);
        }

        // Crisp center reticle + subtle gold optical flare tick.
        const int cg = clamp_int(static_cast<int>(std::lround(3.0f * fx.z_inner)), 2, 8);
        const int ca = clamp_int(static_cast<int>(std::lround(8.0f * fx.z_inner)), 4, 20);
        c.draw_vline(l2x, l2y - ca, l2y - cg, cw);
        c.draw_vline(l2x, l2y + cg, l2y + ca, cw);
        c.draw_hline(l2x - ca, l2x - cg, l2y, gc);
        c.draw_hline(l2x + cg, l2x + ca, l2y, gc);
        c.fill_rect(l2x - 1, l2y - 1, 2, 2, cw);
    }

    if (fx.periph_opa > 0) {
        char buf[28];
        char clk[16];
        format_clock(in, clk, sizeof(clk));
        c.draw_text(kSlotLeftX, kSlotTopY, "MK42.XLII", dim_col(c_mk42_gold(), fx.periph_opa));
        c.draw_text(kSlotRightX, kSlotTopY, clk, dim_col(c_mk42_gold(), fx.periph_opa), TextAlign::Right);

        const int slide = fx.booting ? static_cast<int>(std::lround(34.0f * (1.0f - fx.split_t))) : 0;
        const int lx0 = clamp_int(gx - 114 + slide, 4, kCx - 46);
        const int rx1 = clamp_int(gx + 114 - slide, kCx + 46, kW - 5);

        // Left wing real IMU telemetry
        c.draw_text(lx0 + 12, gy - 22, "IMU", dim_col(c_mk42_gold_d(), fx.periph_opa));
        std::snprintf(buf, sizeof(buf), "%d%%", imu_act);
        c.draw_text_big(lx0 + 12, gy - 15, buf, dim_col(c_mk42_gold(), fx.periph_opa));
        c.draw_text(lx0 + 12, gy + 2, "G", dim_col(c_mk42_cyan(), fx.periph_opa));
        char g_prev[16];
        hud_readout::format_g2(buf, sizeof(buf), g_g_ro.disp);
        hud_readout::format_g2(g_prev, sizeof(g_prev), g_g_ro.prev_disp);
        draw_readout_big(c, lx0 + 12, gy + 9, buf, g_prev, g_g_ro, in.now_ms,
                         dim_col(c_white(), fx.periph_opa), TextAlign::Left);

        // Right wing real ToF & hardware link pips (IMU, ToF, Eyes)
        c.draw_text(rx1 - 12, gy - 22, "TOF", dim_col(c_mk42_gold_d(), fx.periph_opa), TextAlign::Right);
        char tof_prev[16];
        if (tof_ok) {
            std::snprintf(buf, sizeof(buf), "%d", g_tof_ro.disp);
            std::snprintf(tof_prev, sizeof(tof_prev), "%d", g_tof_ro.prev_disp);
        } else {
            std::snprintf(buf, sizeof(buf), ">2000");
            std::snprintf(tof_prev, sizeof(tof_prev), ">2000");
        }
        draw_readout_big(c, rx1 - 12, gy - 14, buf, tof_prev, g_tof_ro, in.now_ms,
                         dim_col(tof_ok ? tof_trend_color(in.now_ms, c_mk42_cyan()) : c_mk42_cyan_d(),
                                 fx.periph_opa), TextAlign::Right);
        c.draw_text(rx1 - 12, gy + 4, "I T E", dim_col(c_mk42_gold_d(), fx.periph_opa), TextAlign::Right);
        const lv_color_t pip_imu = dim_col(in.imu_available ? c_mk42_cyan() : c_amber(), fx.periph_opa);
        const lv_color_t pip_tof = dim_col((tof_ok && !g_prox_active) ? c_mk42_cyan() : (g_prox_active ? c_red() : c_amber()), fx.periph_opa);
        const lv_color_t pip_eye = dim_col(in.eye_on ? c_mk42_gold() : c_mk42_gold_d(), fx.periph_opa);
        c.fill_rect(rx1 - 31, gy + 11, 3, 3, pip_imu);
        c.fill_rect(rx1 - 23, gy + 11, 3, 3, pip_tof);
        c.fill_rect(rx1 - 15, gy + 11, 3, 3, pip_eye);

        // Bottom telemetry row (clear of y=92..123 alert/damage band)
        std::snprintf(buf, sizeof(buf), "%s %.1fC", in.imu_available ? "IMU:OK" : "IMU:SIM", in.temp_c);
        c.draw_text(kSlotLeftX, kSlotBottomY, buf, dim_col(c_mk42_gold_d(), fx.periph_opa));
        std::snprintf(buf, sizeof(buf), "P%+03d R%+03d",
                      static_cast<int>(std::lround(in.pitch_deg)),
                      static_cast<int>(std::lround(in.roll_deg)));
        c.draw_text(kCx, kSlotBottomY, buf, dim_col(c_mk42_gold(), fx.periph_opa), TextAlign::Center);
        std::snprintf(buf, sizeof(buf), "HDG %03d*", g_hdg_ro.disp);
        c.draw_text(kSlotRightX, kSlotBottomY, buf, dim_col(c_mk42_cyan(), fx.periph_opa), TextAlign::Right);
    }
}

void render_combat(Canvas &c, const hud_ui::HudInput &in, hud_parallax::Offset p, float t_sec, const AnimFx &fx)
{
    const bool glow = g_settings.glow;
    const float roll_rad = in.roll_deg * kDegToRad;
    const ModeFrame mf = make_mode_frame(p, fx);
    const int l1x = mf.l1x;
    const int l1y = mf.l1y;
    const int l2x = mf.l2x;
    const int l2y = mf.l2y;
    const int l3x = mf.l3x;
    const int l3y = mf.l3y;

    if (fx.center_opa > 0) {
        const float rot = t_sec * 1.1f + fx.boot_rot_rad + fx.open_rot_rad;
        const lv_color_t ac = tint_col(c_amber(), fx.center_opa, fx.white_mix);
        const lv_color_t ah = tint_col(c_amber_h(), fx.center_opa, fx.white_mix * 0.4f);
        const lv_color_t rc = tint_col(c_red(), fx.center_opa, fx.white_mix);
        const lv_color_t rh = tint_col(c_red_h(), fx.center_opa, fx.white_mix * 0.4f);
        for (int i = 0; i < 4; ++i) {
            const float a = rot + static_cast<float>(i) * (kPi * 0.5f);
            c.draw_arc(static_cast<float>(l1x), static_cast<float>(l1y), 40.0f * fx.z_outer, a - 0.35f, a + 0.35f, ac, ah, glow, 8);
            c.draw_arc(static_cast<float>(l1x), static_cast<float>(l1y), 33.0f * fx.z_outer, -a - 0.25f, -a + 0.25f, rc, rh, false, 8);
        }

        const float pulse = (18.0f + std::sin(t_sec * 7.0f) * 2.0f) * fx.z_mid;
        const float cr = std::cos(-roll_rad * 0.4f - fx.boot_rot_rad * 0.8f);
        const float sr = std::sin(-roll_rad * 0.4f - fx.boot_rot_rad * 0.8f);
        int dx[4], dy[4];
        const float px[4] = {0.0f, pulse, 0.0f, -pulse};
        const float py[4] = {-pulse, 0.0f, pulse, 0.0f};
        for (int i = 0; i < 4; ++i) {
            dx[i] = l2x + static_cast<int>(std::lround(px[i] * cr - py[i] * sr));
            dy[i] = l2y + static_cast<int>(std::lround(px[i] * sr + py[i] * cr));
        }
        for (int i = 0; i < 4; ++i) {
            const int n = (i + 1) % 4;
            c.draw_line_glow(dx[i], dy[i], dx[n], dy[n], rc, rh, glow);
        }
        const int xs = static_cast<int>(std::lround(6.0f * fx.z_inner));
        c.draw_line(l2x - xs, l2y - xs, l2x + xs, l2y + xs, ac);
        c.draw_line(l2x + xs, l2y - xs, l2x - xs, l2y + xs, ac);
        c.fill_rect(l2x - 1, l2y - 1, 2, 2, dim_col(c_white(), fx.center_opa));

        c.draw_corner_brackets(l3x, l3y,
                               static_cast<int>(std::lround(36.0f * fx.z_outer)),
                               static_cast<int>(std::lround(26.0f * fx.z_outer)),
                               static_cast<int>(std::lround(8.0f * fx.z_mid)),
                               rc, rh, glow);
    }

    if (fx.flank_opa > 0) {
        const int imu_act = clamp_int(
            static_cast<int>(std::fabs(in.g_force - 1.0f) * 60.0f + std::fabs(in.yaw_dps) * 0.55f),
            4, 100);
        const int l_pct = static_cast<int>(std::lround(static_cast<float>(imu_act) * fx.bar_fill_t));
        const int r_pct = static_cast<int>(std::lround(static_cast<float>((in.distance_mm * 100) / kTofMaxMm) * fx.bar_fill_t));

        draw_flank_pair(c, fx, l_pct, r_pct,
                        FlankPalette{tint_col(c_crimson(), fx.flank_opa, fx.white_mix * 0.5f),
                                     tint_col(c_amber(), fx.flank_opa, fx.white_mix * 0.5f),
                                     tint_col(c_crimson(), fx.flank_opa, fx.white_mix * 0.5f),
                                     tint_col(c_red(), fx.flank_opa, fx.white_mix * 0.5f),
                                     dim_col(c_red_h(), fx.flank_opa)});
    }

    if (fx.periph_opa > 0) {
        char rng_buf[20];
        char rng_prev[20];
        if (!in.distance_in_range) {
            std::snprintf(rng_buf, sizeof(rng_buf), ">2000 MM");
            std::snprintf(rng_prev, sizeof(rng_prev), ">2000 MM");
        } else {
            std::snprintf(rng_buf, sizeof(rng_buf), "%d MM", g_tof_ro.disp);
            std::snprintf(rng_prev, sizeof(rng_prev), "%d MM", g_tof_ro.prev_disp);
        }
        const int rng_w = static_cast<int>(std::strlen(rng_buf)) * 6 - 1;
        const int rng_lw = 3 * 4 - 1;
        const int rng_x = l2x - (rng_lw + 4 + rng_w) / 2;
        const lv_color_t rng_c = dim_col(tof_trend_color(in.now_ms, c_white()), fx.periph_opa);
        c.draw_text(rng_x, l2y + 25, "RNG", rng_c);
        draw_readout_big(c, rng_x + rng_lw + 4, l2y + 23, rng_buf, rng_prev, g_tof_ro,
                         in.now_ms, rng_c, TextAlign::Left);

        char g_buf[16];
        char gtxt[8];
        hud_readout::format_g1(gtxt, sizeof(gtxt), g_g_ro.disp);
        std::snprintf(g_buf, sizeof(g_buf), "G %s", gtxt);
        c.draw_text(kSlotLeftX, kSlotTopY, "COMBAT // RED", dim_col(c_red(), fx.periph_opa));
        c.draw_text(kSlotLeftX, kSlotRow2Y, g_prox_active ? "PROX ALERT" : "TOF RANGE OK",
                    dim_col(g_prox_active ? c_amber() : c_red(), fx.periph_opa));
        c.draw_text(kSlotRightX, kSlotTopY, g_buf, dim_col(c_amber(), fx.periph_opa), TextAlign::Right);
        c.draw_text(kSlotRightX, kSlotBottomY, "EYES: RED", dim_col(c_red(), fx.periph_opa), TextAlign::Right);
        draw_tof_sparkline(c, l2x, l2y + 31, fx.periph_opa);
    }
}

void render_flight(Canvas &c, const hud_ui::HudInput &in, hud_parallax::Offset p, const AnimFx &fx)
{
    const bool glow = g_settings.glow;
    const float pitch_rad = in.pitch_deg * kDegToRad;
    const float roll_rad = in.roll_deg * kDegToRad;
    const ModeFrame mf = make_mode_frame(p, fx);
    const int l0x = mf.l0x;
    const int top_y = 4 + static_cast<int>(std::lround(22.0f * (1.0f - fx.top_t)));
    draw_compass_tape(c, l0x, top_y, static_cast<float>(g_hdg_ro.disp),
                      tint_col(c_cyan(), 255, fx.white_mix * 0.4f),
                      tint_col(c_blue(), 255, fx.white_mix * 0.4f),
                      fx.booting ? fx.flank_opa : fx.periph_opa,
                      fx.top_t);

    if (fx.open_p == 0.0f && (!fx.booting || fx.boot_p > 0.65f)) {
        c.set_clip(36, 18, 168, 99);
    }
    const float cr = std::cos(-roll_rad);
    const float sr = std::sin(-roll_rad);
    auto rot_pt = [&](float lx, float ly, int &ox, int &oy) {
        ox = kCx + static_cast<int>(std::lround(lx * cr - ly * sr));
        oy = kCy + static_cast<int>(std::lround(lx * sr + ly * cr));
    };

    const lv_color_t hor_c = tint_col(c_mint(), fx.center_opa, fx.white_mix);
    const lv_color_t hor_h = tint_col(c_mint_h(), fx.center_opa, fx.white_mix * 0.4f);
    const int rungs[7] = {-30, -20, -10, 0, 10, 20, 30};
    for (int deg : rungs) {
        const float delta = static_cast<float>(deg) * kDegToRad - pitch_rad;
        if (std::fabs(delta) > 0.7f) continue;
        const float py_base = -std::tan(delta) * kFocal240;
        const float py = fx.booting ? (py_base * fx.split_t) : (py_base * fx.z_mid);
        if ((!fx.booting || fx.boot_p > 0.65f) && (py_base < -62.0f || py_base > 62.0f)) continue;
        if (deg == 0) {
            if (fx.center_opa == 0) continue;
            int x0, y0, x1, y1;
            rot_pt(-65.0f * fx.z_outer, py, x0, y0); rot_pt(-14.0f * fx.z_inner, py, x1, y1);
            c.draw_line_glow(x0, y0, x1, y1, hor_c, hor_h, glow);
            rot_pt(14.0f * fx.z_inner, py, x0, y0); rot_pt(65.0f * fx.z_outer, py, x1, y1);
            c.draw_line_glow(x0, y0, x1, y1, hor_c, hor_h, glow);
        } else {
            const uint8_t rung_opa = fx.booting ? fx.flank_opa : fx.center_opa;
            if (rung_opa > 0) {
                const lv_color_t col = tint_col(deg > 0 ? c_cyan() : c_cyan_d(), rung_opa, fx.white_mix * 0.5f);
                const float tick = (deg > 0 ? 3.0f : -3.0f) * fx.z_inner;
                int x0, y0, x1, y1, x2, y2;
                rot_pt(-34.0f * fx.z_mid, py, x0, y0); rot_pt(-14.0f * fx.z_inner, py, x1, y1); rot_pt(-14.0f * fx.z_inner, py + tick, x2, y2);
                c.draw_line_smooth(x0, y0, x1, y1, col);
                c.draw_line_smooth(x1, y1, x2, y2, col);
                rot_pt(34.0f * fx.z_mid, py, x0, y0); rot_pt(14.0f * fx.z_inner, py, x1, y1); rot_pt(14.0f * fx.z_inner, py + tick, x2, y2);
                c.draw_line_smooth(x0, y0, x1, y1, col);
                c.draw_line_smooth(x1, y1, x2, y2, col);
            }

            if (fx.periph_opa > 0) {
                char dbuf[8];
                std::snprintf(dbuf, sizeof(dbuf), "%d", deg < 0 ? -deg : deg);
                int tx, ty;
                const lv_color_t tcol = dim_col(deg > 0 ? c_cyan() : c_cyan_d(), fx.periph_opa);
                rot_pt(-40.0f * fx.z_mid, py - 2.0f, tx, ty);
                c.draw_text(tx, ty, dbuf, tcol, TextAlign::Right);
                rot_pt(40.0f * fx.z_mid, py - 2.0f, tx, ty);
                c.draw_text(tx, ty, dbuf, tcol, TextAlign::Left);
            }
        }
    }
    c.clear_clip();

    if (fx.center_opa > 0) {
        const int b8 = static_cast<int>(std::lround(8.0f * fx.z_inner));
        const int b3 = static_cast<int>(std::lround(3.0f * fx.z_inner));
        const lv_color_t bw = dim_col(c_white(), fx.center_opa);
        c.draw_line_smooth(kCx - b8, kCy, kCx - b3, kCy, bw);
        c.draw_line_smooth(kCx - b3, kCy, kCx, kCy + b3, bw);
        c.draw_line_smooth(kCx, kCy + b3, kCx + b3, kCy, bw);
        c.draw_line_smooth(kCx + b3, kCy, kCx + b8, kCy, bw);
    }

    if (fx.flank_opa > 0) {
        const int g_pct = clamp_int(static_cast<int>(in.g_force * 35.0f), 0, 100);
        const int l_pct = static_cast<int>(std::lround(static_cast<float>(g_pct) * fx.bar_fill_t));
        const int r_pct = static_cast<int>(std::lround(static_cast<float>((in.distance_mm * 100) / kTofMaxMm) * fx.bar_fill_t));

        draw_flank_pair(c, fx, l_pct, r_pct,
                        FlankPalette{tint_col(c_blue(), fx.flank_opa, fx.white_mix * 0.5f),
                                     tint_col(c_mint(), fx.flank_opa, fx.white_mix * 0.5f),
                                     tint_col(c_blue(), fx.flank_opa, fx.white_mix * 0.5f),
                                     tint_col(c_cyan(), fx.flank_opa, fx.white_mix * 0.5f),
                                     dim_col(c_blue_d(), fx.flank_opa)});
    }

    if (fx.periph_opa > 0) {
        char buf[24];
        char g_prev[24];
        char gtxt[8];
        hud_readout::format_g1(gtxt, sizeof(gtxt), g_g_ro.disp);
        std::snprintf(buf, sizeof(buf), "%sG", gtxt);
        hud_readout::format_g1(gtxt, sizeof(gtxt), g_g_ro.prev_disp);
        std::snprintf(g_prev, sizeof(g_prev), "%sG", gtxt);
        draw_readout_big(c, 15, 63, buf, g_prev, g_g_ro, in.now_ms,
                         dim_col(c_mint(), fx.periph_opa), TextAlign::Left);

        char tof_prev[24];
        if (!in.distance_in_range) {
            std::snprintf(buf, sizeof(buf), ">2000");
            std::snprintf(tof_prev, sizeof(tof_prev), ">2000");
        } else {
            std::snprintf(buf, sizeof(buf), "%d", g_tof_ro.disp);
            std::snprintf(tof_prev, sizeof(tof_prev), "%d", g_tof_ro.prev_disp);
        }
        c.draw_text(224, 48, "TOF", dim_col(c_cyan_d(), fx.periph_opa), TextAlign::Right);
        draw_readout_big(c, 224, 56, buf, tof_prev, g_tof_ro, in.now_ms,
                         dim_col(tof_trend_color(in.now_ms, c_cyan()), fx.periph_opa),
                         TextAlign::Right);

        std::snprintf(buf, sizeof(buf), "YAW %d/S", static_cast<int>(std::lround(std::fabs(in.yaw_dps))));
        c.draw_text(224, 68, buf, dim_col(c_mint(), fx.periph_opa), TextAlign::Right);

        c.draw_text(kSlotLeftX, kSlotTopY, "FLIGHT // IMU", dim_col(c_cyan(), fx.periph_opa));
        std::snprintf(buf, sizeof(buf), "R %d* P %d*",
                      static_cast<int>(std::lround(in.roll_deg)),
                      static_cast<int>(std::lround(in.pitch_deg)));
        c.draw_text(kSlotRightX, kSlotBottomY, buf, dim_col(c_cyan_d(), fx.periph_opa), TextAlign::Right);
    }
}

void render_radar(Canvas &c, const hud_ui::HudInput &in, hud_parallax::Offset p, float t_sec, const AnimFx &fx)
{
    const bool glow = g_settings.glow;
    const float p_damp = (1.0f - fx.open_p) * (fx.booting ? smoothstep(0.60f, 0.95f, fx.boot_p) : 1.0f);
    const int rx = kCx + static_cast<int>(std::lround(p.x * 0.55f * p_damp));
    const int ry = kCy - static_cast<int>(std::lround(4.0f * p_damp)) + static_cast<int>(std::lround(p.y * 0.55f * p_damp));
    const float rad = 43.0f * fx.z_outer;

    const float sweep = std::fmod(t_sec * 2.1f + fx.boot_rot_rad + fx.open_rot_rad, kPi * 2.0f);
    if (fx.center_opa > 0) {
        // Outer tactical bezel segments + main RSSI scope rings
        const lv_color_t bezel_c = tint_col(c_cyan_d(), fx.center_opa, fx.white_mix * 0.5f);
        const lv_color_t bezel_h = tint_col(c_blue_d(), fx.center_opa, fx.white_mix * 0.3f);
        for (int q = 0; q < 4; ++q) {
            const float qa = static_cast<float>(q) * (kPi * 0.5f) + 0.30f;
            c.draw_arc(static_cast<float>(rx), static_cast<float>(ry), 47.0f * fx.z_outer,
                       qa, qa + 0.96f, bezel_c, bezel_h, false, 8);
        }
        c.draw_arc(static_cast<float>(rx), static_cast<float>(ry), 43.0f * fx.z_outer, 0.0f, kPi * 2.0f,
                   tint_col(c_cyan_d(), fx.center_opa, fx.white_mix),
                   tint_col(c_blue_d(), fx.center_opa, fx.white_mix * 0.4f), glow, 32);
        c.draw_arc(static_cast<float>(rx), static_cast<float>(ry), 28.0f * fx.z_mid, 0.0f, kPi * 2.0f,
                   tint_col(c_blue(), fx.center_opa, fx.white_mix * 0.5f), c_black(), false, 24);
        c.draw_arc(static_cast<float>(rx), static_cast<float>(ry), 14.0f * fx.z_inner, 0.0f, kPi * 2.0f,
                   tint_col(c_blue_d(), fx.center_opa, fx.white_mix * 0.5f), c_black(), false, 16);

        const int cross_r = static_cast<int>(std::lround(rad));
        const lv_color_t cc = tint_col(c_blue_d(), fx.center_opa, fx.white_mix * 0.6f);
        c.draw_hline(rx - cross_r, rx + cross_r, ry, cc);
        c.draw_vline(rx, ry - cross_r, ry + cross_r, cc);

        // 45-deg tactical tick markers between rings
        for (int q = 0; q < 4; ++q) {
            const float da = (45.0f + static_cast<float>(q) * 90.0f) * kDegToRad;
            const float d0 = 25.0f * fx.z_mid;
            const float d1 = 28.0f * fx.z_mid;
            const float d2 = 39.0f * fx.z_outer;
            const float d3 = 43.0f * fx.z_outer;
            c.draw_line(rx + static_cast<int>(std::lround(std::cos(da) * d0)),
                        ry + static_cast<int>(std::lround(std::sin(da) * d0)),
                        rx + static_cast<int>(std::lround(std::cos(da) * d1)),
                        ry + static_cast<int>(std::lround(std::sin(da) * d1)), cc);
            c.draw_line(rx + static_cast<int>(std::lround(std::cos(da) * d2)),
                        ry + static_cast<int>(std::lround(std::sin(da) * d2)),
                        rx + static_cast<int>(std::lround(std::cos(da) * d3)),
                        ry + static_cast<int>(std::lround(std::sin(da) * d3)), bezel_c);
        }

        // Phosphor fading sweep wedge (4 trailing rays + hot mint lead ray)
        const float trail_off[4] = {0.48f, 0.34f, 0.21f, 0.10f};
        const uint8_t trail_opa[4] = {65, 95, 130, 175};
        for (int k = 0; k < 4; ++k) {
            const uint8_t to = static_cast<uint8_t>((static_cast<uint16_t>(fx.center_opa) * trail_opa[k]) / 255U);
            const lv_color_t tc = dim_col((k >= 2) ? c_cyan_d() : c_blue(), to);
            draw_radar_sweep(c, rx, ry, rad, sweep - trail_off[k], tc);
        }
        draw_radar_sweep(c, rx, ry, rad, sweep,
                         tint_col(c_mint(), fx.center_opa, fx.white_mix));
        const int tip_x = rx + static_cast<int>(std::lround(std::cos(sweep) * rad));
        const int tip_y = ry + static_cast<int>(std::lround(std::sin(sweep) * rad));
        c.fill_rect(tip_x - 1, tip_y - 1, 2, 2, dim_col(c_white(), fx.center_opa));

        // Crisp 3x3 center antenna hub
        c.draw_rect(rx - 1, ry - 1, 3, 3, dim_col(c_mint(), fx.center_opa));
        c.fill_rect(rx, ry, 1, 1, dim_col(c_white(), fx.center_opa));

        // Channel wheel: 12 sector dividers and the 1 / 6 / 11 labels. The angle
        // is a frequency, not a bearing (the ESP32-S3 has one antenna).
        const lv_color_t wd = tint_col(c_blue(), fx.center_opa, fx.white_mix * 0.4f);
        for (int ch = 0; ch < 12; ++ch) {
            const float a = (-90.0f + static_cast<float>(ch) * 30.0f - 15.0f) * kDegToRad;
            c.draw_line(rx + static_cast<int>(std::lround(std::cos(a) * rad)),
                        ry + static_cast<int>(std::lround(std::sin(a) * rad)),
                        rx + static_cast<int>(std::lround(std::cos(a) * (rad + 3.0f * fx.z_mid))),
                        ry + static_cast<int>(std::lround(std::sin(a) * (rad + 3.0f * fx.z_mid))),
                        wd);
        }
        const int label_ch[3] = {1, 6, 11};
        for (int i = 0; i < 3; ++i) {
            const float a = (-90.0f + static_cast<float>(label_ch[i] - 1) * 30.0f) * kDegToRad;
            char lb[4];
            std::snprintf(lb, sizeof(lb), "%d", label_ch[i]);
            const int lx = rx + static_cast<int>(std::lround(std::cos(a) * (rad + 8.0f * fx.z_mid)));
            const int ly = ry + static_cast<int>(std::lround(std::sin(a) * (rad + 8.0f * fx.z_mid)));
            c.draw_text(lx, ly - 2, lb, dim_col(c_cyan(), fx.center_opa), TextAlign::Center);
        }
    }

    int wifi_count = 0;
    int top_rssi = -100;
    const bool has_rf = (in.rf != nullptr && in.rf->count > 0);
    if (has_rf) {
        wifi_count = in.rf->count;
        top_rssi = in.rf->top_rssi;
    }

    if ((fx.flank_opa > 0 || fx.periph_opa > 0) && has_rf) {
        // Channel wheel placement: channel n at -90 deg + (n-1) * 30 deg,
        // clockwise from the top. Several APs on one channel spread by
        // (k - (n-1) / 2) * 7 deg so they cannot overlap.
        int per_ch[12] = {};
        for (int i = 0; i < in.rf->count && i < 6; ++i) {
            ++per_ch[clamp_int(in.rf->entries[i].channel, 1, 12) - 1];
        }
        int seen_ch[12] = {};
        for (int i = 0; i < in.rf->count && i < 6; ++i) {
            const auto &e = in.rf->entries[i];
            const int ch = clamp_int(e.channel, 1, 12);
            const int slot = seen_ch[ch - 1]++;
            const float norm_dist = static_cast<float>(clamp_int((-e.rssi - 30) * 100 / 65, 18, 92)) * 0.01f;
            const float spread = (static_cast<float>(slot) -
                                  (static_cast<float>(per_ch[ch - 1]) - 1.0f) * 0.5f) *
                                 7.0f * kDegToRad;
            const float ang = (-90.0f + static_cast<float>(ch - 1) * 30.0f) * kDegToRad + spread;
            const float d_eff = fx.booting ? (norm_dist * fx.split_t) : norm_dist;
            const int bx = rx + static_cast<int>(std::lround(std::cos(ang) * d_eff * 43.0f * fx.z_mid));
            const int by = ry + static_cast<int>(std::lround(std::sin(ang) * d_eff * 43.0f * fx.z_mid));
            float diff = std::fmod(sweep - ang, kPi * 2.0f);
            if (diff < 0.0f) diff += kPi * 2.0f;
            const bool hot = diff < 0.75f;
            if (fx.flank_opa > 0) {
                const lv_color_t col = dim_col((e.rssi > -50) ? c_red() : c_cyan(), fx.flank_opa);
                c.fill_rect(bx - 1, by - 1, 3, 3, hot ? dim_col(c_white(), fx.flank_opa) : col);
            }
            if ((hot || i == 0) && fx.open_p == 0.0f && fx.periph_opa > 0) {
                char short_id[10];
                std::strncpy(short_id, e.ssid, 9);
                short_id[9] = '\0';
                c.draw_text(bx + 4, by - 2, short_id, dim_col((e.rssi > -50) ? c_red() : c_cyan(), fx.periph_opa));
            }
        }
    }

    // Spectrum baseline below y=130 (never touches 76..159, 116..130)
    if (fx.periph_opa > 0) {
        const lv_color_t base_c = dim_col(c_blue(), fx.periph_opa);
        c.draw_hline(75, 160, 132, base_c);
        c.draw_vline(78, 132, 133, dim_col(c_cyan_d(), fx.periph_opa));
        c.draw_vline(113, 132, 133, dim_col(c_cyan_d(), fx.periph_opa));
        c.draw_vline(148, 132, 133, dim_col(c_cyan_d(), fx.periph_opa));
    }

    if (has_rf) {
        if (fx.booting ? (fx.flank_opa > 0) : (fx.periph_opa > 0)) {
            for (int ch = 0; ch < 12; ++ch) {
                const float ch_u = fx.booting
                    ? smoothstep(0.54f + std::fabs(static_cast<float>(ch) - 5.5f) * 0.035f,
                                 0.72f + std::fabs(static_cast<float>(ch) - 5.5f) * 0.035f, fx.boot_p)
                    : 1.0f;
                if (ch_u <= 0.05f) continue;
                const int val = clamp_int(static_cast<int>(std::lround(static_cast<float>(clamp_int(in.rf->ch_energy[ch], 2, 14)) * ch_u)), 1, 14);
                const uint8_t bopa = fx.booting ? static_cast<uint8_t>(std::lround(255.0f * ch_u)) : fx.periph_opa;
                const lv_color_t bc = dim_col((in.rf->ch_energy[ch] > 10) ? c_red() : ((ch % 3 == 0) ? c_mint() : c_cyan_d()), bopa);
                c.fill_rect(76 + ch * 7, 130 - val, 5, val, bc);
            }
        }
    } else if (fx.periph_opa > 0) {
        // No scan results: flat bars and an explicit label. No animated
        // fake spectrum - the scanner has not returned anything yet.
        for (int ch = 0; ch < 12; ++ch) {
            c.fill_rect(76 + ch * 7, 129, 5, 1, dim_col(c_blue_d(), fx.periph_opa));
        }
        c.draw_text(117, 120, "NO SCAN", dim_col(c_cyan_d(), fx.periph_opa), TextAlign::Center);
    }

    // Left flank Peak RSSI tactical telemetry card (4..56, y 25..90)
    if (fx.periph_opa > 0) {
        char buf[24];
        const lv_color_t card_f = dim_col(c_blue(), fx.periph_opa);
        const lv_color_t card_a = dim_col(c_cyan_d(), fx.periph_opa);
        c.draw_vline(4, 25, 90, card_f);
        c.draw_hline(4, 52, 25, card_f);
        c.draw_line(52, 25, 56, 29, card_a);
        c.draw_vline(56, 29, 86, card_f);
        c.draw_line(56, 86, 52, 90, card_a);
        c.draw_hline(4, 52, 90, card_f);

        c.draw_text(8, 28, "PEAK RSSI", dim_col(c_cyan_d(), fx.periph_opa), TextAlign::Left);
        std::snprintf(buf, sizeof(buf), "%d", top_rssi);
        c.draw_text_big(8, 36, buf,
                        dim_col(has_rf ? (top_rssi > -55 ? c_red() : c_cyan()) : c_blue_d(), fx.periph_opa),
                        TextAlign::Left);
        c.draw_text(8, 46, "DBM", dim_col(c_blue(), fx.periph_opa), TextAlign::Left);

        const int peak_bars = has_rf ? clamp_int(((top_rssi + 95) * 10) / 65, 1, 10) : 0;
        for (int b = 0; b < 10; ++b) {
            const int bx = 10 + b * 4;
            const lv_color_t bcol = (b < peak_bars)
                ? dim_col((b >= 7) ? c_red() : ((b >= 4) ? c_mint() : c_cyan()), fx.periph_opa)
                : dim_col(c_blue_d(), fx.periph_opa);
            c.fill_rect(bx, 56, 3, 18, bcol);
        }
        c.draw_text(8, 79, has_rf ? "2.4G ACTV" : "2.4G IDLE",
                    dim_col(has_rf ? c_mint() : c_cyan_d(), fx.periph_opa), TextAlign::Left);

        c.draw_text(kSlotLeftX, kSlotTopY, "RF.SCAN // 2.4G", dim_col(c_mint(), fx.periph_opa));
        if (in.rf != nullptr) std::snprintf(buf, sizeof(buf), "WIFI:%d", wifi_count);
        else std::snprintf(buf, sizeof(buf), "SCAN SIM");
        c.draw_text(kSlotLeftX, kSlotRow2Y, buf, dim_col(c_cyan(), fx.periph_opa));
        c.draw_text(kSlotRightX, kSlotTopY, "CH WHEEL", dim_col(c_cyan_d(), fx.periph_opa), TextAlign::Right);
        std::snprintf(buf, sizeof(buf), "TOP %dDBM", top_rssi);
        c.draw_text(kSlotRightX, kSlotBottomY, buf, dim_col(top_rssi > -55 ? c_red() : c_cyan_d(), fx.periph_opa), TextAlign::Right);
    }
}

void render_suit_core_3d(Canvas &c, const hud_ui::HudInput &in, hud_parallax::Offset p, float t_sec, const AnimFx &fx)
{
    const float p_damp = (1.0f - fx.open_p) * (fx.booting ? smoothstep(0.60f, 0.95f, fx.boot_p) : 1.0f);
    const float base_cx = fx.booting
        ? (static_cast<float>(kCx) - (static_cast<float>(kCx) - 64.0f) * fx.split_t)
        : (64.0f + (static_cast<float>(kCx) - 64.0f) * fx.ez);
    const float cx3 = base_cx + p.x * 0.55f * p_damp;
    const float cy3 = 69.0f + p.y * 0.55f * p_damp;
    const float ax = t_sec * 0.9f + in.pitch_deg * kDegToRad;
    const float ay = t_sec * 1.3f + in.yaw_dps * 0.01f + fx.boot_rot_rad + fx.open_rot_rad;
    const float cax = std::cos(ax), sax = std::sin(ax);
    const float cay = std::cos(ay), say = std::sin(ay);

    constexpr int kRings = 8;
    constexpr int kSegs = 6;
    const float kR = 22.0f * fx.z_mid;
    const float kr = 9.0f * fx.z_mid;
    int sx[kRings][kSegs], sy[kRings][kSegs];
    float sz[kRings][kSegs];

    if (fx.center_opa > 0) {
        for (int i = 0; i < kRings; ++i) {
            const float u = (static_cast<float>(i) / kRings) * kPi * 2.0f;
            const float cu = std::cos(u), su = std::sin(u);
            for (int j = 0; j < kSegs; ++j) {
                const float v = (static_cast<float>(j) / kSegs) * kPi * 2.0f;
                const float x = (kR + kr * std::cos(v)) * cu;
                const float y = (kR + kr * std::cos(v)) * su;
                const float z = kr * std::sin(v);

                const float x1 = x * cay - z * say;
                const float z1 = x * say + z * cay;
                const float y2 = y * cax - z1 * sax;
                const float z2 = y * sax + z1 * cax;
                const float denom = 110.0f + z2;
                const float scale = (denom > 12.0f) ? (110.0f / denom) : 9.0f;

                sx[i][j] = static_cast<int>(std::lround(cx3 + x1 * scale));
                sy[i][j] = static_cast<int>(std::lround(cy3 + y2 * scale));
                sz[i][j] = z2;
            }
        }

        for (int i = 0; i < kRings; ++i) {
            const int next = (i + 1) % kRings;
            for (int j = 0; j < kSegs; ++j) {
                const int jn = (j + 1) % kSegs;
                const lv_color_t col1 = tint_col((sz[i][j] < 0.0f) ? c_cyan() : c_blue(), fx.center_opa, fx.white_mix);
                const lv_color_t col2 = tint_col((sz[i][j] < -6.0f) ? c_white() : lv_color_hex(0x0066CC), fx.center_opa, fx.white_mix);
                c.draw_line(sx[i][j], sy[i][j], sx[i][jn], sy[i][jn], col1);
                c.draw_line(sx[i][j], sy[i][j], sx[next][j], sy[next][j], col2);
            }
        }
    }

    if (fx.flank_opa > 0) {
        // One owner for the steady Suit Core box: 124,24,104x44. The boot
        // split grows it from 8x6 at y 46 to these constants.
        const int ox = static_cast<int>(std::lround(static_cast<float>(kSuitOscX) + 4.0f * fx.split_t));
        const int oy = static_cast<int>(std::lround(static_cast<float>(kSuitOscY) + 22.0f - 22.0f * fx.split_t));
        const int ow = clamp_int(static_cast<int>(std::lround(8.0f + static_cast<float>(kSuitOscW - 8) * fx.split_t)), 8, kSuitOscW);
        const int oh = clamp_int(static_cast<int>(std::lround(6.0f + static_cast<float>(kSuitOscH - 6) * fx.split_t)), 6, kSuitOscH);
        c.draw_rect(ox, oy, ow, oh, tint_col(c_blue(), fx.flank_opa, fx.white_mix * 0.5f));

        const int osc_limit = fx.booting
            ? clamp_int(static_cast<int>(std::lround(static_cast<float>(kOscSamples) * fx.detail_t)), 1, kOscSamples)
            : kOscSamples;
        if (osc_limit > 1 && fx.detail_t > 0.05f) {
            const lv_color_t ocx = dim_col(c_cyan(), fx.flank_opa);
            const lv_color_t ocy = dim_col(c_mint(), fx.flank_opa);
            const lv_color_t ocz = dim_col(c_amber(), fx.flank_opa);
            for (int i = 1; i < osc_limit; ++i) {
                const int x0 = ox + 2 + ((i - 1) * (ow - 4)) / (kOscSamples - 1);
                const int x1 = ox + 2 + (i * (ow - 4)) / (kOscSamples - 1);
                const int y0x = clamp_int(oy + 12 + clamp_int(static_cast<int>(std::lround(g_osc_x[i - 1] * 7.0f)), -7, 7), oy + 2, oy + oh - 3);
                const int y1x = clamp_int(oy + 12 + clamp_int(static_cast<int>(std::lround(g_osc_x[i] * 7.0f)), -7, 7), oy + 2, oy + oh - 3);
                const int y0y = clamp_int(oy + 22 + clamp_int(static_cast<int>(std::lround(g_osc_y[i - 1] * 7.0f)), -7, 7), oy + 2, oy + oh - 3);
                const int y1y = clamp_int(oy + 22 + clamp_int(static_cast<int>(std::lround(g_osc_y[i] * 7.0f)), -7, 7), oy + 2, oy + oh - 3);
                const int y0z = clamp_int(oy + 32 + clamp_int(static_cast<int>(std::lround(g_osc_z[i - 1] * 7.0f)), -7, 7), oy + 2, oy + oh - 3);
                const int y1z = clamp_int(oy + 32 + clamp_int(static_cast<int>(std::lround(g_osc_z[i] * 7.0f)), -7, 7), oy + 2, oy + oh - 3);
                c.draw_line(x0, y0x, x1, y1x, ocx);
                c.draw_line(x0, y0y, x1, y1y, ocy);
                c.draw_line(x0, y0z, x1, y1z, ocz);
            }
        }
    }

    if (fx.periph_opa > 0) {
        const int ox = kSuitTextX;
        char buf[32];
        char heap[16];
        char psram[16];
        char frame[16];
        char tx[16];
        c.draw_text(kSlotLeftX, kSlotTopY, "SUIT.CORE // 3D", dim_col(c_cyan(), fx.periph_opa));
        c.draw_text(ox, 16, "IMU 3-AXIS LIVE", dim_col(c_cyan_d(), fx.periph_opa));

        // WP14 frame-time sparkline: 44 real samples on a 0..40 ms scale with
        // the 33 ms / 30 FPS reference. Dotted reference first, data on top;
        // gaps are real invalid samples, never zero-valued points.
        const int ref_y = frame_spark_y(kFrameSparkRefMs, true);
        const lv_color_t ref_col = dim_col(c_blue(), static_cast<uint8_t>(fx.periph_opa / 2U));
        const int spark_end = kSuitSparkX + (kFrameSparkSamples - 1) * kSuitSparkStep;
        for (int x = kSuitSparkX; x <= spark_end; x += 3) {
            c.draw_hline(x, x, ref_y, ref_col);
        }
        const lv_color_t data_col = dim_col(c_cyan(), fx.periph_opa);
        int prev_x = -1;
        int prev_y = 0;
        bool prev_valid = false;
        for (uint8_t i = 0; i < g_frame_window.count; ++i) {
            const bool ok = g_frame_window.sample_valid(i);
            const int x = kSuitSparkX + static_cast<int>(i) * kSuitSparkStep;
            if (!ok) {
                prev_valid = false;
                continue;
            }
            const int y = frame_spark_y(g_frame_window.sample(i), true);
            if (prev_valid) {
                c.draw_line(prev_x, prev_y, x, y, data_col);
            } else {
                c.draw_hline(x, x, y, data_col);
            }
            prev_x = x;
            prev_y = y;
            prev_valid = true;
        }

        // Five 6 px rows (5 px glyph + 1 px spacing). The last row ends at
        // y 104, above the y 106 alert box. Every unavailable value is N/A.
        if (in.free_heap_valid) {
            std::snprintf(heap, sizeof(heap), "HEAP:%uK", static_cast<unsigned>(in.free_heap_kb));
        } else {
            std::snprintf(heap, sizeof(heap), "HEAP:N/A");
        }
        if (in.free_psram_kb > 0) {
            std::snprintf(psram, sizeof(psram), "PSRAM:%uK", static_cast<unsigned>(in.free_psram_kb));
        } else {
            std::snprintf(psram, sizeof(psram), "PSRAM:N/A");
        }
        std::snprintf(buf, sizeof(buf), "%s %s", heap, psram);
        c.draw_text(ox, suit_text_y(0), buf, dim_col(c_white(), fx.periph_opa));

        if (in.frame_time_valid) {
            std::snprintf(frame, sizeof(frame), "FRAME:%uMS", static_cast<unsigned>(in.frame_ms));
        } else {
            std::snprintf(frame, sizeof(frame), "FRAME:N/A");
        }
        if (in.wifi_tx_valid) {
            // This is the active maximum TX power, not per-packet activity.
            std::snprintf(tx, sizeof(tx), "TXMAX:%dDBM", static_cast<int>(in.wifi_tx_dbm));
        } else {
            std::snprintf(tx, sizeof(tx), "TXMAX:N/A");
        }
        std::snprintf(buf, sizeof(buf), "%s %s", frame, tx);
        c.draw_text(ox, suit_text_y(1), buf, dim_col(c_cyan(), fx.periph_opa));

        if (in.fps > 0) {
            std::snprintf(buf, sizeof(buf), "RATE:%uFPS", static_cast<unsigned>(in.fps));
        } else {
            std::snprintf(buf, sizeof(buf), "RATE:N/A");
        }
        c.draw_text(ox, suit_text_y(2), buf, dim_col(c_cyan(), fx.periph_opa));
        if (in.imu_available) {
            std::snprintf(buf, sizeof(buf), "IMU:%.1fC", in.temp_c);
        } else {
            std::snprintf(buf, sizeof(buf), "IMU:SIM");
        }
        c.draw_text(190, suit_text_y(2), buf,
                    dim_col(in.imu_available ? c_mint() : c_amber(), fx.periph_opa));

        std::snprintf(buf, sizeof(buf), "PWM:%u/%u/%u/%u", in.eye_r, in.eye_g, in.eye_b, in.eye_w);
        c.draw_text(ox, suit_text_y(3), buf, dim_col(c_cyan_d(), fx.periph_opa));
        std::snprintf(buf, sizeof(buf), "AP:%u CLIENTS", static_cast<unsigned>(in.wifi_clients));
        c.draw_text(ox, suit_text_y(4), buf, dim_col(c_cyan_d(), fx.periph_opa));
    }
}

void render_stealth(Canvas &c, const hud_ui::HudInput &in, hud_parallax::Offset p, const AnimFx &fx)
{
    const float p_damp = (1.0f - fx.open_p) * (fx.booting ? smoothstep(0.60f, 0.95f, fx.boot_p) : 1.0f);
    const int lx = kCx + static_cast<int>(std::lround(p.x * 0.5f * p_damp));
    const int ly = kCy + static_cast<int>(std::lround(p.y * 0.5f * p_damp));
    const int b_hw = fx.booting
        ? static_cast<int>(std::lround(22.0f + 88.0f * fx.split_t))
        : static_cast<int>(std::lround(110.0f * fx.z_outer));
    const int b_hh = fx.booting
        ? static_cast<int>(std::lround(14.0f + 44.0f * fx.split_t))
        : static_cast<int>(std::lround(58.0f * fx.z_outer));
    const uint8_t b_opa = fx.booting ? fx.flank_opa : fx.center_opa;
    if (b_opa > 0) {
        c.draw_corner_brackets(kCx, kCy, b_hw, b_hh,
                               static_cast<int>(std::lround(7.0f * fx.z_mid)),
                               tint_col(c_stealth_d(), b_opa, fx.white_mix * 0.4f), c_black(), false);
    }

    if (fx.center_opa > 0) {
        const int s2 = static_cast<int>(std::lround(2.0f * fx.z_inner));
        const int s5 = static_cast<int>(std::lround(5.0f * fx.z_inner));
        const lv_color_t sc = tint_col(c_stealth(), fx.center_opa, fx.white_mix * 0.6f);
        c.draw_hline(lx - s5, lx - s2, ly, sc);
        c.draw_hline(lx + s2, lx + s5, ly, sc);
        c.draw_vline(lx, ly - s5, ly - s2, sc);
        c.draw_vline(lx, ly + s2, ly + s5, sc);
    }

    if (fx.periph_opa > 0) {
        char clk[16], hdg[16];
        format_clock(in, clk, sizeof(clk));
        std::snprintf(hdg, sizeof(hdg), "HDG %d*", g_hdg_ro.disp);
        c.draw_text(8, 6, "STEALTH", dim_col(c_stealth_d(), fx.periph_opa));
        c.draw_text_big(232, 4, clk, dim_col(c_stealth(), fx.periph_opa), TextAlign::Right);
        c.draw_text(8, 124, hdg, dim_col(c_stealth_d(), fx.periph_opa));
        c.draw_text(232, 124, "EYES OFF", dim_col(c_stealth_d(), fx.periph_opa), TextAlign::Right);
    }
}

uint32_t dmg_hash(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7FEB352DU;
    x ^= x >> 15;
    x *= 0x846CA68BU;
    x ^= x >> 16;
    return x;
}

uint8_t dmg_backlight_scale(uint32_t now_ms, uint8_t style)
{
    if (style == 1U) {
        // Thermal: slow heat sag with occasional deeper dips.
        const int pulse = static_cast<int>(std::lround(std::sin(static_cast<float>(now_ms) * 0.0042f) * 26.0f));
        int level = 222 + pulse;
        if ((dmg_hash((now_ms / 1500U) ^ 0x5A5AU) % 100U) < 24U) level -= 58;
        return static_cast<uint8_t>(clamp_int(level, 108, 255));
    }
    if (style >= 2U) {
        // Signal: hard sync dropouts between unstable hard cuts.
        const uint32_t r = dmg_hash((now_ms / 45U) ^ 0xC3A5U);
        if ((r % 100U) < 9U) return static_cast<uint8_t>(48U + (r >> 8) % 34U);
        return static_cast<uint8_t>(150U + (r >> 8) % 106U);
    }
    const uint32_t tick45 = now_ms / 45U;
    const uint32_t tick420 = now_ms / 420U;
    const bool heavy = (dmg_hash(tick420 ^ 0xA511U) % 100U) < 28U;
    const uint32_t r = dmg_hash(tick45 ^ 0x9E37U);
    if (heavy && (r % 100U) < 24U) return 72;
    return static_cast<uint8_t>(185U + (r % 71U));
}

uint8_t dmg_opa(float scale)
{
    return static_cast<uint8_t>(clamp_int(static_cast<int>(std::lround(scale * 255.0f)), 0, 255));
}

// Clean, HUD-authentic telemetry fault banner with side accent bars.
void dmg_banner(Canvas &c, const char *text, lv_color_t col)
{
    c.fill_rect(52, 96, 136, 11, c_black(), 220);
    const lv_color_t rule = dim_col(col, 170);
    c.draw_hline(52, 187, 96, rule);
    c.draw_hline(52, 187, 106, rule);
    c.fill_rect(52, 96, 2, 11, col);
    c.fill_rect(186, 96, 2, 11, col);
    c.draw_text(kCx, 99, text, col, TextAlign::Center);
}

// Extreme-perimeter impact bezel markers (corners + animated edge pips, zero mid-screen clutter).
void dmg_impact_bezel(Canvas &c, lv_color_t primary, lv_color_t accent, uint32_t now_ms, bool stealth)
{
    const int cx[4] = {1, kW - 2, 1, kW - 2};
    const int cy[4] = {1, 1, kH - 2, kH - 2};
    const int dx[4] = {1, -1, 1, -1};
    const int dy[4] = {1, 1, -1, -1};
    for (int i = 0; i < 4; ++i) {
        const uint32_t r = dmg_hash((now_ms / 120U) ^ (static_cast<uint32_t>(i) * 0x9E3779B9U + 0x17U));
        if ((r % 100U) < 75U) {
            lv_color_t col = ((r & 4U) != 0U) ? accent : primary;
            if (stealth) col = dim_col(col, 150);
            c.draw_line(cx[i], cy[i], cx[i] + dx[i] * 6, cy[i], col);
            c.draw_line(cx[i], cy[i], cx[i], cy[i] + dy[i] * 6, col);
        }
    }
    for (int side = 0; side < 2; ++side) {
        const int py = 20 + static_cast<int>((now_ms / 70U + static_cast<uint32_t>(side) * 37U) % 72U);
        const int px = (side == 0) ? 0 : (kW - 3);
        c.fill_rect(px, py, 3, 3, stealth ? dim_col(primary, 150) : primary);
    }
}

void dmg_thermal_frame(Canvas &c, uint8_t opa, uint32_t now_ms, bool stealth)
{
    const float pulse = 0.72f + 0.28f * std::sin(static_cast<float>(now_ms) * 0.005f);
    const int base_max = stealth ? 52 : 95;
    const int edge_max = (base_max * static_cast<int>(opa)) / 255;
    for (int row = 0; row < 5; ++row) {
        const float f = static_cast<float>(5 - row) / 5.0f;
        const uint8_t ro = static_cast<uint8_t>(
            clamp_int(static_cast<int>(std::lround(static_cast<float>(edge_max) * f * pulse)), 0, 255));
        const lv_color_t rc = dim_col(c_amber(), ro);
        c.draw_hline_max(0, kW - 1, row, rc);
        c.draw_hline_max(0, kW - 1, kH - 1 - row, rc);
    }
    const uint8_t co = stealth
        ? static_cast<uint8_t>((static_cast<int>(opa) * 165) / 255)
        : opa;
    const lv_color_t cc = dim_col(c_red(), co);
    c.draw_hline(2, 9, 2, cc);
    c.draw_vline(2, 2, 9, cc);
    c.draw_hline(kW - 10, kW - 3, 2, cc);
    c.draw_vline(kW - 3, 2, 9, cc);
    c.draw_hline(2, 9, kH - 3, cc);
    c.draw_vline(2, kH - 10, kH - 3, cc);
    c.draw_hline(kW - 10, kW - 3, kH - 3, cc);
    c.draw_vline(kW - 3, kH - 10, kH - 3, cc);
}

// Compact 3 px thermal bar integrated flush above the bottom fault banner.
void dmg_thermal_banner_bar(Canvas &c, float temp_c, uint8_t opa)
{
    const float norm = clamp01((temp_c - 20.0f) / 45.0f);
    const int fill_w = clamp_int(static_cast<int>(std::lround(norm * 134.0f)), 2, 134);
    c.fill_rect(52, 92, 136, 3, c_black(), 205);
    c.draw_hline(52, 187, 92, dim_col(c_amber(), static_cast<uint8_t>((static_cast<int>(opa) * 110) / 255)));
    c.fill_rect(53, 93, fill_w, 2, dim_col(temp_c >= 50.0f ? c_red() : c_amber(), opa));
    c.draw_vline(52 + 102, 92, 94, dim_col(c_red(), opa));
}

void dmg_vsync_roll(Canvas &c, uint32_t now_ms, lv_color_t primary, lv_color_t accent)
{
    const int y = 16 + static_cast<int>((now_ms / 14U) % 76U);
    c.draw_hline(0, kW - 1, y - 1, c_black());
    c.draw_hline_max(0, kW - 1, y, primary);
    c.draw_hline_max(0, kW - 1, y + 2, dim_col(accent, 120));
}

void dmg_sync_ticks(Canvas &c, uint32_t now_ms, bool heavy)
{
    const uint32_t zseed = (now_ms / 60U) ^ 0x9933U;
    const int count = heavy ? 6 : 3;
    for (int s = 0; s < count; ++s) {
        const uint32_t sr = dmg_hash(zseed ^ (static_cast<uint32_t>(s) * 0x45D9F3BU));
        const bool right_flank = (sr & 1U) != 0U;
        const int x0 = right_flank
            ? (222 + static_cast<int>((sr >> 2) % 6U))
            : (4 + static_cast<int>((sr >> 2) % 6U));
        const int len = 6 + static_cast<int>((sr >> 13) % 9U);
        const int y = 16 + static_cast<int>((sr >> 7) % 77U);
        const uint32_t col_sel = (sr >> 19) % 3U;
        const lv_color_t col = (col_sel == 0U) ? c_cyan() : ((col_sel == 1U) ? c_red() : c_ice());
        c.draw_hline(x0, x0 + len - 1, y, col);
    }
}

// Film anchors for the three damage models. The strings are product UI, not
// prose: the same plate is drawn in every mode, the Design Lab and the web app.
const char *dmg_source_label(uint8_t style)
{
    switch (style) {
        case 1U: return "SRC: MARK XLII // IRON MAN 3";
        case 2U: return "SRC: MARK L // INFINITY WAR";
        default: return "SRC: MARK XLVI // CIVIL WAR";
    }
}

void dmg_source_plate(Canvas &c, uint8_t style, uint8_t opa)
{
    const lv_color_t col = (style == 1U) ? dim_col(c_amber(), opa)
                         : (style == 2U) ? dim_col(c_red(), opa)
                                         : dim_col(c_cyan(), opa);
    c.fill_rect(42, 110, 156, 11, c_black(), 210);
    c.draw_rect(42, 110, 156, 11, col);
    c.draw_text(kCx, 113, dmg_source_label(style), col, TextAlign::Center);
}

// Per-mode, per-model damage art: zero stationary mid-screen geometry.
// All central-screen effects run on the live HUD primitives and framebuffer
// post-passes; dedicated overlays stay strictly on the bezel and bottom banner.
void render_mode_damage(Canvas &c, const hud_ui::HudInput &in, float scale,
                        hud_ui::HudMode mode, uint8_t style)
{
    if (scale <= 0.45f) return;
    const uint8_t opa = dmg_opa(scale);
    const uint32_t now = in.now_ms;
    const lv_color_t amber = dim_col(c_amber(), opa);
    const lv_color_t red = dim_col(c_red(), opa);
    const lv_color_t cyan = dim_col(c_cyan(), opa);
    const lv_color_t mint = dim_col(c_mint(), opa);
    const lv_color_t ice = dim_col(c_ice(), opa);
    const lv_color_t gold = dim_col(c_gold(), opa);
    const bool stealth = (mode == hud_ui::HudMode::Stealth);

    if (style == 0U) {
        lv_color_t pri = red;
        lv_color_t acc = cyan;
        const char *label = "OPTICS FAULT";
        switch (mode) {
            case hud_ui::HudMode::Mark46:     pri = red;  acc = cyan;  label = "OPTICS FAULT";    break;
            case hud_ui::HudMode::Combat:     pri = red;  acc = amber; label = "TARGETING FAULT"; break;
            case hud_ui::HudMode::Flight:     pri = amber; acc = mint; label = "OPTICS MISALIGN"; break;
            case hud_ui::HudMode::Radar:      pri = red;  acc = cyan;  label = "ARRAY FAULT";     break;
            case hud_ui::HudMode::SuitCore3D: pri = red;  acc = amber; label = "DISPLAY DRIVER";  break;
            case hud_ui::HudMode::Stealth:
                pri = dim_col(c_red(), 185);
                acc = dim_col(c_amber(), 150);
                label = "EMITTER FAULT";
                break;
            case hud_ui::HudMode::Mark2:      pri = ice;  acc = red;   label = "HUD OPTICS ERR";  break;
            case hud_ui::HudMode::Mark3:      pri = gold; acc = red;   label = "PROJ BUS FAULT";  break;
            case hud_ui::HudMode::Mark42:     pri = gold; acc = cyan;  label = "MODULAR BUS ERR"; break;
            default: break;
        }
        dmg_impact_bezel(c, pri, acc, now, stealth);
        dmg_banner(c, label, pri);
        return;
    }

    if (style == 1U) {
        char tbuf[24];
        std::snprintf(tbuf, sizeof(tbuf), "THERMAL %.1fC", in.temp_c);
        dmg_thermal_frame(c, opa, now, stealth);
        const uint8_t bar_opa = stealth
            ? static_cast<uint8_t>((static_cast<int>(opa) * 180) / 255)
            : opa;
        const lv_color_t banner_col = stealth ? dim_col(c_amber(), 190) : amber;
        dmg_thermal_banner_bar(c, in.temp_c, bar_opa);
        dmg_banner(c, tbuf, banner_col);
        return;
    }

    lv_color_t col = cyan;
    lv_color_t acc = c_red();
    lv_color_t roll_pri = dim_col(c_cyan(), 180);
    const char *label = "HOLO SYNC LOST";
    switch (mode) {
        case hud_ui::HudMode::Mark46:
            col = cyan; acc = c_red(); roll_pri = dim_col(c_cyan(), 180); label = "HOLO SYNC LOST";
            break;
        case hud_ui::HudMode::Combat:
            col = red; acc = c_cyan(); roll_pri = dim_col(c_red(), 180); label = "TRACK SYNC LOST";
            break;
        case hud_ui::HudMode::Flight:
            col = mint; acc = c_cyan(); roll_pri = dim_col(c_mint(), 150); label = "AHRS DESYNC";
            break;
        case hud_ui::HudMode::Radar:
            col = cyan; acc = c_red(); roll_pri = dim_col(c_cyan(), 160); label = "RF BUS DESYNC";
            break;
        case hud_ui::HudMode::SuitCore3D:
            col = cyan; acc = c_red(); roll_pri = dim_col(c_cyan(), 160); label = "IMU BUS LOST";
            break;
        case hud_ui::HudMode::Stealth:
            if (((now / 260U) & 1U) == 0U) {
                c.fill_rect(0, 0, kW, 4, red, 105);
                c.fill_rect(0, kH - 4, kW, 4, red, 105);
            }
            col = red; acc = c_amber(); roll_pri = dim_col(c_red(), 165); label = "LINK SYNC LOST";
            break;
        case hud_ui::HudMode::Mark2:
            col = ice; acc = c_cyan(); roll_pri = dim_col(c_ice(), 150); label = "CAL BUS LOST";
            break;
        case hud_ui::HudMode::Mark3:
            col = gold; acc = c_cyan(); roll_pri = dim_col(c_gold(), 150); label = "SYS SYNC LOST";
            break;
        case hud_ui::HudMode::Mark42:
            col = gold; acc = c_cyan(); roll_pri = dim_col(c_mk42_gold(), 165); label = "SUIT LINK LOST";
            break;
        default: break;
    }
    dmg_vsync_roll(c, now, roll_pri, acc);
    dmg_banner(c, label, col);
}

// Full damage chain: mode art, signal overlays, model post pass, then the
// source plate. The plate is drawn last so sheared rows, tears and heat
// shimmer cannot move or erase the film anchor.
void render_battle_damage_post_impl(Canvas &c, const hud_ui::HudInput &in,
                                    float glitch_scale, bool heavy,
                                    hud_ui::HudMode mode, uint8_t style,
                                    bool banner_active)
{
    if (glitch_scale <= 0.45f) return;
    render_mode_damage(c, in, glitch_scale, mode, style);

    // Crisp horizontal flank sync-error ticks (signal model only).
    if (style >= 2U && glitch_scale > 0.5f &&
        (heavy || (dmg_hash((in.now_ms / 75U) ^ 0x7777U) % 100U) < 35U)) {
        dmg_sync_ticks(c, in.now_ms, heavy);
    }

    // Intermittent SYS.FAULT warning flash box (signal model only).
    if (style >= 2U && glitch_scale > 0.7f && heavy && !banner_active &&
        (dmg_hash((in.now_ms / 110U) ^ 0x3333U) % 100U) < 55U) {
        const uint32_t wr = dmg_hash((in.now_ms / 110U) ^ 0x61C8U);
        const int wx = 70 + static_cast<int>(wr % 5U) - 2;
        const int wy = 17 + static_cast<int>((wr >> 4) % 5U) - 2;
        const lv_color_t wcol = ((wr & 8U) != 0U) ? c_amber() : c_red();
        c.fill_rect(wx, wy, 100, 11, c_black(), 210);
        c.draw_rect(wx, wy, 100, 11, wcol);
        c.draw_text(wx + 50, wy + 3, "SYS.FAULT // WARN", wcol, TextAlign::Center);
    }

    // Model-specific post pass: tears, heat shimmer or optical combiner shear.
    const uint8_t sev = heavy ? 2 : 1;
    c.apply_damage_artifacts(in.now_ms / 50U, sev, style);
    dmg_source_plate(c, style, dmg_opa(glitch_scale));
}

void render_battle_damage_post(Canvas &c, const hud_ui::HudInput &in, float glitch_scale, bool heavy)
{
    render_battle_damage_post_impl(c, in, glitch_scale, heavy, g_settings.mode,
                                   static_cast<uint8_t>(g_settings.damage_style),
                                   timer_active(in.now_ms, g_banner_until_ms));
}

void render_mode(Canvas &c, hud_ui::HudMode mode, const hud_ui::HudInput &in,
                 hud_parallax::Offset off, float t_sec, const AnimFx &fx)
{
    switch (mode) {
        case hud_ui::HudMode::Mark46:        render_mark46(c, in, off, t_sec, fx); break;
        case hud_ui::HudMode::Combat:        render_combat(c, in, off, t_sec, fx); break;
        case hud_ui::HudMode::Flight:        render_flight(c, in, off, fx); break;
        case hud_ui::HudMode::Radar:         render_radar(c, in, off, t_sec, fx); break;
        case hud_ui::HudMode::SuitCore3D:    render_suit_core_3d(c, in, off, t_sec, fx); break;
        case hud_ui::HudMode::Stealth:       render_stealth(c, in, off, fx); break;
        case hud_ui::HudMode::Mark2:         render_mark2(c, in, off, t_sec, fx); break;
        case hud_ui::HudMode::Mark3:         render_mark3(c, in, off, fx); break;
        case hud_ui::HudMode::Mark42:        render_mark42(c, in, off, fx); break;
        default:                             render_mark46(c, in, off, t_sec, fx); break;
    }
    draw_proximity_fx(c, in, fx);
}

inline float sin_poly_f(float a)
{
    constexpr float kTwoPi = 2.0f * kPi;
    while (a > kPi) a -= kTwoPi;
    while (a < -kPi) a += kTwoPi;
    if (a > 0.5f * kPi) a = kPi - a;
    else if (a < -0.5f * kPi) a = -kPi - a;
    const float a2 = a * a;
    return a * (1.0f - a2 * (0.16666667f - a2 * 0.00833333f));
}

inline float cos_poly_f(float a)
{
    return sin_poly_f(a + 0.5f * kPi);
}

// Left-to-right 3D curved vertical tick-ruler ribs during the mid-swipe crossover.
void draw_switch_tick_rib(Canvas &c, hud_ui::HudMode prev, float u)
{
    if (u < hud_switch::kRibStart || u >= hud_switch::kRibEnd) return;
    const lv_color_t prev_col = mode_accent(prev);

    auto draw_rib = [&](float p, lv_color_t base_col, int tick_major, int tick_minor, uint8_t max_opa) {
        const float env = clamp01(4.0f * p * (1.0f - p));
        if (env <= 0.01f) return;
        const float angle = hud_switch::kRibMaxAngle * (2.0f * p - 1.0f);
        const float sa = sin_poly_f(angle);
        const float x_amp = hud_switch::kCylRadiusPx * sa;
        const int base_opa = static_cast<int>(std::lround(static_cast<float>(max_opa) * env));
        if (base_opa <= 4) return;
        const uint8_t white_mix = static_cast<uint8_t>(std::lround(140.0f * env));
        const lv_color_t spine_base = lv_color_mix(c_white(), base_col, white_mix);
        const int minor_opa_base = (base_opa * 145) / 255;

        for (int y = 8; y <= 126; ++y) {
            const float yn = static_cast<float>(y - kCy) / 67.0f;
            const float yn2 = yn * yn;
            const float bow = 1.0f - 0.14f * yn2;
            const int xr = kCx + static_cast<int>(std::lround(x_amp * bow));
            const float vfade = clamp01(1.0f - 0.55f * yn2);
            const int vfade_i = static_cast<int>(std::lround(255.0f * vfade));
            const int row_opa = (base_opa * vfade_i) / 255;
            if (row_opa <= 6) continue;
            c.set_px_max(xr, y, dim_col(spine_base, static_cast<uint8_t>(row_opa)));
            const int dy = y >= kCy ? (y - kCy) : (kCy - y);
            if ((dy % 8) == 0) {
                c.draw_hline_max(xr - tick_major, xr + 2, y, dim_col(base_col, static_cast<uint8_t>(row_opa)));
            } else if ((dy % 4) == 0) {
                const int m_opa = (minor_opa_base * vfade_i) / 255;
                c.draw_hline_max(xr - tick_minor, xr + 1, y, dim_col(base_col, static_cast<uint8_t>(m_opa)));
            } else if ((dy % 2) == 0) {
                const int f_opa = (row_opa * 110) / 255;
                c.set_px_max(xr - 1, y, dim_col(base_col, static_cast<uint8_t>(f_opa)));
            }
        }
    };

    if (u < hud_switch::kRibPrimaryEnd) {
        const float p1 = linstep(hud_switch::kRibStart, hud_switch::kRibPrimaryEnd, u);
        draw_rib(p1, prev_col, 8, 4, 215);
    }
    if (u >= hud_switch::kRibSecStart) {
        const float p2 = linstep(hud_switch::kRibSecStart, hud_switch::kRibEnd, u);
        draw_rib(p2, prev_col, 5, 2, 145);
    }
}

// Left-to-right staggered volumetric energy ribbons + side visor wash during crossover.
void draw_switch_ribbons(Canvas &c, hud_ui::HudMode prev, float u)
{
    if (u < hud_switch::kRibbonStart || u >= hud_switch::kRibbonEnd) return;
    const lv_color_t prev_col = mode_accent(prev);

    if (u >= hud_switch::kRibbonWashStart && u < hud_switch::kRibbonWashEnd) {
        const float wu = linstep(hud_switch::kRibbonWashStart, hud_switch::kRibbonWashEnd, u);
        const float wenv = clamp01(4.0f * wu * (1.0f - wu));
        const int wash_opa = static_cast<int>(std::lround(72.0f * wenv));
        if (wash_opa > 4) {
            for (int x = 0; x < 16; ++x) {
                const int edge_opa = (wash_opa * (16 - x)) / 16;
                if (edge_opa <= 2) continue;
                const lv_color_t col = dim_col(prev_col, static_cast<uint8_t>(edge_opa));
                const int y_pad = (x * 14) / 16;
                c.draw_vline_max(x, 8 + y_pad, kH - 9 - y_pad, col);
                c.draw_vline_max(kW - 1 - x, 8 + y_pad, kH - 9 - y_pad, col);
            }
        }
    }

    const lv_color_t core_base = lv_color_mix(c_white(), prev_col, 165);
    for (size_t i = 0; i < hud_switch::kRibbonCount; ++i) {
        const hud_switch::RibbonSpec &rb = hud_switch::kRibbons[i];
        const float tr = linstep(hud_switch::kRibbonStart + rb.delay, hud_switch::kRibbonEnd, u);
        if (tr <= 0.005f || tr >= 0.995f) continue;
        const float elr = tr * (2.0f - tr);
        const float env = clamp01(4.0f * tr * (1.0f - tr));
        const int x_head = static_cast<int>(std::lround(
            -24.0f + static_cast<float>(kW + rb.len + 48) * elr));
        const int core_span = rb.len / 4;

        for (int dy = -rb.half_h; dy <= rb.half_h; ++dy) {
            const int y = rb.y + dy;
            if (y < 0 || y >= kH) continue;
            const int ady = dy >= 0 ? dy : -dy;
            const float ny = static_cast<float>(ady) / static_cast<float>(rb.half_h + 1);
            const float inv_ny = 1.0f - ny;
            const float yfall = inv_ny * inv_ny;
            const int opa = static_cast<int>(std::lround(
                static_cast<float>(rb.alpha) * env * yfall));
            if (opa <= 4) continue;
            const int span = static_cast<int>(std::lround(
                static_cast<float>(rb.len) * (1.0f - 0.45f * ny)));
            if (span < 2) continue;
            const int sx0 = x_head - span + 1;
            const int smid = x_head - (span / 2);
            const lv_color_t tail_col = dim_col(prev_col, static_cast<uint8_t>((opa * 115) / 255));
            const lv_color_t body_col = dim_col(prev_col, static_cast<uint8_t>(opa));
            if (sx0 < smid) c.draw_hline_max(sx0, smid - 1, y, tail_col);
            if (smid <= x_head) c.draw_hline_max(smid, x_head, y, body_col);
            if (ady <= 1 && core_span >= 2) {
                const int cx0 = x_head - core_span + 1;
                const int core_opa = (opa * 190) / 255;
                if (core_opa > 4) {
                    const lv_color_t core_col = dim_col(core_base, static_cast<uint8_t>(core_opa));
                    c.draw_hline_max(cx0, x_head, y, core_col);
                }
            }
        }
    }
}

// Multi-depth cylindrical HUD transition with mid-swipe optical ribs/ribbons
// (0.12..0.54) and pure real-HUD arrival (0.54..1.00).
void render_switch_layer(Canvas &c, hud_ui::HudMode prev, hud_ui::HudMode next,
                         uint32_t elapsed_ms, const hud_ui::HudInput &in,
                         hud_parallax::Offset off, float t_sec, const AnimFx &fx)
{
#ifdef ARDUINO
    const bool perf_on = g_switch_perf_enabled;
    const uint32_t perf_t0 = perf_on ? micros() : 0U;
    uint32_t perf_clear = 0, perf_render = 0, perf_blur = 0, perf_cyl = 0, perf_fx = 0;
    uint8_t perf_layers = 0;
    g_perf_prep_us = 0;
    g_perf_wait_c0_us = 0;
#define SW_PERF_MARK(var, block) do { \
        if (perf_on) { const uint32_t _s = micros(); block; (var) += micros() - _s; } \
        else { block; } \
    } while (0)
#else
#define SW_PERF_MARK(var, block) do { block; } while (0)
#endif

    auto finish_perf = [&]() {
#ifdef ARDUINO
        if (perf_on) {
            g_switch_perf_sample.elapsed_ms = elapsed_ms;
            g_switch_perf_sample.total_us = micros() - perf_t0;
            g_switch_perf_sample.clear_us = perf_clear;
            g_switch_perf_sample.render_us = perf_render;
            g_switch_perf_sample.blur_us = perf_blur;
            g_switch_perf_sample.cyl_us = perf_cyl;
            g_switch_perf_sample.fx_us = perf_fx;
            g_switch_perf_sample.prep_us = g_perf_prep_us;
            g_switch_perf_sample.wait_c0_us = g_perf_wait_c0_us;
            g_switch_perf_sample.post_us = 0U;
            g_switch_perf_sample.layers = perf_layers;
            g_switch_perf_sample.buf_in_psram = g_switch_buf ? esp_ptr_external_ram(g_switch_buf) : false;
            g_switch_perf_ready = true;
        }
#endif
    };

    if (elapsed_ms == 0U && !g_restart_snapshot) {
        c.clear(c_black());
        g_displayed_mode = prev;
        SW_PERF_MARK(perf_render, render_mode(c, prev, in, off, t_sec, fx));
        finish_perf();
        return;
    }

    const float u = clamp01(static_cast<float>(elapsed_ms) /
                            static_cast<float>(hud_switch::kTotalMs));
    if (u >= hud_switch::kSettleU) {
        c.clear(c_black());
        g_displayed_mode = next;
        SW_PERF_MARK(perf_render, render_mode(c, next, in, off, t_sec, fx));
        finish_perf();
        return;
    }

    const lv_color_t prev_accent = mode_accent(prev);
    const lv_color_t next_accent = mode_accent(next);
    SW_PERF_MARK(perf_clear, c.clear(c_black()));

    if (!ensure_switch_buffer()) {
        if (u < hud_switch::kOldCenterEnd) {
            const uint8_t old_opa = static_cast<uint8_t>(std::lround(
                255.0f * (1.0f - smoothstep(hud_switch::kOldCenterFadeStart,
                                            hud_switch::kOldCenterFadeEnd, u))));
            if (old_opa > 0) {
                g_displayed_mode = prev;
                SW_PERF_MARK(perf_render, render_mode(c, prev, in, off, t_sec, fx));
                c.fade(old_opa);
            }
        } else if (u >= hud_switch::kNewCenterStart) {
            const uint8_t new_opa = static_cast<uint8_t>(std::lround(
                255.0f * smoothstep(hud_switch::kNewCenterFadeStart,
                                    hud_switch::kNewCenterFadeEnd, u)));
            if (new_opa > 0) {
                g_displayed_mode = next;
                SW_PERF_MARK(perf_render, render_mode(c, next, in, off, t_sec, fx));
                c.fade(new_opa);
            }
        }
    } else if (u < hud_switch::kOldCenterEnd) {
        // Phase 1: Outgoing real HUD 2-depth parallax whip-out to the right.
        if (g_restart_snapshot) {
            if (u < hud_switch::kOldOuterEnd) {
                const float t_oo = linstep(hud_switch::kOldOuterStart, hud_switch::kOldOuterEnd, u);
                const float e_oo = t_oo * t_oo * (0.35f + 0.65f * t_oo);
                const float yaw_oo = hud_switch::kOldOuterMaxYaw * e_oo;
                const float bend_oo = smoothstep(0.0f, hud_switch::kOldOuterBendEnd, u);
                const int blur_oo = static_cast<int>(std::lround(
                    static_cast<float>(hud_switch::kOldOuterMaxBlurPx) *
                    smoothstep(hud_switch::kOldOuterBlurStart, hud_switch::kOldOuterBlurEnd, u)));
                const int vblm_oo = static_cast<int>(std::lround(
                    static_cast<float>(hud_switch::kOldOuterMaxVBloomOpa) *
                    smoothstep(hud_switch::kOldOuterVBloomStart, hud_switch::kOldOuterVBloomEnd, u)));
                const int chr_oo = static_cast<int>(std::lround(
                    static_cast<float>(hud_switch::kOldOuterMaxChromaPx) *
                    smoothstep(hud_switch::kOldOuterChromaStart, hud_switch::kOldOuterChromaEnd, u)));
                const uint8_t opa_oo = static_cast<uint8_t>(std::lround(
                    255.0f * (1.0f - smoothstep(hud_switch::kOldOuterFadeStart,
                                                hud_switch::kOldOuterFadeEnd, u))));
                if (opa_oo > 0) {
                    SW_PERF_MARK(perf_cyl, switch_cyl(c, g_switch_buf, yaw_oo, bend_oo, chr_oo, prev_accent,
                                       opa_oo, 0, static_cast<uint8_t>(vblm_oo), false, false, true));
                    SW_PERF_MARK(perf_blur, switch_blur(c, blur_oo, 1));
#ifdef ARDUINO
                    ++perf_layers;
#endif
                }
            }
        } else {
            Canvas c_layer(c, g_switch_buf);
            c_layer.clear_clip();

            bool drew_outer = false;
            if (u < hud_switch::kOldOuterEnd) {
                const float t_oo = linstep(hud_switch::kOldOuterStart, hud_switch::kOldOuterEnd, u);
                const float e_oo = t_oo * t_oo * (0.35f + 0.65f * t_oo);
                const float yaw_oo = hud_switch::kOldOuterMaxYaw * e_oo;
                const float bend_oo = smoothstep(0.0f, hud_switch::kOldOuterBendEnd, u);
                const int blur_oo = static_cast<int>(std::lround(
                    static_cast<float>(hud_switch::kOldOuterMaxBlurPx) *
                    smoothstep(hud_switch::kOldOuterBlurStart, hud_switch::kOldOuterBlurEnd, u)));
                const int vblm_oo = static_cast<int>(std::lround(
                    static_cast<float>(hud_switch::kOldOuterMaxVBloomOpa) *
                    smoothstep(hud_switch::kOldOuterVBloomStart, hud_switch::kOldOuterVBloomEnd, u)));
                const int chr_oo = static_cast<int>(std::lround(
                    static_cast<float>(hud_switch::kOldOuterMaxChromaPx) *
                    smoothstep(hud_switch::kOldOuterChromaStart, hud_switch::kOldOuterChromaEnd, u)));
                const uint8_t opa_oo = static_cast<uint8_t>(std::lround(
                    255.0f * (1.0f - smoothstep(hud_switch::kOldOuterFadeStart,
                                                hud_switch::kOldOuterFadeEnd, u))));
                if (opa_oo > 0) {
                    AnimFx fx_oo = fx;
                    fx_oo.center_opa = 0;
                    fx_oo.flank_opa = 255;
                    fx_oo.periph_opa = 255;
                    SW_PERF_MARK(perf_clear, c_layer.clear(c_black()));
                    g_displayed_mode = prev;
                    SW_PERF_MARK(perf_render, render_mode(c_layer, prev, in, off, t_sec, fx_oo));
                    SW_PERF_MARK(perf_blur, switch_blur(c_layer, blur_oo, 1, true));
                    SW_PERF_MARK(perf_cyl, switch_cyl(c, g_switch_buf, yaw_oo, bend_oo, chr_oo, prev_accent,
                                       opa_oo, 0, static_cast<uint8_t>(vblm_oo), false, true, true));
                    drew_outer = true;
#ifdef ARDUINO
                    ++perf_layers;
#endif
                }
            }

            const float t_oc = linstep(hud_switch::kOldCenterStart, hud_switch::kOldCenterEnd, u);
            const float e_oc = t_oc * t_oc * (0.35f + 0.65f * t_oc);
            const float yaw_oc = hud_switch::kOldCenterMaxYaw * e_oc;
            const float bend_oc = smoothstep(hud_switch::kOldCenterStart, hud_switch::kOldCenterBendEnd, u);
            const int blur_oc = static_cast<int>(std::lround(
                static_cast<float>(hud_switch::kOldCenterMaxBlurPx) *
                smoothstep(hud_switch::kOldCenterBlurStart, hud_switch::kOldCenterBlurEnd, u)));
            const int vblm_oc = static_cast<int>(std::lround(
                static_cast<float>(hud_switch::kOldCenterMaxVBloomOpa) *
                smoothstep(hud_switch::kOldCenterVBloomStart, hud_switch::kOldCenterVBloomEnd, u)));
            const int chr_oc = static_cast<int>(std::lround(
                static_cast<float>(hud_switch::kOldCenterMaxChromaPx) *
                smoothstep(hud_switch::kOldCenterChromaStart, hud_switch::kOldCenterChromaEnd, u)));
            const uint8_t opa_oc = static_cast<uint8_t>(std::lround(
                255.0f * (1.0f - smoothstep(hud_switch::kOldCenterFadeStart,
                                            hud_switch::kOldCenterFadeEnd, u))));
            if (opa_oc > 0) {
                AnimFx fx_oc = fx;
                const float scale_oc = 1.0f - 0.14f * e_oc;
                fx_oc.z_inner *= scale_oc;
                fx_oc.z_mid *= scale_oc;
                fx_oc.z_outer *= scale_oc;
                fx_oc.boot_rot_rad += 0.55f * e_oc;
                fx_oc.center_opa = 255;
                fx_oc.flank_opa = 0;
                fx_oc.periph_opa = 0;
                SW_PERF_MARK(perf_clear, c_layer.clear(c_black()));
                g_displayed_mode = prev;
                SW_PERF_MARK(perf_render, render_mode(c_layer, prev, in, off, t_sec, fx_oc));
                SW_PERF_MARK(perf_blur, switch_blur(c_layer, blur_oc, 1, true));
                SW_PERF_MARK(perf_cyl, switch_cyl(c, g_switch_buf, yaw_oc, bend_oc, chr_oc, prev_accent,
                                   opa_oc, 0, static_cast<uint8_t>(vblm_oc), drew_outer, true, !drew_outer));
#ifdef ARDUINO
                ++perf_layers;
#endif
            }
        }
    } else if (u >= hud_switch::kNewCenterStart) {
        // Phase 3: Incoming real HUD 3-layer staggered cylindrical whip-in & assembly.
        Canvas c_layer(c, g_switch_buf);
        c_layer.clear_clip();

        bool has_pixels = false;
        bool layer1_was_identity = false;
        bool layer2_was_identity = false;

    // Layer 1: Real Center Core
    {
        const float t1 = linstep(hud_switch::kNewCenterStart, hud_switch::kNewCenterEnd, u);
        const float slam1 = 1.0f - ease_out_cubic(t1);
        const float os1 = linstep(hud_switch::kNewCenterOvershootStart, hud_switch::kNewCenterEnd, u);
        const float ov1 = hud_switch::kNewCenterOvershootRad * (4.0f * os1 * (1.0f - os1));
        const float yaw1 = hud_switch::kNewCenterMaxYaw * slam1 + ov1;
        const float bend1 = clamp01(std::fabs(yaw1) / hud_switch::kNewCenterBendYawNorm);
        const int blur1 = static_cast<int>(std::lround(
            static_cast<float>(hud_switch::kNewCenterMaxBlurPx) * slam1 * slam1));
        const int vblm1 = static_cast<int>(std::lround(
            static_cast<float>(hud_switch::kNewCenterMaxVBloomOpa) * slam1));
        const int chr1 = static_cast<int>(std::lround(
            static_cast<float>(hud_switch::kNewCenterMaxChromaPx) * slam1));
        const uint8_t opa1 = static_cast<uint8_t>(std::lround(
            255.0f * smoothstep(hud_switch::kNewCenterFadeStart, hud_switch::kNewCenterFadeEnd, u)));
        const float wf1 = linstep(hud_switch::kNewCenterFlashStart, hud_switch::kNewCenterFlashEnd, u);
        const uint8_t flash1 = static_cast<uint8_t>(std::lround(
            static_cast<float>(hud_switch::kNewCenterFlashMaxOpa) * (4.0f * wf1 * (1.0f - wf1))));

        if (opa1 > 0) {
            AnimFx fx1{};
            const float s1 = linstep(hud_switch::kNewCenterAsmStart, hud_switch::kNewCenterAsmEnd, u);
            fx1.z_inner = 1.0f + 0.24f * (1.0f - ease_out_cubic(linstep(0.00f, 0.72f, s1)));
            fx1.z_mid   = 1.0f + 0.30f * (1.0f - ease_out_cubic(linstep(0.08f, 0.84f, s1)));
            fx1.z_outer = 1.0f + 0.36f * (1.0f - ease_out_cubic(linstep(0.16f, 1.00f, s1)));
            fx1.boot_rot_rad = (1.0f - ease_out_cubic(linstep(0.00f, 0.90f, s1))) * 1.55f;
            fx1.center_opa = 255;
            fx1.flank_opa = 0;
            fx1.periph_opa = 0;
            g_displayed_mode = next;
            const bool layer1_identity = (blur1 == 0 && std::fabs(yaw1) < 0.0005f &&
                                          bend1 < 0.0005f && chr1 == 0 && opa1 == 255 &&
                                          flash1 == 0 && vblm1 == 0);
            if (layer1_identity) {
                layer1_was_identity = true;
                SW_PERF_MARK(perf_render, render_mode(c, next, in, off, t_sec, fx1));
            } else {
                SW_PERF_MARK(perf_clear, c_layer.clear(c_black()));
                SW_PERF_MARK(perf_render, render_mode(c_layer, next, in, off, t_sec, fx1));
                SW_PERF_MARK(perf_blur, switch_blur(c_layer, blur1, 1, true));
                SW_PERF_MARK(perf_cyl, switch_cyl(c, g_switch_buf, yaw1, bend1, chr1, next_accent,
                                   opa1, flash1, static_cast<uint8_t>(vblm1), false, true, true));
            }
            has_pixels = true;
#ifdef ARDUINO
            ++perf_layers;
#endif
        }
    }

    // Layer 2: Real Flanks & Telemetry Bars
        if (u >= hud_switch::kNewFlankStart) {
        const float t2 = linstep(hud_switch::kNewFlankStart, hud_switch::kNewFlankEnd, u);
        const float slam2 = 1.0f - ease_out_cubic(t2);
        const float os2 = linstep(hud_switch::kNewFlankOvershootStart, hud_switch::kNewFlankEnd, u);
        const float ov2 = hud_switch::kNewFlankOvershootRad * (4.0f * os2 * (1.0f - os2));
        const float yaw2 = hud_switch::kNewFlankMaxYaw * slam2 + ov2;
        const float bend2 = clamp01(std::fabs(yaw2) / hud_switch::kNewFlankBendYawNorm);
        const int blur2 = static_cast<int>(std::lround(
            static_cast<float>(hud_switch::kNewFlankMaxBlurPx) * slam2 * slam2));
        const int vblm2 = static_cast<int>(std::lround(
            static_cast<float>(hud_switch::kNewFlankMaxVBloomOpa) * slam2));
        const int chr2 = static_cast<int>(std::lround(
            static_cast<float>(hud_switch::kNewFlankMaxChromaPx) * slam2));
        const uint8_t opa2 = static_cast<uint8_t>(std::lround(
            255.0f * smoothstep(hud_switch::kNewFlankFadeStart, hud_switch::kNewFlankFadeEnd, u)));
        const float wf2 = linstep(hud_switch::kNewFlankFlashStart, hud_switch::kNewFlankFlashEnd, u);
        const uint8_t flash2 = static_cast<uint8_t>(std::lround(
            static_cast<float>(hud_switch::kNewFlankFlashMaxOpa) * (4.0f * wf2 * (1.0f - wf2))));

        if (opa2 > 0) {
            AnimFx fx2{};
            const float s2 = linstep(hud_switch::kNewFlankAsmStart, hud_switch::kNewFlankAsmEnd, u);
            fx2.center_opa = 0;
            fx2.flank_opa = 255;
            fx2.periph_opa = 0;
            fx2.split_t = 0.35f + 0.65f * ease_out_cubic(linstep(0.00f, 0.58f, s2));
            fx2.bar_h_t = 0.18f + 0.82f * smoothstep(0.00f, 0.52f, s2);
            fx2.bar_fill_t = smoothstep(0.28f, 0.95f, s2);
            fx2.detail_t = smoothstep(0.35f, 0.90f, s2);
            g_displayed_mode = next;
            const bool layer2_identity = (blur2 == 0 && std::fabs(yaw2) < 0.0005f &&
                                          bend2 < 0.0005f && chr2 == 0 && opa2 == 255 &&
                                          flash2 == 0 && vblm2 == 0);
            if (layer1_was_identity && layer2_identity && next != hud_ui::HudMode::Radar) {
                layer2_was_identity = true;
                SW_PERF_MARK(perf_render, render_mode(c, next, in, off, t_sec, fx2));
            } else {
                SW_PERF_MARK(perf_clear, c_layer.clear(c_black()));
                SW_PERF_MARK(perf_render, render_mode(c_layer, next, in, off, t_sec, fx2));
                SW_PERF_MARK(perf_blur, switch_blur(c_layer, blur2, 1, true));
                SW_PERF_MARK(perf_cyl, switch_cyl(c, g_switch_buf, yaw2, bend2, chr2, next_accent,
                                   opa2, flash2, static_cast<uint8_t>(vblm2), has_pixels, true, !has_pixels));
            }
            has_pixels = true;
#ifdef ARDUINO
            ++perf_layers;
#endif
        }
    }

    // Layer 3: Real Periphery, Readouts, Compass & Status Hexes
    if (u >= hud_switch::kNewPeriphStart) {
        const float t3 = linstep(hud_switch::kNewPeriphStart, hud_switch::kNewPeriphEnd, u);
        const float slam3 = 1.0f - ease_out_cubic(t3);
        const float yaw3 = hud_switch::kNewPeriphMaxYaw * slam3;
        const float bend3 = clamp01(std::fabs(yaw3) / hud_switch::kNewPeriphBendYawNorm);
        const int blur3 = static_cast<int>(std::lround(
            static_cast<float>(hud_switch::kNewPeriphMaxBlurPx) * slam3 * slam3));
        const int vblm3 = static_cast<int>(std::lround(
            static_cast<float>(hud_switch::kNewPeriphMaxVBloomOpa) * slam3));
        const int chr3 = static_cast<int>(std::lround(
            static_cast<float>(hud_switch::kNewPeriphMaxChromaPx) * slam3));
        float opa3_f = smoothstep(hud_switch::kNewPeriphFadeStart, hud_switch::kNewPeriphFadeEnd, u);
        if (u >= hud_switch::kNewPeriphFlickerStart && u < hud_switch::kNewPeriphFlickerEnd) {
            opa3_f *= 0.40f;
        }
        const uint8_t opa3 = static_cast<uint8_t>(std::lround(255.0f * opa3_f));
        const float wf3 = linstep(hud_switch::kNewPeriphFlashStart, hud_switch::kNewPeriphFlashEnd, u);
        const uint8_t flash3 = static_cast<uint8_t>(std::lround(
            static_cast<float>(hud_switch::kNewPeriphFlashMaxOpa) * (4.0f * wf3 * (1.0f - wf3))));

        if (opa3 > 0) {
            AnimFx fx3{};
            fx3.center_opa = 0;
            fx3.flank_opa = 0;
            fx3.periph_opa = 255;
            fx3.top_t = ease_out_cubic(linstep(hud_switch::kNewPeriphStart, hud_switch::kNewPeriphTopEnd, u));
            fx3.detail_t = smoothstep(0.50f, 0.90f,
                                      linstep(hud_switch::kNewPeriphStart, hud_switch::kNewPeriphFlashEnd, u));
            g_displayed_mode = next;
            const bool layer3_identity = (blur3 == 0 && std::fabs(yaw3) < 0.0005f &&
                                          bend3 < 0.0005f && chr3 == 0 && opa3 == 255 &&
                                          flash3 == 0 && vblm3 == 0);
            if (layer1_was_identity && layer2_was_identity && layer3_identity &&
                next != hud_ui::HudMode::Radar) {
                SW_PERF_MARK(perf_render, render_mode(c, next, in, off, t_sec, fx3));
            } else {
                SW_PERF_MARK(perf_clear, c_layer.clear(c_black()));
                SW_PERF_MARK(perf_render, render_mode(c_layer, next, in, off, t_sec, fx3));
                SW_PERF_MARK(perf_blur, switch_blur(c_layer, blur3, 1, true));
                SW_PERF_MARK(perf_cyl, switch_cyl(c, g_switch_buf, yaw3, bend3, chr3, next_accent,
                                   opa3, flash3, static_cast<uint8_t>(vblm3), has_pixels, true, !has_pixels));
            }
#ifdef ARDUINO
            ++perf_layers;
#endif
        }
    }
    }

    SW_PERF_MARK(perf_fx, {
        draw_switch_tick_rib(c, prev, u);
        draw_switch_ribbons(c, prev, u);
    });
    finish_perf();
#undef SW_PERF_MARK
}

void render_boot_energy_mark7(Canvas &c, float p)
{
    // Phase 2 (0.14..0.34): Explosive cyan-white visor optical flash
    if (p >= 0.14f && p < 0.34f) {
        const float flash = (p < 0.22f) ? smoothstep(0.14f, 0.22f, p) : (1.0f - smoothstep(0.22f, 0.34f, p));
        for (int y = 0; y < kH; ++y) {
            const float dy_norm = std::fabs(static_cast<float>(y - kCy)) / 67.0f;
            const float band = clamp01(1.0f - dy_norm * (1.25f - 0.85f * flash));
            const float core_mix = clamp01(1.0f - dy_norm / (0.30f * flash + 0.04f));
            const lv_color_t col = scale_rgb(
                static_cast<uint8_t>(std::lround(235.0f * core_mix)),
                static_cast<uint8_t>(std::lround(210.0f * band + 45.0f * core_mix)),
                static_cast<uint8_t>(std::lround(255.0f * band)),
                flash);
            c.draw_hline_max(0, kW - 1, y, col);
        }
    }

    // Phase 1 (0.00..0.26): Cyan pinpoint spark + expanding horizontal anamorphic flare
    if (p < 0.26f) {
        const float k1 = smoothstep(0.00f, 0.16f, p);
        const float f1 = 1.0f - smoothstep(0.16f, 0.26f, p);
        const int half_w = static_cast<int>(std::lround(120.0f * (0.06f + 0.94f * k1)));
        const int hb = 2 + static_cast<int>(std::lround(10.0f * k1));
        for (int dy = -hb; dy <= hb; ++dy) {
            const float ady = std::fabs(static_cast<float>(dy));
            const float ratio = 1.0f - (ady / static_cast<float>(hb + 1));
            const float fall = ratio * ratio * f1;
            const int span_w = (ady <= 1.0f) ? half_w : clamp_int(static_cast<int>(std::lround(static_cast<float>(half_w) * ratio)), 6, half_w);
            c.draw_hline_max(kCx - span_w, kCx + span_w, kCy + dy, scale_rgb(0, 229, 255, fall));
            if (ady <= 1.0f) {
                const int core_w = static_cast<int>(std::lround(10.0f + 55.0f * k1));
                c.draw_hline_max(kCx - core_w, kCx + core_w, kCy + dy, scale_rgb(255, 255, 255, f1));
            }
        }
        const int sr = static_cast<int>(std::lround(3.0f + 4.0f * k1));
        const lv_color_t sc = scale_rgb(255, 255, 255, f1);
        c.draw_vline_max(kCx, kCy - sr, kCy + sr, sc);
        c.draw_hline_max(kCx - sr, kCx + sr, kCy, sc);
    }

    // Energy Launch Shockwave (0.22..0.52): light ring + horizontal launch streak into real HUD
    if (p >= 0.22f && p < 0.52f) {
        const float u = linstep(0.22f, 0.52f, p);
        const float s_opa = (1.0f - u) * (1.0f - u);
        const float shock_r = 8.0f + 124.0f * ease_out_cubic(u);
        c.draw_arc(static_cast<float>(kCx), static_cast<float>(kCy), shock_r,
                   0.0f, kPi * 2.0f, scale_rgb(180, 248, 255, s_opa), c_black(), false, 36);
        if (p >= 0.26f && p < 0.44f) {
            const float streak_f = (1.0f - linstep(0.26f, 0.44f, p)) * 0.75f;
            const int sw = static_cast<int>(std::lround(118.0f * ease_out_cubic(linstep(0.26f, 0.42f, p))));
            c.draw_hline_max(kCx - sw, kCx + sw, kCy, scale_rgb(0, 229, 255, streak_f));
        }
    }
}

uint32_t fx_hash32(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7FEB352DU;
    x ^= x >> 15;
    x *= 0x846CA68BU;
    x ^= x >> 16;
    return x;
}

void draw_soft_ellipse(Canvas &c, int cx, int cy, int rx, int ry, lv_color_t col)
{
    for (int dy = -ry; dy <= ry; ++dy) {
        const float u = 1.0f - std::fabs(static_cast<float>(dy)) / static_cast<float>(ry + 1);
        const int w = static_cast<int>(std::lround(static_cast<float>(rx) * u));
        if (w > 0) c.draw_hline_max(cx - w, cx + w, cy + dy, col);
    }
}

struct BootRgb {
    uint8_t r;
    uint8_t g;
    uint8_t b;
};

struct BootPalette {
    BootRgb pri;
    BootRgb sec;
    BootRgb hot;
};

BootPalette mode_boot_palette(hud_ui::HudMode m)
{
    switch (m) {
        case hud_ui::HudMode::Combat:     return {{255, 26, 26},  {255, 106, 0},  {255, 232, 210}};
        case hud_ui::HudMode::Flight:     return {{0, 255, 136},  {0, 210, 255},  {225, 255, 240}};
        case hud_ui::HudMode::Radar:      return {{0, 229, 255},  {30, 130, 255}, {215, 248, 255}};
        case hud_ui::HudMode::SuitCore3D: return {{0, 180, 216},  {0, 255, 136},  {235, 252, 255}};
        case hud_ui::HudMode::Stealth:    return {{255, 140, 0},  {140, 72, 0},   {255, 200, 120}};
        case hud_ui::HudMode::Mark2:      return {{184, 236, 255},{74, 156, 196}, {255, 255, 255}};
        case hud_ui::HudMode::Mark3:      return {{255, 176, 0},  {0, 229, 255},  {255, 240, 195}};
        case hud_ui::HudMode::Mark42:     return {{255, 196, 77}, {56, 217, 255}, {255, 246, 215}};
        case hud_ui::HudMode::Mark46:
        default:                          return {{0, 229, 255},  {255, 42, 42},  {220, 252, 255}};
    }
}

lv_color_t scale_pal(BootRgb c, float f)
{
    return scale_rgb(c.r, c.g, c.b, f);
}

lv_color_t mix_pal(BootRgb a, BootRgb b, float t, float f)
{
    const float ct = clamp01(t);
    return scale_rgb(
        static_cast<uint8_t>(std::lround(static_cast<float>(a.r) + (static_cast<float>(b.r) - static_cast<float>(a.r)) * ct)),
        static_cast<uint8_t>(std::lround(static_cast<float>(a.g) + (static_cast<float>(b.g) - static_cast<float>(a.g)) * ct)),
        static_cast<uint8_t>(std::lround(static_cast<float>(a.b) + (static_cast<float>(b.b) - static_cast<float>(a.b)) * ct)),
        f);
}

// J.A.R.V.I.S. Neural Iris: counter-rotating neural core + radial synapses,
// dual 6-segment iris shutters + voice equalizer, and twin optical scan sweeps.
void render_boot_jarvis(Canvas &c, float p, const BootPalette &pal)
{
    if (p < 0.44f) {
        const float core_a = smoothstep(0.00f, 0.08f, p) * (1.0f - smoothstep(0.32f, 0.44f, p));
        const float grow = ease_out_cubic(linstep(0.00f, 0.24f, p));
        if (core_a > 0.01f) {
            const lv_color_t pcol = scale_pal(pal.pri, core_a);
            const lv_color_t scol = scale_pal(pal.sec, core_a);
            const lv_color_t hcol = scale_pal(pal.hot, core_a);
            const float r0 = 4.0f + 24.0f * grow;
            const float r1 = 3.0f + 17.0f * grow;
            const float r2 = 2.0f + 9.0f * grow;
            for (int i = 0; i < 4; ++i) {
                const float a = p * 5.2f + static_cast<float>(i) * (kPi * 0.5f);
                c.draw_arc(static_cast<float>(kCx), static_cast<float>(kCy), r0, a, a + 0.95f, pcol, c_black(), false, 8);
            }
            for (int i = 0; i < 3; ++i) {
                const float a = -p * 6.8f + static_cast<float>(i) * (kPi * 2.0f / 3.0f);
                c.draw_arc(static_cast<float>(kCx), static_cast<float>(kCy), r1, a, a + 1.15f, scol, c_black(), false, 8);
            }
            for (int i = 0; i < 2; ++i) {
                const float a = p * 9.0f + static_cast<float>(i) * kPi;
                c.draw_arc(static_cast<float>(kCx), static_cast<float>(kCy), r2, a, a + 1.4f, hcol, c_black(), false, 8);
            }
            const uint32_t tick = static_cast<uint32_t>(p * 24.0f);
            for (int i = 0; i < 12; ++i) {
                const uint32_t hsh = fx_hash32(static_cast<uint32_t>(i) * 0x9E3779B9U + tick);
                const float sa = (static_cast<float>(i) * kPi * 2.0f) / 12.0f + p * 0.8f;
                const float len = (8.0f + static_cast<float>(hsh % 21U)) * grow;
                const int sx = kCx + static_cast<int>(std::lround(std::cos(sa) * 4.0f));
                const int sy = kCy + static_cast<int>(std::lround(std::sin(sa) * 4.0f));
                const int ex = kCx + static_cast<int>(std::lround(std::cos(sa) * len));
                const int ey = kCy + static_cast<int>(std::lround(std::sin(sa) * len));
                c.draw_line(sx, sy, ex, ey, (hsh & 1U) ? pcol : scol);
                if ((hsh & 3U) == 0U) c.fill_rect(ex - 1, ey - 1, 2, 2, hcol);
            }
        }
    }

    if (p >= 0.14f && p < 0.58f) {
        const float iris_u = linstep(0.14f, 0.58f, p);
        const float iris_a = smoothstep(0.14f, 0.22f, p) * (1.0f - smoothstep(0.44f, 0.58f, p));
        if (iris_a > 0.01f) {
            const float iris_r = 3.0f + 19.0f * ease_out_cubic(linstep(0.14f, 0.40f, p));
            const float iris_rot = (1.0f - iris_u) * 2.4f;
            const lv_color_t ic = scale_pal(pal.sec, iris_a * 0.85f);
            const lv_color_t ig = scale_pal(pal.pri, iris_a * 0.90f);
            const lv_color_t ih = scale_pal(pal.hot, iris_a);
            for (int side = -1; side <= 1; side += 2) {
                const int ix = kCx + side * 38;
                for (int k = 0; k < 6; ++k) {
                    const float a = iris_rot * static_cast<float>(side) + (static_cast<float>(k) * kPi) / 3.0f;
                    c.draw_arc(static_cast<float>(ix), static_cast<float>(kCy), iris_r,
                               a, a + 0.68f, (k & 1) ? ig : ic, c_black(), false, 5);
                }
                c.fill_rect(ix - 1, kCy - 1, 2, 2, ih);
            }

            const float env = smoothstep(0.16f, 0.24f, p) * (1.0f - smoothstep(0.46f, 0.56f, p));
            const lv_color_t eq_body = scale_pal(pal.pri, env * 0.90f);
            const lv_color_t eq_cap  = scale_pal(pal.sec, env);
            for (int idx = 0; idx < 7; ++idx) {
                const int dx = (idx - 3) * 6;
                const float w = 1.0f - std::fabs(static_cast<float>(dx)) / 24.0f;
                const float osc = 5.0f + 9.0f * std::fabs(std::sin(p * 34.0f + static_cast<float>(idx) * 0.9f));
                const int bh = 2 + static_cast<int>(std::lround(w * osc * env));
                c.fill_rect(kCx + dx - 1, kCy - bh, 3, bh * 2, eq_body);
                c.fill_rect(kCx + dx - 1, kCy - bh, 3, 1, eq_cap);
                c.fill_rect(kCx + dx - 1, kCy + bh - 1, 3, 1, eq_cap);
            }
        }
    }

    if (p >= 0.32f && p < 0.76f) {
        const float su = ease_out_cubic(linstep(0.32f, 0.68f, p));
        const float sa = smoothstep(0.32f, 0.38f, p) * (1.0f - smoothstep(0.60f, 0.76f, p));
        if (sa > 0.01f) {
            const int sx_l = clamp_int(kCx - static_cast<int>(std::lround(118.0f * su)), 0, kW - 1);
            const int sx_r = clamp_int(kCx + static_cast<int>(std::lround(118.0f * su)), 0, kW - 1);
            const lv_color_t sc = scale_pal(pal.sec, sa * 0.85f);
            const lv_color_t sg = scale_pal(pal.pri, sa);
            c.draw_vline_max(sx_l, 18, 116, sc);
            c.draw_vline_max(sx_r, 18, 116, sc);
            c.draw_hline_max(sx_l, clamp_int(sx_l + 14, 0, kW - 1), kCy - 26, sg);
            c.draw_hline_max(sx_l, clamp_int(sx_l + 14, 0, kW - 1), kCy + 26, sg);
            c.draw_hline_max(clamp_int(sx_r - 14, 0, kW - 1), sx_r, kCy - 26, sg);
            c.draw_hline_max(clamp_int(sx_r - 14, 0, kW - 1), sx_r, kCy + 26, sg);
            c.draw_text(kCx, kCy + 34, "J.A.R.V.I.S. // ONLINE", sg, TextAlign::Center);
        }
    }
}

// Arc Reactor Overdrive: palladium triangular core charge-up, 6-branch
// high-voltage lightning discharge, dual hex EMP shockwave & power-bus rails.
void render_boot_surge(Canvas &c, float p, const BootPalette &pal)
{
    if (p < 0.37f) {
        const float cu = linstep(0.00f, 0.34f, p);
        const float ca = smoothstep(0.02f, 0.12f, p) * (1.0f - smoothstep(0.34f, 0.37f, p));
        if (ca > 0.01f) {
            const float tri_r = 46.0f - 30.0f * ease_out_cubic(cu);
            const lv_color_t tcol = scale_pal(pal.pri, ca);
            const lv_color_t icol = scale_pal(pal.hot, ca);
            int vx[3], vy[3], ix[3], iy[3];
            for (int i = 0; i < 3; ++i) {
                const float a = (kPi * 2.0f * static_cast<float>(i)) / 3.0f + kPi * 0.5f;
                vx[i] = kCx + static_cast<int>(std::lround(std::cos(a) * tri_r));
                vy[i] = kCy + static_cast<int>(std::lround(std::sin(a) * tri_r));
                ix[i] = kCx + static_cast<int>(std::lround(std::cos(a) * (tri_r * 0.62f)));
                iy[i] = kCy + static_cast<int>(std::lround(std::sin(a) * (tri_r * 0.62f)));
            }
            for (int i = 0; i < 3; ++i) {
                const int n = (i + 1) % 3;
                c.draw_line(vx[i], vy[i], vx[n], vy[n], tcol);
                c.draw_line(ix[i], iy[i], ix[n], iy[n], icol);
            }
            const uint32_t tick = static_cast<uint32_t>(p * 42.0f);
            for (int i = 0; i < 6; ++i) {
                const uint32_t hsh = fx_hash32(static_cast<uint32_t>(i) * 0x45D9F3BU + tick);
                if ((hsh % 5U) == 0U) continue;
                const float fa = (kPi * static_cast<float>(i)) / 3.0f;
                const float r_in = tri_r + 2.0f;
                const float r_out = 128.0f - 62.0f * cu;
                const lv_color_t fc = (hsh & 1U) ? scale_pal(pal.pri, ca * 0.85f)
                                                 : scale_pal(pal.sec, ca * 0.85f);
                c.draw_line(kCx + static_cast<int>(std::lround(std::cos(fa) * r_out)),
                            kCy + static_cast<int>(std::lround(std::sin(fa) * r_out)),
                            kCx + static_cast<int>(std::lround(std::cos(fa) * r_in)),
                            kCy + static_cast<int>(std::lround(std::sin(fa) * r_in)),
                            fc);
            }
        }
    }

    if (p >= 0.33f && p < 0.64f) {
        if (p < 0.45f) {
            const float fa = (p < 0.37f) ? smoothstep(0.33f, 0.37f, p) : (1.0f - smoothstep(0.37f, 0.45f, p));
            draw_soft_ellipse(c, kCx, kCy, 22, 14, scale_pal(pal.pri, fa * 0.65f));
            draw_soft_ellipse(c, kCx, kCy, 11, 7, scale_pal(pal.hot, fa));
        }

        if (p < 0.56f) {
            const float ba = 1.0f - smoothstep(0.38f, 0.56f, p);
            const float reach = 115.0f * ease_out_cubic(linstep(0.33f, 0.46f, p));
            const uint32_t step_id = static_cast<uint32_t>(p * 36.0f);
            const lv_color_t b_pri  = scale_pal(pal.pri, ba * 0.85f);
            const lv_color_t b_sec  = scale_pal(pal.sec, ba * 0.78f);
            const lv_color_t b_core = scale_pal(pal.hot, ba);
            for (int i = 0; i < 6; ++i) {
                const float base_a = (kPi * static_cast<float>(i)) / 3.0f + 0.25f;
                const float pa = base_a + kPi * 0.5f;
                int px = kCx + static_cast<int>(std::lround(std::cos(base_a) * 6.0f));
                int py = kCy + static_cast<int>(std::lround(std::sin(base_a) * 6.0f));
                for (int s = 1; s <= 3; ++s) {
                    const uint32_t hsh = fx_hash32(step_id * 131U + static_cast<uint32_t>(i * 7 + s));
                    const float dist = 6.0f + (reach - 6.0f) * (static_cast<float>(s) / 3.0f);
                    const float j = (static_cast<float>(static_cast<int>(hsh % 13U) - 6));
                    const int nx = kCx + static_cast<int>(std::lround(std::cos(base_a) * dist + std::cos(pa) * j));
                    const int ny = kCy + static_cast<int>(std::lround(std::sin(base_a) * dist + std::sin(pa) * j));
                    c.draw_line(px + 1, py, nx + 1, ny, (i & 1) ? b_sec : b_pri);
                    c.draw_line(px, py, nx, ny, b_core);
                    px = nx;
                    py = ny;
                }
            }
        }

        const float eu = linstep(0.34f, 0.64f, p);
        const float ea = (1.0f - eu) * (1.0f - eu);
        if (ea > 0.01f) {
            const float r1 = 10.0f + 122.0f * ease_out_cubic(eu);
            const float r2 = 6.0f + 102.0f * ease_out_cubic(eu);
            c.draw_hex(static_cast<float>(kCx), static_cast<float>(kCy), r1, r1 * 0.65f, 0.0f,
                       scale_pal(pal.pri, ea), c_black(), false, false);
            c.draw_hex(static_cast<float>(kCx), static_cast<float>(kCy), r2, r2 * 0.65f, kPi / 6.0f,
                       scale_pal(pal.sec, ea * 0.85f), c_black(), false, false);
        }
    }

    if (p >= 0.36f && p < 0.72f) {
        const float ru = ease_out_cubic(linstep(0.36f, 0.52f, p));
        const float ra = smoothstep(0.36f, 0.40f, p) * (1.0f - smoothstep(0.56f, 0.72f, p));
        const float cool = smoothstep(0.38f, 0.64f, p);
        const int rh = static_cast<int>(std::lround(64.0f * ru));
        if (rh > 0 && ra > 0.01f) {
            const lv_color_t rc = mix_pal(pal.sec, pal.pri, cool, ra);
            c.fill_rect(2, kCy - rh, 3, rh * 2, rc);
            c.fill_rect(kW - 5, kCy - rh, 3, rh * 2, rc);
        }
    }
}

// Nano weave: 44 deterministic mode-colored particles spiral inward into a lattice.
void render_boot_nano(Canvas &c, float p, const BootPalette &pal)
{
    if (p < 0.02f || p >= 0.84f) return;
    const float converge = ease_out_cubic(clamp01(p / 0.72f));
    const float fade = (1.0f - smoothstep(0.58f, 0.84f, p)) * smoothstep(0.02f, 0.08f, p);
    const lv_color_t pcol = scale_pal(pal.pri, fade);
    const lv_color_t scol = scale_pal(pal.sec, fade);
    for (int i = 0; i < 44; ++i) {
        const uint32_t hsh = fx_hash32(static_cast<uint32_t>(i) * 2654435761U + 0x9E3779B9U);
        const float a0 = (static_cast<float>(hsh & 1023U) / 1024.0f) * kPi * 2.0f;
        const float r0 = 34.0f + (static_cast<float>((hsh >> 10) & 255U) / 255.0f) * 108.0f;
        const float spin = a0 + (1.0f - converge) * 2.6f;
        const float rr = r0 * (1.0f - converge) + 5.0f;
        const int x = kCx + static_cast<int>(std::lround(std::cos(spin) * rr));
        const int y = kCy + static_cast<int>(std::lround(std::sin(spin) * rr));
        c.fill_rect(x, y, 1, 1, ((hsh >> 20) & 1U) ? scol : pcol);
    }
    if (p < 0.62f) {
        const float a = (1.0f - smoothstep(0.40f, 0.62f, p)) * 0.75f;
        const int len = 16 + static_cast<int>(std::lround(100.0f * converge));
        c.draw_line(kCx - len, kCy - 2, kCx + len, kCy - 2, scale_pal(pal.pri, a));
        c.draw_line(kCx - len, kCy + 2, kCx + len, kCy + 2, scale_pal(pal.sec, a * 0.85f));
        c.draw_line(kCx - len / 2, kCy - 18, kCx - len / 2, kCy + 18, scale_pal(pal.pri, a * 0.5f));
        c.draw_line(kCx + len / 2, kCy - 18, kCx + len / 2, kCy + 18, scale_pal(pal.sec, a * 0.5f));
    }
}

// Mark 42 Modular Lock-On: corner laser sweeps, anamorphic flare,
// 6 staggered modular armor brackets snapping into the miniature holographic core,
// and an expanding calibration ring.
void render_boot_mark42(Canvas &c, float p, const BootPalette &pal)
{
    if (p < 0.38f) {
        const float lu = ease_out_cubic(linstep(0.00f, 0.24f, p));
        const float la = smoothstep(0.00f, 0.05f, p) * (1.0f - smoothstep(0.24f, 0.38f, p));
        if (la > 0.01f) {
            const int sx[4] = {0, kW - 1, 0, kW - 1};
            const int sy[4] = {0, 0, kH - 1, kH - 1};
            const lv_color_t p_beam = scale_pal(pal.pri, la * 0.85f);
            const lv_color_t s_beam = scale_pal(pal.sec, la * 0.78f);
            const lv_color_t w_tip  = scale_pal(pal.hot, la);
            for (int i = 0; i < 4; ++i) {
                const int ex = sx[i] + static_cast<int>(std::lround(static_cast<float>(kCx - sx[i]) * lu));
                const int ey = sy[i] + static_cast<int>(std::lround(static_cast<float>(kCy - sy[i]) * lu));
                const int tx = sx[i] + static_cast<int>(std::lround(static_cast<float>(kCx - sx[i]) * (lu * 0.45f)));
                const int ty = sy[i] + static_cast<int>(std::lround(static_cast<float>(kCy - sy[i]) * (lu * 0.45f)));
                c.draw_line(tx, ty, ex, ey, (i & 1) ? s_beam : p_beam);
                c.fill_rect(ex - 1, ey - 1, 2, 2, w_tip);
            }
        }
        if (p >= 0.16f) {
            const float fu = smoothstep(0.16f, 0.24f, p) * (1.0f - smoothstep(0.26f, 0.38f, p));
            const int fw = static_cast<int>(std::lround(118.0f * ease_out_cubic(linstep(0.16f, 0.28f, p))));
            for (int dy = -4; dy <= 4; ++dy) {
                const float fall = (1.0f - std::fabs(static_cast<float>(dy)) / 5.0f) * fu;
                c.draw_hline_max(kCx - fw, kCx + fw, kCy + dy, scale_pal(pal.pri, fall * 0.85f));
                if (std::abs(dy) <= 1) {
                    const int cw = fw / 2;
                    c.draw_hline_max(kCx - cw, kCx + cw, kCy + dy, scale_pal(pal.hot, fu));
                }
            }
        }
    }

    if (p >= 0.10f && p < 0.62f) {
        const float core_a = smoothstep(0.14f, 0.24f, p) * (1.0f - smoothstep(0.46f, 0.60f, p));
        if (core_a > 0.01f) {
            c.draw_hex(static_cast<float>(kCx), static_cast<float>(kCy), 11.0f, 13.0f, 0.0f,
                       scale_pal(pal.pri, core_a * 0.85f), c_black(), false, false);
            c.draw_line(kCx - 6, kCy - 2, kCx - 2, kCy - 2, scale_pal(pal.sec, core_a));
            c.draw_line(kCx + 2, kCy - 2, kCx + 6, kCy - 2, scale_pal(pal.sec, core_a));
        }

        const int tx_off[6] = {-20, 20, -24, 24, -14, 14};
        const int ty_off[6] = {-14, -14, 2, 2, 16, 16};
        const int sx_dir[6] = {1, -1, 1, -1, 1, -1};
        const int sy_dir[6] = {1, 1, 0, 0, -1, -1};
        for (int i = 0; i < 6; ++i) {
            const float st = 0.10f + static_cast<float>(i) * 0.035f;
            const float u = linstep(st, st + 0.24f, p);
            if (u <= 0.01f) continue;
            const float fly = 1.0f - ease_out_cubic(u);
            const float lock_flash = (u > 0.82f) ? (1.0f - linstep(0.82f, 1.0f, u)) : 0.0f;
            const float pa = smoothstep(st, st + 0.05f, p) * (1.0f - smoothstep(0.48f, 0.62f, p));
            if (pa <= 0.01f) continue;
            const int px = kCx + tx_off[i] + static_cast<int>(std::lround(-static_cast<float>(sx_dir[i]) * 78.0f * fly));
            const int py = kCy + ty_off[i] + static_cast<int>(std::lround(-static_cast<float>(sy_dir[i]) * 44.0f * fly));
            const lv_color_t col = (lock_flash > 0.1f)
                ? scale_pal(pal.hot, pa)
                : ((i & 1) ? scale_pal(pal.sec, pa) : scale_pal(pal.pri, pa));
            const int dx = (tx_off[i] < 0) ? 1 : -1;
            const int dy = (ty_off[i] <= 0) ? 1 : -1;
            c.draw_line(px, py, px + dx * 7, py, col);
            c.draw_line(px, py, px, py + dy * 5, col);
        }
    }

    if (p >= 0.40f && p < 0.78f) {
        const float ru = linstep(0.40f, 0.78f, p);
        const float ra = smoothstep(0.40f, 0.46f, p) * (1.0f - smoothstep(0.64f, 0.78f, p));
        if (ra > 0.01f) {
            const float rr = 16.0f + 36.0f * ease_out_cubic(ru);
            const lv_color_t rg = scale_pal(pal.pri, ra);
            const lv_color_t rc = scale_pal(pal.sec, ra);
            for (int i = 0; i < 6; ++i) {
                const float a = ru * 0.9f + (static_cast<float>(i) * kPi) / 3.0f;
                c.draw_arc(static_cast<float>(kCx), static_cast<float>(kCy), rr,
                           a, a + 0.55f, (i & 1) ? rc : rg, c_black(), false, 6);
            }
            c.draw_text(kCx, kCy + 34, "MK42 // LOCK", rg, TextAlign::Center);
        }
    }
}

void render_boot_energy(Canvas &c, float p)
{
    const BootPalette pal = mode_boot_palette(g_settings.mode);
    switch (g_settings.boot_style) {
        case hud_ui::BootStyle::JarvisWake: render_boot_jarvis(c, p, pal); return;
        case hud_ui::BootStyle::PowerSurge: render_boot_surge(c, p, pal); return;
        case hud_ui::BootStyle::NanoWeave:  render_boot_nano(c, p, pal); return;
        case hud_ui::BootStyle::Mark42:     render_boot_mark42(c, p, pal); return;
        default: render_boot_energy_mark7(c, p); return;
    }
}

void render_ota_overlay(Canvas &c, uint8_t pct)
{
    if (pct > 100) pct = 100;
    c.fill_rect(34, 42, 172, 50, c_black(), 230);
    c.draw_rect(34, 42, 172, 50, c_mint());
    c.draw_text(kCx, 48, "FIRMWARE UPLINK", c_mint(), TextAlign::Center);
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%u%%", static_cast<unsigned>(pct));
    c.draw_text(kCx, 58, buf, c_white(), TextAlign::Center);
    c.draw_rect(48, 69, 144, 8, c_blue());
    const int fill_w = (140 * pct) / 100;
    if (fill_w > 0) c.fill_rect(50, 71, fill_w, 4, c_mint());
    c.draw_text(kCx, 82, "DO NOT POWER OFF", c_amber(), TextAlign::Center);
}

// WP13: reticle gesture feedback. The arc is the recognised fraction of a
// nod/shake/tilt; the completion ring expands 26 -> 34 px and fades in 150 ms.
// It is drawn before the alert box so a message always stays readable.
void render_gesture_overlay(Canvas &c)
{
    if (!g_settings.gestures) return;
    if (g_gesture_out.visual == hud_gesture::Action::None) return;

    const lv_color_t tone = lv_color_hex(hud_gesture::action_rgb(g_gesture_out.visual));
    if (g_gesture_out.ring >= 0.0f) {
        const float rp = clamp01(g_gesture_out.ring);
        const float rr = static_cast<float>(hud_gesture::kArcR) +
                         static_cast<float>(hud_gesture::kRingR - hud_gesture::kArcR) * rp;
        const uint8_t opa = static_cast<uint8_t>(255.0f - 160.0f * rp);
        c.draw_arc(static_cast<float>(kCx), static_cast<float>(kCy), rr,
                   0.0f, 2.0f * kPi, dim_col(tone, opa), c_black(), false, 28);
    } else if (g_gesture_out.progress > 0.0f) {
        const float start = -kPi * 0.5f;
        const float end = start + 2.0f * kPi * clamp01(g_gesture_out.progress);
        c.draw_arc(static_cast<float>(kCx), static_cast<float>(kCy),
                   static_cast<float>(hud_gesture::kArcR), start, end,
                   tone, c_black(), false, 24);
    }

    c.draw_text(kCx, kCy - 33, hud_gesture::label(g_gesture_out.visual), tone,
                TextAlign::Center);
}

void render_overlays(Canvas &c, const hud_ui::HudInput &in)
{
    if (timer_active(in.now_ms, g_lock_until_ms)) {
        const int scan_y = 28 + static_cast<int>((in.now_ms / 16U) % 78U);
        c.draw_hline(72, 168, scan_y, c_crimson());
        c.fill_rect(152, 24, 82, 28, c_black(), 210);
        c.draw_rect(152, 24, 82, 28, c_red());
        const int delta = in.distance_mm - g_locked_dist_mm;
        char b1[20], b2[20];
        std::snprintf(b1, sizeof(b1), "REF: %d MM", g_locked_dist_mm);
        std::snprintf(b2, sizeof(b2), "DEL: %+d MM", delta);
        c.draw_text(156, 28, "RNG.LOCK // ACTV", c_red());
        c.draw_text(156, 36, b1, c_white());
        c.draw_text(156, 44, b2, c_cyan());
    }

    if (in.now_ms >= g_banner_start_ms && timer_active(in.now_ms, g_banner_until_ms)) {
        c.fill_rect(72, 2, 96, 12, c_black(), 220);
        c.draw_rect(72, 2, 96, 12, c_cyan());
        c.draw_text(kCx, 5, mode_short_name(g_settings.mode), c_white(), TextAlign::Center);
    }

    render_gesture_overlay(c);

    const hud_alert::Alert *alert = hud_alert::top(g_alerts);
    if (alert) {
        const int full_w = hud_alert::kFullW;
        const int grow_w = hud_alert::grow_width(alert->start_ms, in.now_ms);
        const int bx = kCx - grow_w / 2;
        const lv_color_t tone = lv_color_hex(hud_alert::level_rgb(alert->level));
        c.fill_rect(bx, hud_alert::kBoxY, grow_w, hud_alert::kBoxH, c_black(), 228);
        c.draw_rect(bx, hud_alert::kBoxY, grow_w, hud_alert::kBoxH, tone);

        if (grow_w >= full_w) {
            c.draw_text(kCx, 109, hud_alert::header(alert->level), tone,
                        TextAlign::Center);
            const int typed = hud_alert::typed_chars(alert->start_ms, in.now_ms,
                                                      static_cast<int>(std::strlen(alert->text)));
            if (typed > 0) {
                char shown[hud_alert::kTextLen];
                std::strncpy(shown, alert->text, static_cast<size_t>(typed));
                shown[typed] = '\0';
                c.draw_text(kCx, 116, shown, c_white(), TextAlign::Center);
            }
            if (g_alerts.count > 1U) {
                char more[8];
                std::snprintf(more, sizeof(more), "+%u",
                              static_cast<unsigned>(g_alerts.count - 1U));
                c.draw_text(bx + full_w - 5, 109, more, tone, TextAlign::Right);
            }
        }

        if (hud_alert::warning_border(g_alerts, in.now_ms)) {
            c.draw_rect(0, 0, kW, kH, c_red());
        }
    }

    if (timer_active(in.now_ms, g_glitch_until_ms)) {
        c.apply_glitch(in.now_ms);
        char imp[28];
        std::snprintf(imp, sizeof(imp), "IMPACT %.1fG // STABILIZING", in.g_force);
        c.draw_text(kCx, 18, imp, c_amber(), TextAlign::Center);
    }
}

void sync_parallax_config()
{
    hud_parallax::Config cfg;
    cfg.max_offset_x = static_cast<float>(g_settings.max_offset_x);
    cfg.max_offset_y = static_cast<float>(g_settings.max_offset_y);
    cfg.return_response_ms = static_cast<float>(g_settings.return_ms);
    cfg.damping = static_cast<float>(g_settings.damping_x100) * 0.01f;
    g_parallax.set_config(cfg);
}

} // namespace

namespace hud_ui {

void init()
{
    g_parallax.reset();
    sync_parallax_config();
    reset_proximity_state();
    hud_alert::reset(g_alerts);
    hud_alert::reset_monitors(g_alert_mon);
    hud_gesture::reset(g_gesture);
    g_frame_window.reset();
    g_last_now_ms = 0;
    g_clock_valid = false;
    g_clock_hour = 0;
    g_ota_busy = false;
    g_tof_ro = hud_readout::Readout{};
    g_g_ro = hud_readout::Readout{};
    g_hdg_ro = hud_readout::Readout{};
    g_glitch_until_ms = 0;
    g_lock_until_ms = 0;
    g_was_faceplate_open = false;
    g_open_start_ms = 0;
    g_open_preview_active = false;
    g_open_preview_start_ms = 0;
    g_last_open_p = 0.0f;
    g_tof_hist_head = 0;
    g_tof_hist_slot = -1;
    std::memset(g_tof_hist, 0, sizeof(g_tof_hist));
    std::memset(g_osc_x, 0, sizeof(g_osc_x));
    std::memset(g_osc_y, 0, sizeof(g_osc_y));
    std::memset(g_osc_z, 0, sizeof(g_osc_z));
    g_gesture_out = hud_gesture::Output{};
    g_gesture_out.ring = -1.0f;
    g_gesture_mode_dir = 0;
    g_switch_active = false;
    g_restart_snapshot = false;
    g_mark3_rot_rad = 0.0f;
    g_mark42_rot_rad = 0.0f;
    g_displayed_mode = g_settings.mode;
    g_prev_mode = g_settings.mode;
    g_banner_start_ms = 0;
    g_banner_until_ms = 0;

    lv_obj_t *scr = lv_scr_act();
    lv_obj_remove_style_all(scr);
    lv_obj_set_style_bg_color(scr, lv_color_black(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, LV_PART_MAIN);

    g_canvas_obj = lv_canvas_create(scr);
    lv_obj_remove_style_all(g_canvas_obj);
    lv_obj_clear_flag(g_canvas_obj, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_canvas_set_buffer(g_canvas_obj, g_canvas_buf, kW, kH, LV_IMG_CF_TRUE_COLOR);
    lv_obj_set_pos(g_canvas_obj, 0, 0);

    Canvas c(g_canvas_buf);
    c.clear(c_black());
    g_boot_until_ms = kBootDurationMs;
}

void set_settings(const HudSettings &s)
{
    const bool mode_changed = (s.mode != g_settings.mode);
    // The frame on screen was shifted by the previous optical offset.
    const int shown_dx = g_settings.center_dx;
    const int shown_dy = g_settings.center_dy;
    g_settings = s;
    g_settings.backlight = static_cast<uint8_t>(clamp_int(s.backlight, 25, 255));
    g_settings.max_offset_x = static_cast<uint8_t>(clamp_int(s.max_offset_x, 10, 60));
    g_settings.max_offset_y = static_cast<uint8_t>(clamp_int(s.max_offset_y, 6, 30));
    g_settings.return_ms = static_cast<uint16_t>(clamp_int(s.return_ms, 120, 700));
    g_settings.damping_x100 = static_cast<uint8_t>(clamp_int(s.damping_x100, 60, 150));
    g_settings.center_dx = static_cast<int8_t>(clamp_int(s.center_dx, -20, 20));
    g_settings.center_dy = static_cast<int8_t>(clamp_int(s.center_dy, -12, 12));
    if (static_cast<uint8_t>(g_settings.mode) >= static_cast<uint8_t>(HudMode::Count)) {
        g_settings.mode = HudMode::Mark46;
    }
    if (static_cast<uint8_t>(g_settings.damage_style) >= static_cast<uint8_t>(DamageStyle::Count)) {
        g_settings.damage_style = DamageStyle::Structural;
    }
    if (!hud_ui::profile_valid(static_cast<uint8_t>(g_settings.profile))) {
        g_settings.profile = LegibilityProfile::Standard;
    }
    sync_parallax_config();
    if (mode_changed) {
        const bool busy = g_ota_busy || timer_active(g_last_now_ms, g_boot_until_ms) ||
                          g_last_open_p > 0.0f || g_was_faceplate_open || g_open_preview_active;
        if (busy) {
            // Boot, fly-out and OTA keep their own timing; no transition on top.
            g_switch_active = false;
            g_restart_snapshot = false;
            g_displayed_mode = g_settings.mode;
            g_banner_start_ms = 0;
            g_banner_until_ms = g_last_now_ms + kBannerDurationMs;
        } else {
            const bool resuming = g_switch_active &&
                (g_last_now_ms - g_switch_start_ms) < kSwitchTotalMs;
            g_restart_snapshot = false;
            if (resuming && ensure_switch_buffer()) {
                // Keep the exact frame on screen so a second request mid-switch
                // whips out from the live frame rather than snapping back.
                std::memcpy(g_switch_buf, g_canvas_buf, sizeof(g_canvas_buf));
                // Undo the optical shift: update() shifts the finished frame
                // again, so a shifted snapshot would jump by the offset.
                if (shown_dx != 0 || shown_dy != 0) {
                    Canvas(g_switch_buf).shift(-shown_dx, -shown_dy);
                }
                g_restart_snapshot = true;
            }
            g_prev_mode = g_displayed_mode;
            g_switch_start_ms = g_last_now_ms;
            g_switch_active = true;
            // The banner belongs to the new face, not the old one.
            g_banner_start_ms = g_last_now_ms + kSwitchBannerMs;
            g_banner_until_ms = g_banner_start_ms + kBannerDurationMs;
        }
    }
}

HudSettings settings()
{
    return g_settings;
}

// Optical alignment test pattern: 1 px border, centre crosshair, circles at
// r = 20 / 40 / 60, edge ticks every 10 px (longer every 50 px) and the live
// correction readout. Intended for the beam splitter.
void render_calibration_grid(Canvas &c)
{
    c.draw_rect(0, 0, kW, kH, c_mint());
    c.draw_vline(kW / 2, 0, kH - 1, c_cyan());
    c.draw_hline(0, kW - 1, kH / 2, c_cyan());
    c.draw_arc(120.0f, 67.0f, 20.0f, 0.0f, 2.0f * kPi, c_cyan_d(), c_cyan_d(), false, 32);
    c.draw_arc(120.0f, 67.0f, 40.0f, 0.0f, 2.0f * kPi, c_cyan_d(), c_cyan_d(), false, 44);
    c.draw_arc(120.0f, 67.0f, 60.0f, 0.0f, 2.0f * kPi, c_cyan_d(), c_cyan_d(), false, 56);
    for (int x = 0; x < kW; x += 10) {
        const int len = (x % 50 == 0) ? 6 : 3;
        c.draw_vline(x, 0, len - 1, c_mint());
        c.draw_vline(x, kH - len, kH - 1, c_mint());
    }
    for (int y = 0; y < kH; y += 10) {
        const int len = (y % 50 == 0) ? 6 : 3;
        c.draw_hline(0, len - 1, y, c_mint());
        c.draw_hline(kW - len, kW - 1, y, c_mint());
    }
    char buf[24];
    std::snprintf(buf, sizeof(buf), "CAL DX %+d DY %+d", static_cast<int>(g_settings.center_dx),
                  static_cast<int>(g_settings.center_dy));
    // Black band keeps the readout legible over the ticks and the outer circle.
    c.fill_rect(76, 2, 88, 9, c_black());
    c.draw_text(120, 3, buf, c_white(), TextAlign::Center);
}

void trigger_boot()
{
    g_open_preview_active = false;
    g_last_open_p = 0.0f;
    g_boot_until_ms = g_last_now_ms + kBootDurationMs;
}

void trigger_open_fx()
{
    g_boot_until_ms = 0;
    g_open_preview_active = true;
    g_open_preview_start_ms = g_last_now_ms;
}

void trigger_glitch()
{
    g_glitch_until_ms = g_last_now_ms + kGlitchDurationMs;
}

void trigger_range_lock(int reference_mm)
{
    g_locked_dist_mm = clamp_int(reference_mm, 0, kTofMaxMm);
    g_lock_until_ms = g_last_now_ms + kLockDurationMs;
}

void push_alert(const char *message)
{
    hud_alert::push(g_alerts, message, AlertLevel::Info, g_last_now_ms);
}

void push_alert_level(const char *message, AlertLevel level)
{
    hud_alert::push(g_alerts, message, level, g_last_now_ms);
}

void ack_alerts()
{
    hud_alert::ack(g_alerts);
}

bool take_gesture_mode_request(int8_t &dir)
{
    if (g_gesture_mode_dir == 0) return false;
    dir = g_gesture_mode_dir;
    g_gesture_mode_dir = 0;
    return true;
}

int alert_level()
{
    return hud_alert::master_level(g_alerts);
}

bool mode_transition_active()
{
    return g_switch_active;
}

void set_switch_perf_enabled(bool on)
{
    g_switch_perf_enabled = on;
    if (!on) g_switch_perf_ready = false;
}

bool take_switch_perf(SwitchPerfSample &out)
{
    if (!g_switch_perf_ready) return false;
    out = g_switch_perf_sample;
    g_switch_perf_ready = false;
    return true;
}

void set_switch_worker_enabled(bool on)
{
    g_switch_worker_enabled = on;
}

bool switch_worker_enabled()
{
    return g_switch_worker_enabled;
}

bool proximity_active()
{
    return g_prox_active;
}

void reset_proximity_state()
{
    g_prox_active = false;
    g_prox_phase = 0.0f;
    g_tof_hist_head = 0;
    g_tof_hist_slot = -1;
    for (int i = 0; i < kTofHistSamples; ++i) g_tof_hist[i] = -1;
}

uint8_t effective_backlight()
{
    uint8_t bl = g_settings.backlight;
    if (g_settings.mode == HudMode::Stealth && bl > 90) bl = 90;
    const LegibilityProfile profile = resolve_profile(g_settings.profile, g_clock_valid,
                                                       g_clock_hour);
    bl = profile_backlight(bl, profile);
    const auto profile_final = [profile](uint8_t value) {
        return profile_backlight(value, profile);
    };
    if (g_last_open_p > 0.75f) {
        if (g_last_open_p >= 1.0f) return 0;
        const float fade = 1.0f - (g_last_open_p - 0.75f) / 0.25f;
        return static_cast<uint8_t>(static_cast<float>(bl) * (fade > 0.0f ? fade : 0.0f));
    }
    if (timer_active(g_last_now_ms, g_boot_until_ms)) {
        const float rem = static_cast<float>(g_boot_until_ms - g_last_now_ms);
        const float frac = clamp01(1.0f - (rem / static_cast<float>(kBootDurationMs)));
        if (frac < 0.16f) {
            return profile_final(static_cast<uint8_t>(std::lround(
                static_cast<float>(bl) * (0.35f + 0.55f * (frac / 0.16f)))));
        }
        if (frac < 0.34f) {
            const float boost = (frac < 0.22f) ? smoothstep(0.16f, 0.22f, frac) : (1.0f - smoothstep(0.22f, 0.34f, frac));
            return profile_final(static_cast<uint8_t>(std::lround(
                static_cast<float>(bl) + (255.0f - static_cast<float>(bl)) * boost)));
        }
    }
    if (g_settings.battle_damage) {
        bl = profile_final(static_cast<uint8_t>((static_cast<uint16_t>(bl) *
             dmg_backlight_scale(g_last_now_ms, static_cast<uint8_t>(g_settings.damage_style))) / 255U));
    }
    return bl;
}

void update(const HudInput &raw_in)
{
    if (!g_canvas_obj) return;

    HudInput in = raw_in;
    in.distance_mm = clamp_int(in.distance_mm, 0, kTofMaxMm);
    g_ota_busy = in.ota_busy;
    g_clock_valid = in.clock_valid;
    g_clock_hour = in.clock_hour;

    const uint32_t elapsed_ms = in.now_ms - g_last_now_ms;
    const uint32_t dt_ms = (g_last_now_ms != 0U && elapsed_ms < 0x80000000U) ? elapsed_ms : 25U;
    float dt_sec = static_cast<float>(dt_ms) * 0.001f;
    if (dt_sec < 0.004f) dt_sec = 0.025f;
    if (dt_sec > 0.1f) dt_sec = 0.1f;
    g_last_now_ms = in.now_ms;

    // WP14: one real sample per HUD render. main.cpp measures the previous
    // update + LVGL flush; the first frame is invalid and shows N/A.
    g_frame_window.push(in.frame_ms, in.frame_time_valid);

    // WP12: one edge-triggered monitor pass feeds the shared alert queue. The
    // queue is expired before drawing so a timed Info/Caution never keeps a
    // stale Master Caution alive.
    hud_alert::monitor(g_alerts, g_alert_mon, in, in.now_ms);
    hud_alert::expire(g_alerts, in.now_ms);

    // Faceplate opening fly-out state & one-shot preview (resolved before
    // gestures so lifting/opening the faceplate, boot or OTA cannot fire a command).
    const bool open_now = (in.manual_open || (g_settings.auto_sleep && in.faceplate_open)) && !in.ota_busy;
    if (!g_was_faceplate_open && open_now) {
        g_open_start_ms = in.now_ms;
        g_boot_until_ms = 0;
        g_open_preview_active = false;
    } else if (g_was_faceplate_open && !open_now) {
        g_last_open_p = 0.0f;
        trigger_boot();
    }
    g_was_faceplate_open = open_now;

    float open_p = 0.0f;
    if (open_now) {
        const uint32_t elapsed = in.now_ms - g_open_start_ms;
        open_p = static_cast<float>(elapsed) / static_cast<float>(kOpenDurationMs);
        if (open_p > 1.0f) open_p = 1.0f;
    } else if (g_open_preview_active && !in.ota_busy) {
        const uint32_t elapsed = in.now_ms - g_open_preview_start_ms;
        if (elapsed < kOpenDurationMs) {
            open_p = static_cast<float>(elapsed) / static_cast<float>(kOpenDurationMs);
        } else if (elapsed < kOpenDurationMs + kOpenPreviewHoldMs) {
            open_p = 1.0f;
        } else {
            g_open_preview_active = false;
            open_p = 0.0f;
            trigger_boot();
        }
    }
    g_last_open_p = open_p;

    // WP13: the same pure detector drives the firmware and the Design Lab.
    // A nod acknowledges, a shake dismisses the visible alert, and a tilt-hold
    // leaves one persisted mode request for main.cpp to apply after update().
    const bool gesture_ready = g_settings.gestures && !in.ota_busy && !open_now &&
                               open_p == 0.0f && !timer_active(in.now_ms, g_boot_until_ms);
    if (!gesture_ready) g_gesture_mode_dir = 0;
    g_gesture_out = hud_gesture::step(g_gesture, in.yaw_dps, in.pitch_dps,
                                      in.roll_deg, dt_sec, gesture_ready);
    if (g_gesture_out.action == hud_gesture::Action::Nod) {
        hud_alert::ack(g_alerts);
    } else if (g_gesture_out.action == hud_gesture::Action::Shake) {
        hud_alert::dismiss(g_alerts);
    } else if (g_gesture_out.action == hud_gesture::Action::TiltRight ||
               g_gesture_out.action == hud_gesture::Action::TiltLeft) {
        g_gesture_mode_dir = hud_gesture::action_dir(g_gesture_out.action);
    }

    hud_readout::step_tof(g_tof_ro, in.distance_mm, in.distance_in_range, in.now_ms, dt_sec);
    hud_readout::step_g(g_g_ro, in.g_force, in.now_ms);
    hud_readout::step_heading(g_hdg_ro, in.heading_deg, in.now_ms);

    // Shared proximity latch: enter below 300 mm, leave above 320 mm or when the
    // sensor loses range. The pulse phase is accumulated (never derived from the
    // distance) so a changing severity cannot make the blink jump.
    if (g_prox_active) {
        if (!in.distance_in_range || in.distance_mm > kProxExitMm) g_prox_active = false;
    } else if (in.distance_in_range && in.distance_mm < kProxEnterMm) {
        g_prox_active = true;
    }
    if (g_prox_active) {
        const float prox_s = clamp01(static_cast<float>(kProxEnterMm - in.distance_mm) / 250.0f);
        g_prox_phase = std::fmod(g_prox_phase + 2.0f * kPi * (1.5f + 6.5f * prox_s) * dt_sec,
                                 2.0f * kPi);
    } else {
        g_prox_phase = 0.0f;
    }

    // ToF history at fixed 62.5 ms steps derived from now_ms, so the trace is
    // deterministic and independent of the frame rate. Out-of-range is a gap.
    const int32_t tof_slot = static_cast<int32_t>((in.now_ms * 2U) / 125U);
    if (g_tof_hist_slot < 0) {
        g_tof_hist_slot = tof_slot;
    } else if (tof_slot != g_tof_hist_slot) {
        int32_t steps = tof_slot - g_tof_hist_slot;
        if (steps < 0) steps = 0;
        if (steps > kTofHistSamples) steps = kTofHistSamples;
        for (int32_t i = 0; i < steps; ++i) {
            g_tof_hist[g_tof_hist_head] = in.distance_in_range
                ? static_cast<int16_t>(in.distance_mm) : static_cast<int16_t>(-1);
            g_tof_hist_head = (g_tof_hist_head + 1) % kTofHistSamples;
        }
        g_tof_hist_slot = tof_slot;
    }

    // Shift 3-axis oscilloscope ring buffer
    for (int i = 1; i < kOscSamples; ++i) {
        g_osc_x[i - 1] = g_osc_x[i];
        g_osc_y[i - 1] = g_osc_y[i];
        g_osc_z[i - 1] = g_osc_z[i];
    }
    g_osc_x[kOscSamples - 1] = in.yaw_dps / 90.0f;
    g_osc_y[kOscSamples - 1] = in.pitch_dps / 70.0f;
    g_osc_z[kOscSamples - 1] = in.roll_dps / 70.0f;

    // Mark III and Mark 42 segmented reticles spin with the measured gyro rates.
    if (g_settings.mode == HudMode::Mark3) {
        const float m3_spin = 0.30f +
            std::fmin(std::fabs(in.yaw_dps) + 0.5f * std::fabs(in.pitch_dps), 260.0f) * 0.010f;
        g_mark3_rot_rad = std::fmod(g_mark3_rot_rad + m3_spin * dt_sec, kPi * 2.0f);
    } else if (g_settings.mode == HudMode::Mark42) {
        const float m42_spin = 0.26f +
            std::fmin(std::fabs(in.yaw_dps) + 0.5f * std::fabs(in.pitch_dps), 260.0f) * 0.009f;
        g_mark42_rot_rad = std::fmod(g_mark42_rot_rad + m42_spin * dt_sec, kPi * 2.0f);
    }

    const hud_parallax::Offset off = g_parallax.step(in.yaw_dps, in.pitch_dps, dt_sec);
    const float t_sec = static_cast<float>(in.now_ms) * 0.001f;
    // WP16 halo breathing only owns a settled steady frame; boot, fly-out, a
    // mode switch, OTA and the calibration grid keep their existing pixels.
    const bool alive_frame = open_p == 0.0f &&
        !timer_active(in.now_ms, g_boot_until_ms) && !g_switch_active &&
        !in.ota_busy && !g_settings.calib_grid;

    const LegibilityProfile active_profile = resolve_profile(g_settings.profile, g_clock_valid,
                                                             g_clock_hour);
    const bool day_profile = profile_is_day(active_profile);
    const int profile_width = profile_aa_width(active_profile);

    Canvas c(g_canvas_buf);
    // AA strokes are a setting: the damage-frame tools build their own canvas
    // without AA, so the 24 damage frames stay byte-identical.
    c.set_aa(g_settings.aa_lines);
    c.set_aa_width(profile_width);
    c.set_halo_enabled(profile_halos_enabled(active_profile));
    c.set_halo_scale((alive_frame ? hud_ui::halo_breath(t_sec) : 1.0f) *
                     profile_halo_scale(active_profile));
    c.clear_clip();
    const bool active_switch = !in.ota_busy && open_p == 0.0f &&
                               !timer_active(in.now_ms, g_boot_until_ms) &&
                               g_switch_active &&
                               ((in.now_ms - g_switch_start_ms) < kSwitchTotalMs) &&
                               !g_settings.calib_grid;
#ifdef ARDUINO
    uint32_t post_t0 = 0U;
#endif
    if (!active_switch) {
        c.clear(c_black());
    }

    const float stress = clamp01(std::fabs(in.g_force - 1.0f) * 0.85f + std::fabs(in.yaw_dps) * 0.004f);
    const bool dmg_heavy = (dmg_hash((in.now_ms / 420U) ^ 0xA511U) % 100U) <
                           static_cast<uint32_t>(28 + static_cast<int>(stress * 44.0f));

    if (in.ota_busy) {
        render_ota_overlay(c, in.ota_progress);
    } else if (open_p >= 1.0f) {
        // Pure transparent black when faceplate is open (zero text)
    } else if (open_p == 0.0f && timer_active(in.now_ms, g_boot_until_ms)) {
        const float remaining = static_cast<float>(g_boot_until_ms - in.now_ms);
        const float bp = clamp01(1.0f - (remaining / static_cast<float>(kBootDurationMs)));
        const float dmg_scale = smoothstep(0.65f, 0.95f, bp);
        if (bp > 0.0f) {
            if (g_settings.battle_damage && dmg_scale > 0.05f) {
                c.set_damage(in.now_ms, dmg_heavy, dmg_scale,
                             static_cast<uint8_t>(g_settings.damage_style));
            }
            g_displayed_mode = g_settings.mode;
            render_mode(c, g_settings.mode, in, off, t_sec, make_boot_fx(bp));
            c.clear_damage();
        }
        render_boot_energy(c, bp);
        render_overlays(c, in);
        if (g_settings.battle_damage && dmg_scale > 0.05f) {
            render_battle_damage_post(c, in, dmg_scale, dmg_heavy);
        }
    } else {
        const AnimFx fx = make_open_fx(open_p);
        const float dmg_scale = 1.0f - smoothstep(0.15f, 0.55f, open_p);
        if (g_settings.battle_damage && dmg_scale > 0.05f) {
            c.set_damage(in.now_ms, dmg_heavy, dmg_scale,
                         static_cast<uint8_t>(g_settings.damage_style));
        }
        if (open_p > 0.0f) {
            g_switch_active = false;
            g_restart_snapshot = false;
        }
        if (g_switch_active) {
            const uint32_t el = in.now_ms - g_switch_start_ms;
            if (el < kSwitchTotalMs) {
                render_switch_layer(c, g_prev_mode, g_settings.mode, el, in, off, t_sec, fx);
            } else {
                g_switch_active = false;
                g_restart_snapshot = false;
                g_displayed_mode = g_settings.mode;
                render_mode(c, g_settings.mode, in, off, t_sec, fx);
            }
        } else {
            g_displayed_mode = g_settings.mode;
            render_mode(c, g_settings.mode, in, off, t_sec, fx);
        }
#ifdef ARDUINO
        if (g_switch_perf_enabled && g_switch_perf_ready) post_t0 = micros();
#endif
        c.clear_damage();
        if (open_p == 0.0f) {
            render_overlays(c, in);
        }
        if (g_settings.battle_damage && dmg_scale > 0.05f) {
            render_battle_damage_post(c, in, dmg_scale, dmg_heavy);
        }
        if (g_settings.calib_grid) {
            c.clear(c_black());
            render_calibration_grid(c);
        }
    }
    if (g_settings.calib_grid && (in.ota_busy || open_p >= 1.0f ||
                                   (open_p == 0.0f && timer_active(in.now_ms, g_boot_until_ms)))) {
        // Test pattern replaces the HUD, then it is shifted like the HUD.
        c.clear(c_black());
        render_calibration_grid(c);
    }
    // WP17: one final legibility pass, after modes, overlays and damage.
    if (day_profile) c.lift_day();
    if (g_settings.center_dx != 0 || g_settings.center_dy != 0) {
        // Optical alignment: move the finished frame, never the geometry.
        c.shift(g_settings.center_dx, g_settings.center_dy);
    }

    lv_obj_invalidate(g_canvas_obj);
#ifdef ARDUINO
    if (g_switch_perf_enabled && g_switch_perf_ready && active_switch) {
        g_switch_perf_sample.post_us = micros() - post_t0;
    }
#endif
}

void hud_ui_update_sensors(int distance_mm, int /*sys_load_pct*/,
                           float gyro_yaw_rate, float gyro_pitch_rate)
{
    HudInput in{};
    in.now_ms = g_last_now_ms + 25U;
    in.distance_mm = distance_mm;
    in.yaw_dps = gyro_yaw_rate;
    in.pitch_dps = gyro_pitch_rate;
    update(in);
}

void hud_ui_update_distance(int distance)
{
    hud_ui_update_sensors(distance, 50, 0.0f, 0.0f);
}

void render_damage_frame(hud_canvas::Canvas &canvas, const HudInput &in,
                         float scale, HudMode mode, DamageStyle style)
{
    sync_readouts(in);
    const uint8_t s = static_cast<uint8_t>(style);
    render_mode_damage(canvas, in, scale, mode, s);
    dmg_source_plate(canvas, s, dmg_opa(scale));
}

void render_damage_post_frame(hud_canvas::Canvas &canvas, const HudInput &in,
                              float scale, bool heavy, HudMode mode, DamageStyle style)
{
    sync_readouts(in);
    render_battle_damage_post_impl(canvas, in, scale, heavy, mode,
                                   static_cast<uint8_t>(style), false);
}

#if defined(HUD_TEST_HOOKS)
void render_switch_probe(HudMode prev, HudMode next, uint32_t elapsed_ms, uint16_t *out)
{
    const HudSettings saved_settings = g_settings;
    const HudMode saved_displayed = g_displayed_mode;
    const HudMode saved_prev = g_prev_mode;
    const bool saved_restart = g_restart_snapshot;

    g_settings.mode = next;
    g_settings.aa_lines = true;
    g_settings.profile = LegibilityProfile::Standard;
    g_settings.battle_damage = false;
    g_settings.calib_grid = false;
    g_prev_mode = prev;
    g_displayed_mode = prev;
    g_restart_snapshot = false;

    HudInput in{};
    // Keep the face artwork at the same settled instant as the steady parity
    // fixture; only the switch angle and fade change with elapsed_ms.
    in.now_ms = 8000U;
    in.distance_mm = 1200;
    in.distance_in_range = true;
    in.ax_g = 0.0f;
    in.ay_g = 0.0f;
    in.az_g = 1.4f;
    in.g_force = 1.4f;
    in.heading_deg = 42.0f;
    in.imu_available = true;
    in.eye_on = false;
    sync_readouts(in);
    for (int i = 0; i < kTofHistSamples; ++i) g_tof_hist[i] = 1200;
    g_tof_hist_head = 0;
    g_tof_hist_slot = static_cast<int32_t>((in.now_ms * 2U) / 125U);

    Canvas c(reinterpret_cast<lv_color_t *>(out));
    c.set_aa(true);
    c.set_aa_width(1);
    c.set_halo_enabled(true);
    c.set_halo_scale(1.0f);
    c.clear_clip();
    c.clear(c_black());
    render_switch_layer(c, prev, next, elapsed_ms, in, hud_parallax::Offset{0, 0},
                        8.0f, make_open_fx(0.0f));

    g_settings = saved_settings;
    g_displayed_mode = saved_displayed;
    g_prev_mode = saved_prev;
    g_restart_snapshot = saved_restart;
}
#endif

} // namespace hud_ui
