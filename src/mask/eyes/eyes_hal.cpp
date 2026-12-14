/**
 * @file eyes_hal.cpp
 * PWM backend for the eye lighting.
 *
 * ESP32: four shared LEDC signals at 5 kHz / 8 bit. Each GPIO controls the
 * corresponding low-side LED driver stages for both eyes
 * (pins::kEyeActiveHigh). Set that flag to false for PNP/P-channel
 * high-side stages, where a low GPIO turns the LED on.
 *
 * Boards without an assigned eye pin plan build with MASK_ENABLE_EYES=0: the backend becomes
 * a no-op, so the rest of the firmware (HUD, effects) compiles unchanged.
 *
 * PC simulator: no-op backend as well — there are no LEDs, but the effect
 * timing in eyes.cpp still runs.
 */
#include "eyes_hal.hpp"

#ifdef ARDUINO

#include <Arduino.h>

#include "mask/pin_config.hpp"

#if MASK_ENABLE_EYES

namespace {

constexpr uint8_t kPins[eyes_hal::kChannelCount] = {
    pins::kEyeR, pins::kEyeG, pins::kEyeB, pins::kEyeW,
};

constexpr uint32_t kPwmFrequencyHz = 5000;
constexpr uint8_t kPwmResolutionBits = 8;
constexpr uint8_t kDutyOff = pins::kEyeActiveHigh ? 0 : 255;

} // namespace

void eyes_hal::init()
{
    for (uint8_t channel = 0; channel < kChannelCount; ++channel) {
        ledcSetup(channel, kPwmFrequencyHz, kPwmResolutionBits);
        ledcAttachPin(kPins[channel], channel);
        ledcWrite(channel, kDutyOff);
    }
}

void eyes_hal::write(uint8_t channel, uint8_t duty)
{
    if (channel >= kChannelCount) return;
    ledcWrite(channel, pins::kEyeActiveHigh ? duty
                                            : static_cast<uint8_t>(255 - duty));
}

#else // MASK_ENABLE_EYES == 0

void eyes_hal::init() {}
void eyes_hal::write(uint8_t /*channel*/, uint8_t /*duty*/) {}

#endif // MASK_ENABLE_EYES

#else // !ARDUINO → PC simulator

void eyes_hal::init() {}
void eyes_hal::write(uint8_t /*channel*/, uint8_t /*duty*/) {}

#endif // ARDUINO
