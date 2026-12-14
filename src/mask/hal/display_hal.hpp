/**
 * @file display_hal.hpp
 * Hardware abstraction layer: TFT_eSPI + LVGL 8.x display driver.
 *
 * This is the ONLY module allowed to know about both the display hardware
 * (TFT_eSPI) and LVGL. Everything above it (hud_ui) sees only lvgl.h.
 */
#pragma once

#include <lvgl.h>

namespace display_hal {

/** Logical display size (landscape, matches tft.setRotation(1)). */
constexpr int kWidth = 240;
constexpr int kHeight = 135;

/**
 * Initialize the TFT panel and register it as an LVGL display device.
 *
 * Order matters:
 *  1. tft.init() + rotation
 *  2. MADCTL hardware mirroring (0x36) — REQUIRED for the optical lens; must
 *     run AFTER init because init writes its own MADCTL value.
 *  3. LVGL draw buffer + display driver registration (flush_cb pushes via
 *     tft.pushImage, with tft.setSwapBytes(true) applying the single byte
 *     swap on push (LV_COLOR_16_SWAP is 0 — see display_hal.cpp).
 */
void init();

/** Set display backlight brightness (0..255). Uses LEDC PWM on boards with
 *  TFT_BL defined (e.g. GPIO21 on ESP32-S3); no-op elsewhere. */
#ifdef ARDUINO
void set_backlight(uint8_t level);
#else
inline void set_backlight(uint8_t /*level*/) {}
#endif

} // namespace display_hal
