/**
 * @file hud_status.hpp
 * WP11 Mark 46 subsystem status rules and cluster geometry.
 *
 * Pure C++11, no LVGL dependency. The Design Lab mirrors these constants in
 * STATUS_SYM and the same classify/tone rules; test/status_native.cpp and the
 * labparity fixture compare both sides so a threshold or colour policy cannot
 * drift silently.
 *
 * Inputs are already available in HudInput: imu_available, ToF range and the
 * shared proximity latch, wifi_clients, eye_on and clock_valid. No new sensor
 * plumbing is added here.
 */
#pragma once

#include <cstdint>

namespace hud_status {

enum class State : uint8_t { Ok, Degraded, Fault };
enum class Tone : uint8_t { Cyan, Amber, Red, DimBlue, DimCyan };
enum class Channel : uint8_t { Imu, Tof, Ap, Eyes, Clock };

// Single source for the status tone colours, in Tone order.
constexpr uint32_t kToneRgb[5] = {
    0x00E5FFU, 0xFF6A00U, 0xFF1A1AU, 0x0044AAU, 0x007A99U};

// The proximity latch that makes ToF a fault, shared by both renderers.
constexpr int kProxEnterMm = 300;
constexpr int kProxExitMm = 320;

constexpr int kHexCount = 5;
constexpr int kHexX[kHexCount] = {34, 49, 30, 45, 60};
constexpr int kHexY[kHexCount] = {108, 108, 122, 122, 122};
constexpr float kHexRadiusPx = 6.0f;
constexpr char kLetters[kHexCount] = {'I', 'T', 'A', 'E', 'C'};
// Single 3 x 5 glyph, centred on the hex centre.
constexpr int kLetterOffsetY = -2;

// Boot reveal: smoothstep start = 0.54 + i * 0.045, span 0.16; each hex slides
// 18 px right and 14 px down from its final position while it fades in.
constexpr float kRevealStart = 0.54f;
constexpr float kRevealStep = 0.045f;
constexpr float kRevealSpan = 0.16f;
constexpr float kRevealSlideXPx = 18.0f;
constexpr float kRevealSlideYPx = 14.0f;

// Clock not synced: 1 Hz square blink (500 ms on, 500 ms off).
constexpr uint32_t kClockBlinkHalfMs = 500;

struct Snapshot {
    State imu;
    State tof;
    State ap;
    State eyes;
    State clock;
};

inline float clamp01(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

inline float smoothstep(float edge0, float edge1, float x)
{
    const float t = clamp01((x - edge0) / (edge1 - edge0));
    return t * t * (3.0f - 2.0f * t);
}

inline float reveal(int index, float boot_p)
{
    const float start = kRevealStart + static_cast<float>(index) * kRevealStep;
    return smoothstep(start, start + kRevealSpan, boot_p);
}

inline Snapshot classify(bool imu_available, bool tof_in_range, bool prox_active,
                         uint8_t wifi_clients, bool eye_on, bool clock_valid)
{
    Snapshot s;
    s.imu = imu_available ? State::Ok : State::Fault;
    s.tof = prox_active ? State::Fault
                        : (tof_in_range ? State::Ok : State::Degraded);
    s.ap = wifi_clients > 0U ? State::Ok : State::Degraded;
    s.eyes = eye_on ? State::Ok : State::Degraded;
    s.clock = clock_valid ? State::Ok : State::Degraded;
    return s;
}

inline Tone tone(Channel channel, State state)
{
    if (state == State::Fault) return Tone::Red;
    if (state == State::Ok) return Tone::Cyan;
    switch (channel) {
        case Channel::Ap: return Tone::DimBlue;
        case Channel::Eyes: return Tone::DimCyan;
        case Channel::Imu:
        case Channel::Tof:
        case Channel::Clock:
        default: return Tone::Amber;
    }
}

inline bool clock_visible(uint32_t now_ms)
{
    return ((now_ms / kClockBlinkHalfMs) & 1U) == 0U;
}

} // namespace hud_status
