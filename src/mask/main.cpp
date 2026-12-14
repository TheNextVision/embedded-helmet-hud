/**
 * @file main.cpp
 * Iron Man HUD — application entry point.
 *
 * One file, two build targets selected by platformio.ini:
 *   [env:mask_esp32s3]   -> ESP32-S3 + TFT_eSPI   (ARDUINO is defined)
 *   [env:mask_emulator]  -> PC simulator (SDL2 window, no ARDUINO)
 */
#include <lvgl.h>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "hal/display_hal.hpp"   /* kWidth/kHeight; hardware HAL on ESP32 */
#include "hal/imu_hal.hpp"       /* local I2C 6/9-DOF IMU on S3; no-op elsewhere */
#include "hud/hud_ui.hpp"
#include "hud/hud_telemetry.hpp"
#include "eyes/eyes.hpp"
#include "web/web_control.hpp"

#ifdef ARDUINO
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <esp_wifi.h>
#else
#include <chrono>
#include <cstdio>
#include <thread>
#include "sdl.h"   /* lv_drivers SDL driver, vendored in lib/lv_sdl */
#endif

namespace {

unsigned long last_hud_update_ms = 0;
unsigned long last_mock_update_ms = 0;
unsigned long last_telem_pub_ms = 0;
unsigned long fps_window_start_ms = 0;
uint16_t fps_frame_count = 0;
uint8_t measured_fps = 0; // N/A until the first full one-second window.

constexpr unsigned long kHudIntervalMs = 25;   /* 40 Hz HUD gyro & render rate */
constexpr unsigned long kMockIntervalMs = 50;  /* 20 Hz ToF mock sweep */
int last_distance_mm = 1250;
float mock_heading_deg = 0.0f;
#ifdef ARDUINO
bool g_log_gyro = false;
unsigned long g_last_gyro_log_ms = 0;
bool g_log_perf = false;
unsigned long g_last_steady_perf_ms = 0;
bool g_sw_was_active = false;
uint32_t g_sw_start_ms = 0;
uint32_t g_sw_frames = 0;
uint32_t g_sw_upd_sum = 0, g_sw_upd_max = 0;
uint32_t g_sw_fls_sum = 0, g_sw_fls_max = 0;
uint32_t g_sw_tot_sum = 0, g_sw_tot_max = 0;
uint32_t g_sw_clr_sum = 0;
uint32_t g_sw_rnd_sum = 0, g_sw_rnd_max = 0;
uint32_t g_sw_blr_sum = 0, g_sw_blr_max = 0;
uint32_t g_sw_cyl_sum = 0, g_sw_cyl_max = 0;
uint32_t g_sw_fx_sum = 0;
uint32_t g_sw_prep_sum = 0;
uint32_t g_sw_w0_sum = 0;
uint32_t g_sw_post_sum = 0;
#endif

unsigned long last_tick_ms = 0;

// WP14: real frame time. The timer starts immediately before hud_ui::update
// and stops after lv_timer_handler() has run the LVGL flush callback, so the
// measured value includes the render and the panel/SDL push, not just HUD
// drawing. The first frame has no previous measurement and stays invalid.
uint32_t frame_start_us = 0;
bool frame_pending = false;
uint16_t measured_frame_ms = 0;
bool measured_frame_valid = false;

unsigned long now_ms()
{
#ifdef ARDUINO
    return millis();
#else
    using namespace std::chrono;
    return static_cast<unsigned long>(
        duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
#endif
}

uint32_t now_us()
{
#ifdef ARDUINO
    return micros();
#else
    using namespace std::chrono;
    return static_cast<uint32_t>(
        duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count());
#endif
}

void begin_frame_measurement()
{
    frame_start_us = now_us();
    frame_pending = true;
}

void finish_frame_measurement()
{
    if (!frame_pending) return;
    measured_frame_ms = hud_ui::frame_time_ms_from_us(now_us() - frame_start_us);
    measured_frame_valid = true;
    frame_pending = false;
}

void lv_tick_from_clock()
{
    const unsigned long now = now_ms();
    const unsigned long elapsed = now - last_tick_ms;
    if (elapsed > 0) {
        lv_tick_inc(static_cast<uint32_t>(elapsed));
        last_tick_ms = now;
    }
}

void step_sensors()
{
    const unsigned long now = now_ms();
    const unsigned long elapsed = now - last_hud_update_ms;
    const unsigned long interval = hud_ui::mode_transition_active() ? 16UL : kHudIntervalMs;
    if (elapsed < interval) return;
    last_hud_update_ms = now;

    ++fps_frame_count;
    if (now - fps_window_start_ms >= 1000UL) {
        const unsigned long span = now - fps_window_start_ms;
        const unsigned long calc = (static_cast<unsigned long>(fps_frame_count) * 1000UL) / (span > 0 ? span : 1UL);
        measured_fps = static_cast<uint8_t>(calc > 99UL ? 99UL : (calc < 1UL ? 1UL : calc));
        fps_frame_count = 0;
        fps_window_start_ms = now;
    }

    float dt_sec = static_cast<float>(elapsed) * 0.001f;
    if (dt_sec < 0.004f) dt_sec = 0.025f;
    if (dt_sec > 0.1f) dt_sec = 0.1f;

    const double t = static_cast<double>(now);
    if (now - last_mock_update_ms >= kMockIntervalMs) {
        last_mock_update_ms = now;
        last_distance_mm = static_cast<int>(1250.0 + 750.0 * std::sin(t / 250.0));
    }

    hud_ui::HudInput in{};
    in.now_ms = static_cast<uint32_t>(now);
    in.distance_mm = last_distance_mm;
    in.distance_in_range = (last_distance_mm < 2000);
    in.fps = measured_fps;
    in.frame_ms = measured_frame_ms;
    in.frame_time_valid = measured_frame_valid;

    imu_hal::ImuSample sample{};
    if (imu_hal::available() && imu_hal::read_full(sample, dt_sec)) {
        in.imu_available = true;
        in.yaw_dps = sample.yaw_dps;
        in.pitch_dps = sample.pitch_dps;
        in.roll_dps = sample.roll_dps;
        in.ax_g = sample.ax_g;
        in.ay_g = sample.ay_g;
        in.az_g = sample.az_g;
        in.g_force = sample.g_force;
        in.pitch_deg = sample.pitch_deg;
        in.roll_deg = sample.roll_deg;
        in.heading_deg = sample.heading_deg;
        in.temp_c = sample.temp_c;
        in.faceplate_open = sample.faceplate_open;
    } else {
        in.imu_available = false;
        in.yaw_dps = static_cast<float>(std::sin(t / 500.0) * 50.0);
        in.pitch_dps = static_cast<float>(std::sin(t / 830.0) * 35.0);
        in.roll_dps = static_cast<float>(std::sin(t / 1100.0) * 18.0);
        mock_heading_deg = std::fmod(mock_heading_deg - in.yaw_dps * dt_sec + 360.0f, 360.0f);
        in.heading_deg = mock_heading_deg;
        in.pitch_deg = static_cast<float>(std::sin(t / 1400.0) * 12.0);
        in.roll_deg = static_cast<float>(std::sin(t / 1900.0) * 10.0);
        in.g_force = 1.0f + std::fabs(in.yaw_dps) * 0.004f;
        in.temp_c = 34.2f;
    }

    const hud_ui::HudSettings cfg = web_control::hud_settings();
    hud_ui::set_settings(cfg);

    bool req_boot = false;
    bool req_glitch = false;
    bool req_lock = false;
    bool req_ack = false;
    char alert_buf[32] = {};
    web_control::consume_hud_events(req_boot, req_glitch, req_lock, req_ack,
                                    alert_buf, sizeof(alert_buf));
    if (req_boot) hud_ui::trigger_boot();
    if (web_control::consume_open_fx()) hud_ui::trigger_open_fx();
    if (req_glitch || (in.imu_available && sample.impact_triggered && cfg.impact_glitch)) {
        hud_ui::trigger_glitch();
    }
    if (req_lock) hud_ui::trigger_range_lock(last_distance_mm);
    if (req_ack) hud_ui::ack_alerts();
    if (alert_buf[0] != '\0') hud_ui::push_alert(alert_buf);

    bool req_level = false;
    bool req_level_reset = false;
    web_control::consume_level_events(req_level, req_level_reset);
    if (req_level) {
        float p_off = 0.0f, r_off = 0.0f;
        imu_hal::calibrate_level(p_off, r_off);
        web_control::save_level_offsets(p_off, r_off);
        hud_ui::push_alert("HORIZON CALIBRATED");
    } else if (req_level_reset) {
        imu_hal::reset_level();
        web_control::save_level_offsets(0.0f, 0.0f);
        hud_ui::push_alert("HORIZON RESET");
    }

    const eyes::State eye_st = eyes::state(in.now_ms);
    in.eye_r = eye_st.color.r;
    in.eye_g = eye_st.color.g;
    in.eye_b = eye_st.color.b;
    in.eye_w = eye_st.color.w;
    in.eye_on = eye_st.on;

    in.wifi_clients = web_control::connected_clients();
    in.ota_busy = web_control::ota_status(in.ota_progress);
    in.clock_valid = web_control::get_clock(in.now_ms, in.clock_hour, in.clock_min, in.clock_sec);
    in.manual_open = web_control::manual_open();

#ifdef ARDUINO
    in.free_heap_kb = static_cast<uint16_t>(ESP.getFreeHeap() / 1024U);
    in.free_heap_valid = true;
    int8_t tx_quarter_dbm = 0;
    if (esp_wifi_get_max_tx_power(&tx_quarter_dbm) == ESP_OK) {
        // IDF reports the active maximum TX power in 0.25 dBm steps.
        in.wifi_tx_dbm = static_cast<int8_t>(tx_quarter_dbm / 4);
        in.wifi_tx_valid = true;
    }
#endif
#if defined(ARDUINO) && defined(MASK_BOARD_ESP32S3)
    in.free_psram_kb = static_cast<uint16_t>(ESP.getFreePsram() / 1024U);
#endif

    static hud_ui::RfSnapshot rf_snap{};
    if (cfg.mode == hud_ui::HudMode::Radar) {
        web_control::get_rf_snapshot(rf_snap);
        in.rf = &rf_snap;
    }

    begin_frame_measurement();
    const uint32_t perf_t0 = now_us();
    hud_ui::update(in);
    const uint32_t perf_t1 = now_us();
    // Force the LVGL refresh now instead of waiting for its 16 ms timer. This
    // runs every display flush chunk synchronously, so the measured span is
    // update + real draw + real flush, not just the HUD canvas writes.
    lv_refr_now(NULL);
    const uint32_t perf_t2 = now_us();
    finish_frame_measurement();
#ifdef ARDUINO
    if (g_log_perf) {
        const uint32_t upd_us = perf_t1 - perf_t0;
        const uint32_t fls_us = perf_t2 - perf_t1;
        hud_ui::SwitchPerfSample sw{};
        if (hud_ui::take_switch_perf(sw)) {
            if (!g_sw_was_active) {
                g_sw_was_active = true;
                g_sw_start_ms = now;
                g_sw_frames = 0;
                g_sw_upd_sum = g_sw_upd_max = 0;
                g_sw_fls_sum = g_sw_fls_max = 0;
                g_sw_tot_sum = g_sw_tot_max = 0;
                g_sw_clr_sum = 0;
                g_sw_rnd_sum = g_sw_rnd_max = 0;
                g_sw_blr_sum = g_sw_blr_max = 0;
                g_sw_cyl_sum = g_sw_cyl_max = 0;
                g_sw_fx_sum = 0;
                g_sw_prep_sum = 0;
                g_sw_w0_sum = 0;
                g_sw_post_sum = 0;
            }
            ++g_sw_frames;
            g_sw_upd_sum += upd_us; if (upd_us > g_sw_upd_max) g_sw_upd_max = upd_us;
            g_sw_fls_sum += fls_us; if (fls_us > g_sw_fls_max) g_sw_fls_max = fls_us;
            g_sw_tot_sum += sw.total_us; if (sw.total_us > g_sw_tot_max) g_sw_tot_max = sw.total_us;
            g_sw_clr_sum += sw.clear_us;
            g_sw_rnd_sum += sw.render_us; if (sw.render_us > g_sw_rnd_max) g_sw_rnd_max = sw.render_us;
            g_sw_blr_sum += sw.blur_us; if (sw.blur_us > g_sw_blr_max) g_sw_blr_max = sw.blur_us;
            g_sw_cyl_sum += sw.cyl_us; if (sw.cyl_us > g_sw_cyl_max) g_sw_cyl_max = sw.cyl_us;
            g_sw_fx_sum += sw.fx_us;
            g_sw_prep_sum += sw.prep_us;
            g_sw_w0_sum += sw.wait_c0_us;
            g_sw_post_sum += sw.post_us;
            Serial.printf("[PERF,SW] el=%lu upd=%lu fls=%lu tot=%lu clr=%lu rnd=%lu blr=%lu cyl=%lu fx=%lu prp=%lu w0=%lu pst=%lu lyr=%u psram=%d\n",
                          static_cast<unsigned long>(sw.elapsed_ms),
                          static_cast<unsigned long>(upd_us),
                          static_cast<unsigned long>(fls_us),
                          static_cast<unsigned long>(sw.total_us),
                          static_cast<unsigned long>(sw.clear_us),
                          static_cast<unsigned long>(sw.render_us),
                          static_cast<unsigned long>(sw.blur_us),
                          static_cast<unsigned long>(sw.cyl_us),
                          static_cast<unsigned long>(sw.fx_us),
                          static_cast<unsigned long>(sw.prep_us),
                          static_cast<unsigned long>(sw.wait_c0_us),
                          static_cast<unsigned long>(sw.post_us),
                          static_cast<unsigned>(sw.layers),
                          sw.buf_in_psram ? 1 : 0);
        }
        if (g_sw_was_active && !hud_ui::mode_transition_active()) {
            g_sw_was_active = false;
            const uint32_t dur_ms = (now >= g_sw_start_ms) ? (now - g_sw_start_ms) : 0U;
            const float eff_fps = (dur_ms > 0 && g_sw_frames > 0)
                ? (static_cast<float>(g_sw_frames) * 1000.0f / static_cast<float>(dur_ms))
                : 0.0f;
            const uint32_t n = g_sw_frames > 0 ? g_sw_frames : 1U;
            Serial.printf("[PERF,SUMMARY] frames=%lu dur_ms=%lu avg_upd=%lu max_upd=%lu avg_fls=%lu max_fls=%lu avg_clr=%lu avg_rnd=%lu max_rnd=%lu avg_blr=%lu max_blr=%lu avg_cyl=%lu max_cyl=%lu avg_fx=%lu avg_prep=%lu avg_w0=%lu avg_post=%lu eff_fps=%.1f\n",
                          static_cast<unsigned long>(g_sw_frames),
                          static_cast<unsigned long>(dur_ms),
                          static_cast<unsigned long>(g_sw_upd_sum / n),
                          static_cast<unsigned long>(g_sw_upd_max),
                          static_cast<unsigned long>(g_sw_fls_sum / n),
                          static_cast<unsigned long>(g_sw_fls_max),
                          static_cast<unsigned long>(g_sw_clr_sum / n),
                          static_cast<unsigned long>(g_sw_rnd_sum / n),
                          static_cast<unsigned long>(g_sw_rnd_max),
                          static_cast<unsigned long>(g_sw_blr_sum / n),
                          static_cast<unsigned long>(g_sw_blr_max),
                          static_cast<unsigned long>(g_sw_cyl_sum / n),
                          static_cast<unsigned long>(g_sw_cyl_max),
                          static_cast<unsigned long>(g_sw_fx_sum / n),
                          static_cast<unsigned long>(g_sw_prep_sum / n),
                          static_cast<unsigned long>(g_sw_w0_sum / n),
                          static_cast<unsigned long>(g_sw_post_sum / n),
                          eff_fps);
        } else if (!hud_ui::mode_transition_active() && (now - g_last_steady_perf_ms >= 500UL)) {
            g_last_steady_perf_ms = now;
            Serial.printf("[PERF,STEADY] upd=%lu fls=%lu fps=%u\n",
                          static_cast<unsigned long>(upd_us),
                          static_cast<unsigned long>(fls_us),
                          static_cast<unsigned>(measured_fps));
        }
    }
#else
    (void)perf_t0;
    (void)perf_t1;
    (void)perf_t2;
#endif
    in.frame_ms = measured_frame_ms;
    in.frame_time_valid = measured_frame_valid;
    int8_t gesture_mode_dir = 0;
    if (hud_ui::take_gesture_mode_request(gesture_mode_dir)) {
        // Same persisted path as the serial mode key: NVS, revision and eye
        // sync stay consistent with a web or button mode change.
        web_control::step_hud_mode(gesture_mode_dir);
    }
    display_hal::set_backlight(hud_ui::effective_backlight());

    if (now - last_telem_pub_ms >= 250UL) {
        last_telem_pub_ms = now;
        web_control::publish_telemetry(in);
    }

#ifdef ARDUINO
    if (g_log_gyro && (now - g_last_gyro_log_ms >= 200)) {
        g_last_gyro_log_ms = now;
        Serial.printf("[IMU] yaw=%+6.1f pitch=%+6.1f roll=%+6.1f | g=%.2f T=%.1fC\n",
                      in.yaw_dps, in.pitch_dps, in.roll_dps, in.g_force, in.temp_c);
    }
#endif
}

} // namespace

#ifdef ARDUINO

void setup()
{
    Serial.begin(115200);
    Serial.println("\n[IronManHUD] boot");
#if defined(MASK_BOARD_ESP32S3)
    Serial.printf("[IronManHUD] Flash: %u MiB, PSRAM: %u MiB\n",
                  static_cast<unsigned>(ESP.getFlashChipSize() / (1024U * 1024U)),
                  static_cast<unsigned>(ESP.getPsramSize() / (1024U * 1024U)));
#endif

    std::srand(static_cast<unsigned>(micros()));

    display_hal::init();
    last_tick_ms = millis();
    fps_window_start_ms = last_tick_ms;

    hud_ui::init();
    imu_hal::init();

    eyes::init();
    eyes::set_color({0, 120, 255, 160});
    eyes::set_brightness(200);

    web_control::begin();
    hud_ui::set_settings(web_control::hud_settings());
    {
        float p_off = 0.0f, r_off = 0.0f;
        web_control::level_offsets(p_off, r_off);
        imu_hal::set_level_offsets(p_off, r_off);
    }
    Serial.println("[IronManHUD] setup done (keys: 'g'=gyro log, 'm'=cycle HUD mode, 'o'=open FX, 'z'=zero horizon)");
}

void loop()
{
    while (Serial.available() > 0) {
        const int ch = Serial.read();
        if (ch == 'g' || ch == 'G') {
            g_log_gyro = !g_log_gyro;
            Serial.printf("[IMU] live gyro log %s\n", g_log_gyro ? "ON" : "OFF");
        } else if (ch == 'm' || ch == 'M') {
            web_control::cycle_hud_mode();
            Serial.printf("[HUD] mode -> %u\n",
                          static_cast<unsigned>(web_control::hud_settings().mode));
        } else if (ch == 'o' || ch == 'O') {
            hud_ui::trigger_open_fx();
            Serial.println("[HUD] open fly-out FX triggered");
        } else if (ch == 'z' || ch == 'Z') {
            float p_off = 0.0f, r_off = 0.0f;
            imu_hal::calibrate_level(p_off, r_off);
            web_control::save_level_offsets(p_off, r_off);
            hud_ui::push_alert("HORIZON CALIBRATED");
            Serial.printf("[IMU] horizon calibrated: pitch=%+.1f deg, roll=%+.1f deg\n", p_off, r_off);
        } else if (ch == 'w' || ch == 'W') {
            hud_ui::set_switch_worker_enabled(!hud_ui::switch_worker_enabled());
            Serial.printf("[PERF] dual-core worker %s\n",
                          hud_ui::switch_worker_enabled() ? "ON" : "OFF");
        } else if (ch == 'p' || ch == 'P') {
            g_log_perf = !g_log_perf;
            hud_ui::set_switch_perf_enabled(g_log_perf);
            g_sw_was_active = false;
            const auto &pcfg = web_control::hud_settings();
            Serial.printf("[PERF] switch profiling %s (profile=%u dx=%d dy=%d worker=%s heap=%uB int_free=%uB largest_int=%uB psram_free=%uB)\n",
                          g_log_perf ? "ON" : "OFF",
                          static_cast<unsigned>(pcfg.profile),
                          static_cast<int>(pcfg.center_dx),
                          static_cast<int>(pcfg.center_dy),
                          hud_ui::switch_worker_enabled() ? "ON" : "OFF",
                          static_cast<unsigned>(ESP.getFreeHeap()),
                          static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
                          static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
                          static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)));
        }
    }

    lv_tick_from_clock();
    step_sensors();
    web_control::update(now_ms());
    lv_timer_handler();
    delay(1);
}

#else /* !ARDUINO -> PC simulator (SDL2) */

static lv_color_t sdl_draw_buf[display_hal::kWidth * display_hal::kHeight];

static_assert(display_hal::kWidth  == SDL_HOR_RES,
              "SDL_HOR_RES (platformio.ini) must equal display_hal::kWidth");
static_assert(display_hal::kHeight == SDL_VER_RES,
              "SDL_VER_RES (platformio.ini) must equal display_hal::kHeight");

void sdl_hal_init()
{
    lv_init();
    sdl_init();

    static lv_disp_draw_buf_t draw_buf_desc;
    lv_disp_draw_buf_init(&draw_buf_desc, sdl_draw_buf, NULL,
                          display_hal::kWidth * display_hal::kHeight);
    static lv_disp_drv_t disp_drv;
    lv_disp_drv_init(&disp_drv);
    disp_drv.hor_res  = display_hal::kWidth;
    disp_drv.ver_res  = display_hal::kHeight;
    disp_drv.draw_buf = &draw_buf_desc;
    disp_drv.flush_cb = sdl_display_flush;
    lv_disp_drv_register(&disp_drv);

    static lv_indev_drv_t mouse_drv;
    lv_indev_drv_init(&mouse_drv);
    mouse_drv.type    = LV_INDEV_TYPE_POINTER;
    mouse_drv.read_cb = sdl_mouse_read;
    lv_indev_drv_register(&mouse_drv);

    static lv_indev_drv_t wheel_drv;
    lv_indev_drv_init(&wheel_drv);
    wheel_drv.type    = LV_INDEV_TYPE_ENCODER;
    wheel_drv.read_cb = sdl_mousewheel_read;
    lv_indev_drv_register(&wheel_drv);

    static lv_indev_drv_t kb_drv;
    lv_indev_drv_init(&kb_drv);
    kb_drv.type    = LV_INDEV_TYPE_KEYPAD;
    kb_drv.read_cb = sdl_keyboard_read;
    lv_indev_drv_register(&kb_drv);
}

int main(int argc, char *argv[])
{
    (void)argc;
    (void)argv;

    std::printf("\n[IronManHUD] SDL emulator boot\n");
    std::srand(static_cast<unsigned>(now_ms()));

    sdl_hal_init();
    last_tick_ms = now_ms();
    fps_window_start_ms = last_tick_ms;
    hud_ui::init();

    eyes::init();
    eyes::set_color({0, 120, 255, 160});
    eyes::set_brightness(200);

    for (;;) {
        lv_tick_from_clock();
        step_sensors();
        eyes::update(now_ms());
        lv_timer_handler();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return 0;
}

#endif /* ARDUINO */
