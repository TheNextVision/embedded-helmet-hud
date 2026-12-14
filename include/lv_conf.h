/**
 * @file lv_conf.h
 * Minimal LVGL 8.x configuration for the Iron Man HUD.
 *
 * PlatformIO resolves `#include "lvgl.h"` → the lvgl library, which then
 * includes THIS file (found via the project's include/ search path).
 *
 * Only the settings that matter for this project are listed; everything not
 * mentioned keeps the library default (see lv_conf_template.h in the lvgl
 * repo for the full annotated set).
 */

/* clang-format off */
#if 1 /* Set to 1 to enable content */
#ifndef LV_CONF_H
#define LV_CONF_H

#include <stdint.h>

/*====================
   COLOR SETTINGS
 *====================*/

/** Color depth: 16-bit RGB565 — matches TFT_eSPI's native format. */
#define LV_COLOR_DEPTH 16

/** Do NOT byte-swap RGB565 words inside LVGL.
 *
 *  The byte swap is applied EXACTLY ONCE, at the TFT_eSPI layer, by
 *  `tft.setSwapBytes(true)` in display_hal.cpp. This is the unambiguous
 *  single-swap pipeline:
 *    LVGL stores native little-endian RGB565  →  TFT_eSPI swaps once on
 *    push  →  big-endian byte order on the SPI wire (what ST7789 expects).
 *
 *  DO NOT set this to 1 together with setSwapBytes(true): the two swaps
 *  cancel, raw little-endian goes on the wire, and the ST7789 mis-parses the
 *  bit fields — observed symptom: cyan (#00E5FF) renders as green, because
 *  the 6-bit green field lands roughly in place while the 5-bit R/B fields
 *  shift out of alignment. (The SDL emulator is unaffected: it reads colors
 *  via lv_color_to32, which uses the struct bit fields, not byte order.)
 */
#define LV_COLOR_16_SWAP 0

/** Enable more complex mixing for anti-aliased arcs (uses 4x memory for the
 *  draw buffer during arc draws). Keep 0 on the ESP32's tight RAM budget. */
#define LV_COLOR_SCREEN_TRANSP 0

/** Color images (unchanged default). */
#define LV_COLOR_CHROMA_KEY lv_color_hex(0x00ff00)

/*====================
   MEMORY SETTINGS
 *====================*/

/** LV_MEM_CUSTOM 0 → use LVGL's built-in static allocator.
 *  8 KB is sufficient when rendering the HUD into a single static lv_canvas
 *  buffer, keeping classic ESP32 .dram0.bss within limits. */
#define LV_MEM_CUSTOM 0
#define LV_MEM_SIZE (8U * 1024U) /**< bytes for the built-in allocator */
#define LV_MEM_ADR 0              /**< 0 = static buffer inside LVGL */

/** Default GC behavior — leave at defaults for 8.x. */
#define LV_GC_INCLUDE "lvgl/src/core/lv_gc.h"

/*====================
   HAL SETTINGS
 *====================*/

/** Default display refresh period (ms). The flush callback pushes over SPI at
 *  40 MHz; 16 ms (~60 FPS target) is a good pace and lets lv_timer_handler
 *  interleave with game logic. */
#define LV_DISP_DEF_REFR_PERIOD 16

/** Default input device read period (ms). No touch on this build. */
#define LV_INDEV_DEF_READ_PERIOD 30

/** Dots per inch (used by widgets to compute sizes in mm). 130 DPI is close
 *  enough for the 1.14" 240x135 panel. */
#define LV_DPI_DEF 130

/*====================
   FEATURE CONFIGURATION
 *====================*/

/*--- Drawing ---*/
#define LV_DRAW_COMPLEX 1          /**< Needed for arcs with rounded ends. */
#define LV_SHADOW_CACHE_SIZE 0     /**< No shadows in this UI. */
#define LV_CIRCLE_CACHE_SIZE 4

/*--- GPU ---*/
#define LV_USE_GPU_STM32_DMA2D 0
#define LV_USE_GPU_SDL 0
#define LV_USE_PXP 0
#define LV_USE_VGLITE 0

/*--- Logging ---*/
#define LV_USE_LOG 0
#define LV_LOG_PRINTF 0

/*--- Misc ---*/
#define LV_USE_PERF_MONITOR 0      /**< Set 1 to overlay FPS/CPU in a corner. */
#define LV_USE_MEM_MONITOR 0
#define LV_USE_USER_DATA 1
#define LV_ATTRIBUTE_MEM_ALIGN
#define LV_USE_BIDI 0
#define LV_USE_ARABIC_PERSIAN_CHARS 0

/*====================
   WIDGETS
 *====================*/

/** Only compile the widgets this UI actually uses — saves flash/RAM. */
#define LV_USE_ARC 1               /**< HUD targeting ring + scanner arc. */
#define LV_USE_LABEL 1             /**< Distance readout + SYS.ACTV label. */
#define LV_USE_BTN 0
#define LV_USE_BAR 1               /**< Left/right flank bars (TOF meter). */
#define LV_USE_SLIDER 0
#define LV_USE_CHECKBOX 0
#define LV_USE_SWITCH 0
#define LV_USE_DROPDOWN 0
#define LV_USE_ROLLER 0
#define LV_USE_TEXTAREA 0
#define LV_USE_KEYBOARD 0
#define LV_USE_LIST 0
#define LV_USE_LINE 1             /**< Minimal center crosshair. */
#define LV_USE_SPINNER 0
#define LV_USE_LED 0
#define LV_USE_CHART 0
#define LV_USE_METER 0
#define LV_USE_MSGBOX 0
#define LV_USE_SPAN 0
#define LV_USE_SPINBOX 0
#define LV_USE_TABVIEW 0
#define LV_USE_TILEVIEW 0
#define LV_USE_TABLE 0
#define LV_USE_WIN 0
#define LV_USE_COLORWHEEL 0
#define LV_USE_IMGBTN 0
#define LV_USE_ANIMIMG 0
#define LV_USE_CALENDAR 0
#define LV_USE_CANVAS 1

/*====================
   FONTS
 *====================*/

/** Montserrat is LVGL's built-in font family. 14 px is the default and reads
 *  well on the 240x135 panel; enable one more size if the HUD needs a big
 *  number readout later. */
#define LV_FONT_MONTSERRAT_10 1             /**< HUD micro-labels (J.A.R.V.I.S. look). */
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_16 0
#define LV_FONT_MONTSERRAT_20 0
#define LV_FONT_MONTSERRAT_28 0
#define LV_FONT_MONTSERRAT_48 0

#define LV_FONT_DEFAULT &lv_font_montserrat_10

#define LV_FONT_SIMSUN_16_CJK 0
#define LV_FONT_UNSCII_8 0
#define LV_FONT_CUSTOM_DECLARE

/** Enable the font fallback chain (not needed with a single font). */
#define LV_USE_FONT_COMPRESSED 0
#define LV_USE_FONT_SUBPX 0
#define LV_FONT_SUBPX_BPP 0

/*====================
   TEXT
 *====================*/

#define LV_TXT_ENC LV_TXT_ENC_UTF8
#define LV_TXT_BREAK_CHARS " ,.;:-_"
#define LV_TXT_LINE_BREAK_LONG_LEN 0

/*====================
   OTHERS
 *====================*/

/** Grid/Flex layout — the HUD positions widgets absolutely, so skip them.
 *  LV_USE_MENU (default ON in lvgl 8.4) requires flex, so it must be off
 *  too or lv_menu.c fails to compile. */
#define LV_USE_FLEX 0
#define LV_USE_GRID 0
#define LV_USE_MENU 0

/** File system — no images loaded from disk. */
#define LV_USE_FS_STDIO 0
#define LV_USE_FS_POSIX 0
#define LV_USE_FS_WIN32 0
#define LV_USE_FS_FATFS 0

/** Not needed: no PC simulator on-device. */
#define LV_USE_SDL 0
#define LV_USE_FFMPEG 0

/*=====================
 *  COMPILER SETTINGS
 *====================*/
#define LV_ATTRIBUTE_LARGE_CONST
#define LV_ATTRIBUTE_TICK_INC
#define LV_ATTRIBUTE_TASK_HANDLER
#define LV_ATTRIBUTE_FLUSH_READY
#define LV_TICK_CUSTOM 0
/* Use Arduino millis() for the tick instead of LVGL's own counter:
 * #define LV_TICK_CUSTOM 1
 * #define LV_TICK_CUSTOM_INCLUDE "Arduino.h"
 * #define LV_TICK_CUSTOM_SYS_TIME_EXPR (millis())
 * main.cpp drives lv_tick_inc() manually instead, so both stay consistent. */

#endif /* LV_CONF_H */
#endif /*End of Preamble*/
