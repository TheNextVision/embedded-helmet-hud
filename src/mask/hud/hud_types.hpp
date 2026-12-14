/**
 * @file hud_types.hpp
 * Hardware-independent types shared between the HUD engine, sensor HALs, and web UI.
 * Must NOT include Arduino.h or TFT_eSPI.h.
 */
#pragma once

#include <cstdint>

#include "hud_profile.hpp"

namespace hud_ui {

enum class HudMode : uint8_t {
    Mark46 = 0,
    Combat = 1,
    Flight = 2,
    Radar = 3,
    SuitCore3D = 4,
    Stealth = 5,
    Mark2 = 6,
    Mark3 = 7,
    Mark42 = 8,
    Count = 9,
};

enum class BootStyle : uint8_t {
    MarkVII = 0,    // backwards-constructed concentric assembly
    JarvisWake = 1, // neural iris shutters, voice equalizer & counter-sweeping optical scan
    PowerSurge = 2, // Arc Reactor triangular charge, branching lightning & hex EMP shockwave
    NanoWeave = 3,  // gold/cyan dust spirals into the lattice
    Mark42 = 4,     // modular armor lock-on, optical laser sweeps & gold-white anamorphic flare
    Count = 5,
};

// Three battle-damage models, each driving live HUD primitives, framebuffer passes, and bezel alerts.
// Structural: optical combiner shear, beam-splitter double-reflection, transient flex-ribbon dropouts and bezel impact ticks (Civil War Mark 46).
// Thermal: convective heat shimmer, warm phosphor shift on lit HUD pixels, rolling power-bus brownout and real-temp bezel gauge (Iron Man 3 Mark XLII).
// Signal: live holographic ghost echo, interlaced scanline dropouts, RGB prism split and scrolling VSync tear (Infinity War Mark L).
// Alert stack severity. Info is a normal J.A.R.V.I.S. message, Caution is an
// amber advisory and Warning is a red latched fault that needs acknowledgement.
enum class AlertLevel : uint8_t {
    Info = 0,
    Caution = 1,
    Warning = 2,
};

enum class DamageStyle : uint8_t {
    Structural = 0,
    Thermal = 1,
    Signal = 2,
    Count = 3,
};

struct HudSettings {
    HudMode mode = HudMode::Mark46;
    uint8_t backlight = 242;       // 25..255 (~10%..100% PWM on GPIO21)
    bool glow = true;              // 3-step optical bloom halo
    bool eye_sync = true;          // sync RGBW eye preset on mode switch
    bool impact_glitch = true;     // trigger glitch FX on accel impact spike
    bool battle_damage = false;    // distort active HUD elements + damage FX
    DamageStyle damage_style = DamageStyle::Structural; // damage model
    BootStyle boot_style = BootStyle::MarkVII; // startup cascade variant
    bool auto_sleep = false;       // dim display when faceplate tilted open
    uint8_t max_offset_x = 60;     // 10..60 px
    uint8_t max_offset_y = 24;     // 6..30 px
    uint16_t return_ms = 380;      // 120..700 ms
    uint8_t damping_x100 = 105;    // 60..150 -> zeta 0.60..1.50
    int8_t center_dx = 0;          // -20..+20 px optical centre correction
    int8_t center_dy = 0;          // -12..+12 px optical centre correction
    bool calib_grid = false;       // runtime only: show the alignment grid
    bool aa_lines = true;          // anti-aliased strokes on arcs, hexes and lines
    bool gestures = false;         // opt-in head gestures (WP13)
    LegibilityProfile profile = LegibilityProfile::Standard; // WP17
};

struct RfEntry {
    char ssid[17];
    int8_t rssi;
    uint8_t channel;
};

struct RfSnapshot {
    uint8_t count = 0;
    RfEntry entries[6] = {};
    uint8_t ch_energy[12] = {};
    int8_t top_rssi = -100;
    bool scanning = false;
    // Incremented once per completed scan, so the HUD pushes exactly one
    // waterfall row per scan instead of per frame.
    uint16_t scan_seq = 0;
};

struct HudInput {
    uint32_t now_ms = 0;
    int distance_mm = 1200;
    bool distance_in_range = true;

    float yaw_dps = 0.0f;
    float pitch_dps = 0.0f;
    float roll_dps = 0.0f;

    float heading_deg = 0.0f;
    float pitch_deg = 0.0f;
    float roll_deg = 0.0f;

    float ax_g = 0.0f;
    float ay_g = 1.0f;
    float az_g = 0.0f;
    float g_force = 1.0f;
    float temp_c = 34.0f;
    bool imu_available = false;
    bool faceplate_open = false;
    bool manual_open = false;

    uint8_t fps = 40;
    uint16_t free_psram_kb = 0;
    // WP14: measured internal free heap; 0 is legal, so validity is explicit.
    uint16_t free_heap_kb = 0;
    bool free_heap_valid = false;
    // Time of the previous hud_ui::update + LVGL flush. The first frame has
    // no measurement yet and must show N/A rather than a made-up zero.
    uint16_t frame_ms = 0;
    bool frame_time_valid = false;
    // Active Wi-Fi max TX power in dBm. 0 dBm is legal, so validity is explicit.
    int8_t wifi_tx_dbm = 0;
    bool wifi_tx_valid = false;
    uint8_t wifi_clients = 0;

    uint8_t eye_r = 0;
    uint8_t eye_g = 120;
    uint8_t eye_b = 255;
    uint8_t eye_w = 160;
    bool eye_on = false;

    bool ota_busy = false;
    uint8_t ota_progress = 0;

    bool clock_valid = false;
    uint8_t clock_hour = 0;
    uint8_t clock_min = 0;
    uint8_t clock_sec = 0;

    const RfSnapshot *rf = nullptr;
};

} // namespace hud_ui
