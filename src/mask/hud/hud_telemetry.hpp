/**
 * @file hud_telemetry.hpp
 * Pure frame-time and Suit Core telemetry geometry.
 *
 * No Arduino, LVGL or hardware headers: hud_ui.cpp, main.cpp and the host
 * tests share the same 44-sample rolling window and pixel mapping. A sample
 * is valid only when the caller measured it; zero is a real frame time, so
 * validity is a separate flag rather than a magic value.
 */
#pragma once

#include <cstdint>

namespace hud_ui {

constexpr uint8_t kFrameSparkSamples = 44;
constexpr uint16_t kFrameSparkMaxMs = 40;
constexpr uint16_t kFrameSparkRefMs = 33; // 30 FPS reference line.

// Suit Core 240 x 135 geometry. The oscilloscope ends at y = 68, the
// sparkline uses y 69..75 and the five 3x5 text lines start at y = 76 with
// one blank pixel between glyph rows (6 px pitch). Row 5 ends at y = 104,
// two pixels above the y = 106 alert box, so no telemetry collides with an
// alert or Master Caution.
constexpr int kSuitOscX = 124;
constexpr int kSuitOscY = 24;
constexpr int kSuitOscW = 104;
constexpr int kSuitOscH = 44;
constexpr int kSuitSparkX = 128;
constexpr int kSuitSparkY = 69;
constexpr int kSuitSparkH = 7;
constexpr int kSuitSparkStep = 2; // 44 samples span x 128..214.
constexpr int kSuitTextX = 128;
constexpr int kSuitTextY = 76;
constexpr int kSuitTextPitch = 6;
constexpr int kSuitTextLines = 5;
constexpr int kSuitAlertY = 106;

// Compile-time proof that the reflow cannot overlap the alert band.
static_assert(kSuitOscY + kSuitOscH == 68, "Suit Core oscilloscope must end at y=68");
static_assert(kSuitSparkY >= kSuitOscY + kSuitOscH + 1, "sparkline needs a gap below the scope");
static_assert(kSuitSparkY + kSuitSparkH <= kSuitTextY, "sparkline must end above the text block");
static_assert(kSuitTextY + (kSuitTextLines - 1) * kSuitTextPitch + 5 <= kSuitAlertY,
              "Suit Core telemetry must stay above the alert box");

inline int suit_text_y(int line)
{
    return kSuitTextY + line * kSuitTextPitch;
}

/** Convert measured microseconds to a clamped whole millisecond. */
inline uint16_t frame_time_ms_from_us(uint32_t us)
{
    // Split the round-up so a near-4.29 s duration cannot wrap at UINT32_MAX.
    const uint32_t ms = us / 1000U + ((us % 1000U) != 0U ? 1U : 0U);
    return static_cast<uint16_t>(ms > 65535U ? 65535U : ms);
}

/** Pixel row for a frame time; -1 means no sample. 40 ms maps to the top. */
inline int frame_spark_y(uint16_t ms, bool valid,
                         int top = kSuitSparkY, int height = kSuitSparkH)
{
    if (!valid || height <= 0) return -1;
    uint32_t value = ms;
    if (value > kFrameSparkMaxMs) value = kFrameSparkMaxMs;
    const uint32_t span = static_cast<uint32_t>(height - 1);
    const uint32_t offset = (value * span + kFrameSparkMaxMs / 2U) / kFrameSparkMaxMs;
    return top + height - 1 - static_cast<int>(offset);
}

/** Ring buffer of 44 frame times, oldest first through sample(). */
struct FrameTimeWindow {
    uint16_t samples[kFrameSparkSamples];
    bool valid[kFrameSparkSamples];
    uint8_t count;
    uint8_t head;

    FrameTimeWindow() : samples(), valid(), count(0), head(0) {}

    void reset()
    {
        count = 0;
        head = 0;
        for (uint8_t i = 0; i < kFrameSparkSamples; ++i) {
            samples[i] = 0;
            valid[i] = false;
        }
    }

    void push(uint16_t ms, bool ok)
    {
        samples[head] = ms;
        valid[head] = ok;
        head = static_cast<uint8_t>((head + 1U) % kFrameSparkSamples);
        if (count < kFrameSparkSamples) ++count;
    }

    uint8_t start() const
    {
        return static_cast<uint8_t>((head + kFrameSparkSamples - count) % kFrameSparkSamples);
    }

    uint16_t sample(uint8_t i) const
    {
        if (i >= count) return 0;
        return samples[(start() + i) % kFrameSparkSamples];
    }

    bool sample_valid(uint8_t i) const
    {
        if (i >= count) return false;
        return valid[(start() + i) % kFrameSparkSamples];
    }
};

} // namespace hud_ui
