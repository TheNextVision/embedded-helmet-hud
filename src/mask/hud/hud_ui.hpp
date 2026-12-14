/**
 * @file hud_ui.hpp
 * Iron Man 9-Mode Helmet HUD (pure LVGL 8.x + C++11 canvas engine).
 *
 * STRICT DECOUPLING: never includes Arduino.h or TFT_eSPI.h. Compiles and
 * renders identically on the ESP32-S3 ST7789 panel and the SDL2 PC simulator.
 */
#pragma once

#include "hud_types.hpp"

namespace hud_ui {

/** Build the 240x135 HUD canvas on lv_scr_act() and start the boot cascade. */
void init();

/** Apply updated HUD settings (mode, parallax tuning, FX toggles). */
void set_settings(const HudSettings &settings);
HudSettings settings();

/** Trigger one-shot cinematic overlays. */
void trigger_boot();
void trigger_open_fx();
void trigger_glitch();
void trigger_range_lock(int reference_mm);
/** Push a normal J.A.R.V.I.S. message (Info, 3.5 s). */
void push_alert(const char *message);
/** Push an alert at an explicit level. Warnings latch until ack_alerts(). */
void push_alert_level(const char *message, AlertLevel level);
/** Acknowledge every latched warning; timed Info/Caution entries stay. */
void ack_alerts();
/** Highest outstanding alert: -1 none, 0 Info, 1 Caution, 2 Warning. */
int alert_level();

/** Consume one pending nod/shake/tilt mode request from the gesture detector. */
bool take_gesture_mode_request(int8_t &dir);

/** True while the 700 ms mode-switch transition is running. */
bool mode_transition_active();

struct SwitchPerfSample {
    uint32_t elapsed_ms;
    uint32_t total_us;
    uint32_t clear_us;
    uint32_t render_us;
    uint32_t blur_us;
    uint32_t cyl_us;
    uint32_t fx_us;
    uint32_t prep_us;
    uint32_t wait_c0_us;
    uint32_t post_us;
    uint8_t layers;
    bool buf_in_psram;
};

void set_switch_perf_enabled(bool on);
bool take_switch_perf(SwitchPerfSample &out);
void set_switch_worker_enabled(bool on);
bool switch_worker_enabled();

/** True while the shared proximity warning is latched: the ToF distance is in
 *  range and below 300 mm. It clears above 320 mm (hysteresis) or out of range. */
bool proximity_active();

/** Clear the proximity latch, its pulse phase and the ToF sparkline history. */
void reset_proximity_state();

/** Return effective display backlight level (0..255), factoring in boot ramp,
 *  stealth mode clamping, and faceplate-open auto-sleep. */
uint8_t effective_backlight();

/** Render one HUD frame from real/simulated sensor telemetry. */
void update(const HudInput &in);

/** Backwards-compatible sensor update wrapper. */
void hud_ui_update_sensors(int distance_mm, int sys_load_pct,
                           float gyro_yaw_rate, float gyro_pitch_rate);

/** Backwards-compatible convenience wrapper (no gyro input). */
void hud_ui_update_distance(int distance);

#if defined(HUD_TEST_HOOKS)
/** Test-only deterministic switch layer; not part of the device API. */
void render_switch_probe(HudMode prev, HudMode next, uint32_t elapsed_ms, uint16_t *out);
#endif

} // namespace hud_ui
