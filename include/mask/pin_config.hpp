/**
 * @file pin_config.hpp
 * Board selection and central pin assignment for the mask controller.
 *
 * The environment in platformio.ini defines exactly one MASK_BOARD_* macro and
 * includes the matching pin header from include/mask/boards/. Display pins stay
 * in the board's TFT_eSPI setup file, which platformio.ini force-includes; this
 * header covers the rest (currently the eye lighting).
 *
 * MASK_ENABLE_EYES
 *   1 (default) — the board has enough pins and the eye module is active.
 *   0           — no eye outputs; eyes_hal compiles to a no-op.
 */
#pragma once

#include <cstdint>

#ifndef MASK_ENABLE_EYES
#define MASK_ENABLE_EYES 1
#endif

#if defined(MASK_BOARD_ESP32S3)
#include "mask/boards/pins_esp32s3.hpp"
#elif defined(MASK_BOARD_ESP32)
#include "mask/boards/pins_esp32.hpp"
#elif defined(MASK_BOARD_ESP32C3)
#include "mask/boards/pins_esp32c3.hpp"
#else
#error "Select a board: -DMASK_BOARD_ESP32C3, -DMASK_BOARD_ESP32 or -DMASK_BOARD_ESP32S3 (see platformio.ini)"
#endif

namespace pins {

constexpr bool kHasEyeLighting = (MASK_ENABLE_EYES != 0);

} // namespace pins
