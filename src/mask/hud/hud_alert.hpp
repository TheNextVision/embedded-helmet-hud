/**
 * @file hud_alert.hpp
 * Pure alert-stack rules for the HUD.
 *
 * The firmware and the Design Lab share this table: four queue slots, one
 * highest-priority Master Caution, latched warnings, edge-triggered sensor
 * monitors, and the 120 ms grow / 18 ms type / 2 Hz warning-border timing.
 * No LVGL, Arduino or TFT_eSPI types belong here.
 */
#pragma once

#include "hud_types.hpp"

#include <cstdint>
#include <cstring>

namespace hud_alert {

constexpr int kCapacity = 4;
constexpr int kTextLen = 40;

// An Info or Caution alert clears itself after 3.5 s. A Warning has an
// until_ms of 0 and stays in the queue until ack_alerts() clears it.
constexpr uint32_t kDurationMs = 3500;
constexpr uint32_t kGrowMs = 120;
constexpr uint32_t kTypeMs = 18;
constexpr uint32_t kWarningBorderMs = 3000;
constexpr uint32_t kBorderHalfMs = 250; // 2 Hz on/off
constexpr int kBoxY = 106;
constexpr int kBoxH = 19;
constexpr int kStartW = 8;
constexpr int kFullW = 224;

// Monitor thresholds. The exit values are deliberately wider than the entry
// values so a value that sits on a limit cannot respawn an alert every frame.
constexpr float kTempEnterC = 50.0f;
constexpr float kTempExitC = 47.0f;
constexpr uint8_t kFpsEnter = 20;
constexpr uint8_t kFpsExit = 25;
constexpr uint32_t kFpsHoldMs = 2000;
constexpr uint16_t kPsramEnterKb = 512;
constexpr uint16_t kPsramExitKb = 640;

constexpr char kTextImuLost[] = "IMU LOST";
constexpr char kTextTempHigh[] = "IMU TEMP HIGH";
constexpr char kTextLowFps[] = "LOW FRAME RATE";
constexpr char kTextPsramLow[] = "PSRAM LOW";
constexpr char kTextWifiJoined[] = "WIFI CLIENT JOINED";
constexpr char kTextWifiLeft[] = "WIFI CLIENT LEFT";

struct Alert {
    char text[kTextLen];
    hud_ui::AlertLevel level;
    uint32_t start_ms;
    uint32_t until_ms; // 0 while latched
    bool latched;
};

struct Stack {
    Alert items[kCapacity];
    uint8_t count;
};

struct MonitorState {
    bool imu_ok;
    bool imu_seen;
    bool temp;
    bool fps;
    bool psram;
    bool fps_timing;
    uint8_t wifi_clients;
    uint32_t fps_low_since;
};

inline int rank(hud_ui::AlertLevel level)
{
    return static_cast<int>(level);
}

inline const char *level_name(hud_ui::AlertLevel level)
{
    switch (level) {
        case hud_ui::AlertLevel::Info: return "info";
        case hud_ui::AlertLevel::Caution: return "caution";
        case hud_ui::AlertLevel::Warning: return "warning";
        default: return "?";
    }
}

inline const char *header(hud_ui::AlertLevel level)
{
    switch (level) {
        case hud_ui::AlertLevel::Caution: return "CAUTION";
        case hud_ui::AlertLevel::Warning: return "WARNING";
        default: return "J.A.R.V.I.S. // MSG";
    }
}

inline uint32_t level_rgb(hud_ui::AlertLevel level)
{
    switch (level) {
        case hud_ui::AlertLevel::Caution: return 0xFF6A00U;
        case hud_ui::AlertLevel::Warning: return 0xFF1A1AU;
        default: return 0x00E5FFU;
    }
}

inline void reset(Stack &stack)
{
    stack.count = 0;
}

inline void reset_monitors(MonitorState &m)
{
    // The first sample establishes the edge baseline. A device that boots with
    // no IMU must not raise a Warning until the IMU was seen healthy first.
    m.imu_ok = true;
    m.imu_seen = false;
    m.temp = false;
    m.fps = false;
    m.psram = false;
    m.fps_timing = false;
    m.wifi_clients = 0;
    m.fps_low_since = 0;
}

inline int count(const Stack &stack)
{
    return static_cast<int>(stack.count);
}

inline bool push(Stack &stack, const char *text, hud_ui::AlertLevel level,
                 uint32_t now_ms)
{
    if (!text || text[0] == '\0') return false;

    Alert a{};
    std::strncpy(a.text, text, kTextLen - 1);
    a.text[kTextLen - 1] = '\0';
    a.level = level;
    a.start_ms = now_ms;
    a.latched = (level == hud_ui::AlertLevel::Warning);
    a.until_ms = a.latched ? 0U : now_ms + kDurationMs;

    if (stack.count < static_cast<uint8_t>(kCapacity)) {
        stack.items[stack.count++] = a;
        return true;
    }

    // Full: a latched Warning is never silently discarded. A new alert may
    // replace the oldest non-latched entry at or below its own level; if every
    // slot is latched, the new message is refused until an ack frees a slot.
    int victim = -1;
    int victim_rank = 0;
    const int new_rank = rank(level);
    for (int i = 0; i < kCapacity; ++i) {
        if (stack.items[i].latched) continue;
        const int r = rank(stack.items[i].level);
        if (r > new_rank) continue;
        if (victim < 0 || r < victim_rank) {
            victim = i;
            victim_rank = r;
        }
    }
    if (victim < 0) return false;
    for (int j = victim; j < kCapacity - 1; ++j) stack.items[j] = stack.items[j + 1];
    stack.items[kCapacity - 1] = a;
    return true;
}

inline void expire(Stack &stack, uint32_t now_ms)
{
    int out = 0;
    for (int i = 0; i < stack.count; ++i) {
        const Alert &a = stack.items[i];
        if (a.latched || now_ms < a.until_ms) {
            if (out != i) stack.items[out] = a;
            ++out;
        }
    }
    stack.count = static_cast<uint8_t>(out);
}

inline const Alert *top(const Stack &stack);

inline int ack(Stack &stack)
{
    // Acknowledge only the warning the user can see (the highest-priority, newest
    // warning). Hidden +N warnings stay latched until they become visible and
    // are acknowledged in turn; timed Info/Caution entries are never acked.
    const Alert *visible = top(stack);
    if (!visible || visible->level != hud_ui::AlertLevel::Warning) return 0;
    int victim = -1;
    for (int i = 0; i < stack.count; ++i) {
        if (&stack.items[i] == visible) {
            victim = i;
            break;
        }
    }
    if (victim < 0) return 0;
    for (int j = victim; j < stack.count - 1; ++j) stack.items[j] = stack.items[j + 1];
    --stack.count;
    return 1;
}

// Remove the visible alert with a shake. A timed Info/Caution entry is
// dismissed directly; a visible locked Warning uses the latch-safe ack path so
// hidden +N warnings are not discarded. Returns 1 when an entry was removed.
inline int dismiss(Stack &stack)
{
    const Alert *visible = top(stack);
    if (!visible) return 0;
    if (visible->level == hud_ui::AlertLevel::Warning) return ack(stack);
    int victim = -1;
    for (int i = 0; i < stack.count; ++i) {
        if (&stack.items[i] == visible) {
            victim = i;
            break;
        }
    }
    if (victim < 0) return 0;
    for (int j = victim; j < stack.count - 1; ++j) stack.items[j] = stack.items[j + 1];
    --stack.count;
    return 1;
}

// Highest outstanding level, newest first among equal levels. Returns -1 when
// the queue is empty; the value matches hud_ui::AlertLevel otherwise.
inline int master_level(const Stack &stack)
{
    int best = -1;
    uint32_t best_start = 0;
    for (int i = 0; i < stack.count; ++i) {
        const Alert &a = stack.items[i];
        const int r = rank(a.level);
        if (best < 0 || r > best || (r == best && a.start_ms >= best_start)) {
            best = r;
            best_start = a.start_ms;
        }
    }
    return best;
}

inline const Alert *top(const Stack &stack)
{
    const Alert *best = nullptr;
    for (int i = 0; i < stack.count; ++i) {
        const Alert &a = stack.items[i];
        if (!best || rank(a.level) > rank(best->level) ||
            (rank(a.level) == rank(best->level) && a.start_ms >= best->start_ms)) {
            best = &a;
        }
    }
    return best;
}

inline float grow_progress(uint32_t start_ms, uint32_t now_ms)
{
    if (now_ms <= start_ms) return 0.0f;
    const uint32_t elapsed = now_ms - start_ms;
    if (elapsed >= kGrowMs) return 1.0f;
    return static_cast<float>(elapsed) / static_cast<float>(kGrowMs);
}

inline int grow_width(uint32_t start_ms, uint32_t now_ms)
{
    const float p = grow_progress(start_ms, now_ms);
    const float inv = 1.0f - p;
    const float eased = 1.0f - inv * inv * inv; // ease_out_cubic
    return kStartW + static_cast<int>(static_cast<float>(kFullW - kStartW) * eased);
}

inline int typed_chars(uint32_t start_ms, uint32_t now_ms, int len)
{
    if (len <= 0) return 0;
    const uint32_t type_start = start_ms + kGrowMs;
    if (now_ms < type_start) return 0;
    const uint32_t typed = (now_ms - type_start) / kTypeMs;
    return typed >= static_cast<uint32_t>(len) ? len : static_cast<int>(typed);
}

inline bool warning_border(const Stack &stack, uint32_t now_ms)
{
    bool any = false;
    uint32_t newest = 0;
    for (int i = 0; i < stack.count; ++i) {
        const Alert &a = stack.items[i];
        if (a.level != hud_ui::AlertLevel::Warning) continue;
        if (now_ms < a.start_ms || now_ms - a.start_ms >= kWarningBorderMs) continue;
        if (!any || a.start_ms >= newest) {
            any = true;
            newest = a.start_ms;
        }
    }
    if (!any) return false;
    return ((now_ms / kBorderHalfMs) & 1U) == 0U;
}

inline void monitor(Stack &stack, MonitorState &m, const hud_ui::HudInput &in,
                    uint32_t now_ms)
{
    // IMU: exactly one latched Warning per true -> false edge. The first sample
    // only establishes the baseline, so a boot without an IMU is not a loss.
    if (m.imu_seen && m.imu_ok && !in.imu_available) {
        push(stack, kTextImuLost, hud_ui::AlertLevel::Warning, now_ms);
    }
    m.imu_seen = true;
    m.imu_ok = in.imu_available;

    // Temperature: Caution on entry above 50 C, re-armed only below 47 C.
    if (!m.temp && in.temp_c > kTempEnterC) {
        push(stack, kTextTempHigh, hud_ui::AlertLevel::Caution, now_ms);
        m.temp = true;
    } else if (m.temp && in.temp_c < kTempExitC) {
        m.temp = false;
    }

    // FPS: below 20 for two seconds, re-armed only at 25 or more.
    if (in.fps < kFpsEnter) {
        if (!m.fps_timing) {
            m.fps_timing = true;
            m.fps_low_since = now_ms;
        }
        if (!m.fps && now_ms - m.fps_low_since >= kFpsHoldMs) {
            push(stack, kTextLowFps, hud_ui::AlertLevel::Caution, now_ms);
            m.fps = true;
        }
    } else {
        // The 2 s hold is continuous: any sample at 20 fps or more starts the
        // hold over. The 25 fps exit only re-arms the Caution after it fired.
        m.fps_timing = false;
        m.fps_low_since = 0;
        if (in.fps >= kFpsExit) m.fps = false;
    }

    // PSRAM: 0 means "not present" and must not raise a low-memory caution.
    const bool psram_low = in.free_psram_kb > 0U && in.free_psram_kb < kPsramEnterKb;
    if (!m.psram && psram_low) {
        push(stack, kTextPsramLow, hud_ui::AlertLevel::Caution, now_ms);
        m.psram = true;
    } else if (m.psram && in.free_psram_kb >= kPsramExitKb) {
        m.psram = false;
    }

    // Wi-Fi: compare the client count, not just zero/non-zero, so a second
    // client joining or one of two leaving is an edge too.
    if (in.wifi_clients != m.wifi_clients) {
        push(stack, in.wifi_clients > m.wifi_clients ? kTextWifiJoined : kTextWifiLeft,
             hud_ui::AlertLevel::Info, now_ms);
        m.wifi_clients = in.wifi_clients;
    }
}

} // namespace hud_alert
