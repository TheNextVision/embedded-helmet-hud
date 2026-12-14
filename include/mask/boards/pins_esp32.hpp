/**
 * @file pins_esp32.hpp
 * Eye-lighting pins for the classic ESP32 mask controller.
 *
 * Display pins are NOT here; they live in tft_setup_esp32.h, which
 * platformio.ini force-includes (MOSI 23, SCLK 18, DC 16, RST 17, CS tied low).
 *
 * PROVISIONAL: chosen to avoid the display pins, the SPI flash pins (6..11),
 * the input-only pins (34..39) and the strapping pins (0/2/12/15).
 */
#pragma once

#include <cstdint>

namespace pins {

constexpr uint8_t kEyeR = 4;
constexpr uint8_t kEyeG = 5;
constexpr uint8_t kEyeB = 13;
constexpr uint8_t kEyeW = 14;

// Output polarity of the driver stage:
//   true  -> NPN transistor / N-channel MOSFET, low side (GPIO high = LED on)
//   false -> PNP transistor / P-channel MOSFET, high side (GPIO low = LED on)
constexpr bool kEyeActiveHigh = true;

} // namespace pins
