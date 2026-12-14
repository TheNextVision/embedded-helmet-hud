/**
 * @file eyes_hal.hpp
 * Low-level PWM backend for the eye lighting.
 *
 * The rest of the firmware only sees eyes.hpp; this interface exists so the
 * effect code compiles unchanged on the PC simulator (no-op backend).
 *
 * Channel order is fixed for every backend:
 *   0..3 = shared R, G, B, W signals for both eyes
 */
#pragma once

#include <cstdint>

namespace eyes_hal {

constexpr uint8_t kChannelCount = 4;

enum Channel : uint8_t {
    Red = 0,
    Green,
    Blue,
    White,
};

/** Configure the PWM outputs and switch all channels off. */
void init();

/** Set one channel's duty cycle (0..255). Out-of-range channels are ignored. */
void write(uint8_t channel, uint8_t duty);

} // namespace eyes_hal
