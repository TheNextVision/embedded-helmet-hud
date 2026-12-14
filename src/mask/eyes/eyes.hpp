#pragma once
#include <cstdint>
#include "eyes_sequence_generated.hpp"
namespace eyes {
struct Color { uint8_t r, g, b, w; };
struct State {
    Color color;
    uint8_t brightness;
    bool on;
    bool startupFlicker;
    uint32_t startupElapsedMs;
    bool otaIndicator;
    uint32_t otaPhaseMs;
};
void init();
void set_color(Color color);
void set_brightness(uint8_t level);
void set_startup_flicker(bool enabled);
// Only the OFF -> ON transition starts the optional, finite startup sequence.
void set_power(bool on, uint32_t now);
// Temporary transfer indicator; preserves the user's power, colour and brightness.
void set_ota_indicator(bool active);
State state(uint32_t now);
void update(uint32_t now);
}
