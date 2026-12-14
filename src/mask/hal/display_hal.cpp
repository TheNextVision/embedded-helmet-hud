/**
 * @file display_hal.cpp
 * Implementation of the TFT_eSPI + LVGL 8.x hardware abstraction layer.
 */
#include "display_hal.hpp"

#include <Arduino.h>
#include <TFT_eSPI.h>

namespace {

TFT_eSPI tft = TFT_eSPI();

#if defined(TFT_BL) && (TFT_BL >= 0)
constexpr uint8_t kBacklightChannel = 4; // Channels 0..3 are owned by eyes_hal.
constexpr uint32_t kBacklightFreqHz = 5000;
constexpr uint8_t kBacklightBits = 8;
constexpr uint8_t kDefaultBacklight = 242; // ~95%
int16_t g_last_backlight = -1;
#endif

/*--------------------------------------------------------------------------
 * LVGL draw buffer
 *
 * Static allocation (requirement 6): 240 * 27 pixels * 2 bytes = 12,960 bytes
 * in .bss — exact divisor of 135 (5 chunks per frame), well under the 32,768
 * pixel DMA limit, and small enough for internal SRAM double buffering.
 *------------------------------------------------------------------------*/
constexpr int kBufLines = 27;
constexpr int kBufPixels = display_hal::kWidth * kBufLines;
constexpr size_t kBufBytes = kBufPixels * sizeof(lv_color_t);

static lv_color_t draw_buf_1[kBufPixels];                       /* primary  */
static lv_color_t draw_buf_2[kBufPixels];                       /* secondary (double buffer) */

lv_disp_draw_buf_t draw_buf;
lv_disp_drv_t disp_drv;

/**
 * LVGL → panel flush callback.
 *
 * Single-swap pipeline (the fix for the “cyan renders as green” bug):
 *   - LV_COLOR_16_SWAP=0, so LVGL fills the draw buffer with NATIVE
 *     little-endian RGB565 words (high byte = R5G3, low byte = G3B5).
 *   - tft.setSwapBytes(true) (see init()) makes pushImage()/pushPixels()
 *     swap each word ONCE on the way out, producing the big-endian byte
 *     order the ST7789 expects on the SPI wire.
 *
 * Exactly one swap, applied at the TFT layer — unambiguous. The previous
 * setup had LV_COLOR_16_SWAP=1 (LVGL pre-swap) AND setSwapBytes(true)
 * (TFT swap); the two swaps cancelled, raw little-endian reached the panel,
 * and the ST7789 mis-parsed the RGB565 bit fields: the 6-bit green field
 * landed roughly in place while the 5-bit R/B fields shifted out of
 * alignment, so cyan (#00E5FF) came out green. The SDL emulator was always
 * correct because it reads colors via lv_color_to32 (struct bit fields,
 * byte-order independent).
 */
void flush_cb(lv_disp_drv_t * /*drv*/, const lv_area_t *area, lv_color_t *color_p)
{
    const int32_t w = area->x2 - area->x1 + 1;
    const int32_t h = area->y2 - area->y1 + 1;

    tft.pushImage(area->x1, area->y1, w, h, reinterpret_cast<const uint16_t *>(color_p));

    /* Tell LVGL the pixels are on the wire and it may reuse the buffer. */
    lv_disp_flush_ready(&disp_drv);
}

} // namespace

namespace display_hal {

void init()
{
    /*--- 1. Panel ---*/
    tft.init();
    tft.setRotation(1);          /* landscape 240x135 */
    tft.setTextWrap(true);

    /* REQUIRED for correct colors: LV_COLOR_16_SWAP=0 means LVGL fills the
     * draw buffer with native little-endian RGB565; setSwapBytes(true) makes
     * TFT_eSPI apply the single byte swap on push, yielding the big-endian
     * byte order ST7789 expects on the SPI wire. See flush_cb for the full
     * single-swap rationale (and why the previous double-swap made cyan
     * render green). */
    tft.setSwapBytes(true);

    tft.fillScreen(TFT_BLACK);

    /*--- 2. Hardware mirroring for the optical lens ---
     * Preserved verbatim from the original sketch. MUST run after tft.init()
     * because init programs its own MADCTL value for rotation 1.
     * Active setup uses ST7789_DRIVER (not ST7789_2_DRIVER). Pins, SPI clock
     * and fonts live in include/mask/boards/tft_setup_*.h, which platformio.ini
     * force-includes into the library build (USER_SETUP_LOADED). If colors come
     * out inverted on-device, toggle TFT_INVERSION_ON/OFF there.
     */
    tft.writecommand(0x36);                              /* MADCTL */
    /* MY=0, MX=1, MV=1 (landscape + optical-lens mirroring, preserved
     * verbatim from the original sketch), PLUS ML=1<<3 = BGR pixel order:
     * this panel is physically wired BGR. Without bit 3 the ST7789 reads
     * RGB order, swapping red and blue channels — cyan (#00E5FF, R0 G229
     * B255) renders as yellow (R255 G229 B0). Verified empirically after the
     * byte-swap fix left channels intact but R/B exchanged. */
    tft.writedata(0 << 7 | 1 << 6 | 1 << 5 | 1 << 3);     /* MY=0 MX=1 MV=1 BGR */

    /* Do not call tft.initDMA() on ST7789 when TFT_CS < 0 (CS tied to GND):
     * spi_bus_initialize() resets SPI2 and glitches SCLK after tft.init(),
     * permanently bit-shifting the ST7789 SPI framing. */

    /*--- 3. LVGL core + display registration ---*/
    lv_init();                               /* MUST run before anything else in LVGL */

    lv_disp_draw_buf_init(&draw_buf, draw_buf_1, draw_buf_2, kBufPixels);

    lv_disp_drv_init(&disp_drv);
    disp_drv.hor_res  = display_hal::kWidth;
    disp_drv.ver_res  = display_hal::kHeight;
    disp_drv.draw_buf = &draw_buf;
    disp_drv.flush_cb = flush_cb;
    /* Anti-aliasing ON: the reticle uses 1px arcs at partial opacity (the
     * inner ghost ring is 1px cyan @ 50% opa). With AA off, a half-opaque 1px
     * arc renders as sparse scattered pixels on the panel's pixel grid and is
     * effectively invisible through the beam-splitter — the SDL simulator
     * (AA on by default) showed it, hardware did not. AA fixes the root cause
     * so the HUD renders identically on both targets. The 240x135 panel is
     * small enough that the per-frame AA cost is affordable.
     * (LV_COLOR_SCREEN_TRANSP stays 0 — full alpha-blending of the whole
     *  framebuffer isn't needed, only per-pixel AA coverage.) */
    disp_drv.antialiasing = 1;
    disp_drv.rotated  = LV_DISP_ROT_NONE;
    lv_disp_drv_register(&disp_drv);

#if defined(TFT_BL) && (TFT_BL >= 0)
    ledcSetup(kBacklightChannel, kBacklightFreqHz, kBacklightBits);
    ledcAttachPin(TFT_BL, kBacklightChannel);
    set_backlight(kDefaultBacklight);
#endif
}

void set_backlight(uint8_t level)
{
#if defined(TFT_BL) && (TFT_BL >= 0)
    if (g_last_backlight == static_cast<int16_t>(level)) {
        return;
    }
    g_last_backlight = static_cast<int16_t>(level);
#if defined(TFT_BACKLIGHT_ON) && (TFT_BACKLIGHT_ON == LOW)
    ledcWrite(kBacklightChannel, static_cast<uint8_t>(255 - level));
#else
    ledcWrite(kBacklightChannel, level);
#endif
#else
    (void)level;
#endif
}

} // namespace display_hal
