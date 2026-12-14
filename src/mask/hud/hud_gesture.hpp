/**
 * @file hud_gesture.hpp
 * Head-gesture recognition for the HUD (WP13).
 *
 * Pure C++ header: no Arduino, LVGL or TFT_eSPI types. The firmware and the
 * Design Lab feed the same yaw rate, pitch rate, roll angle and frame time.
 *
 * A nod is one pitch crossing above +60 deg/s and one below -60 deg/s in either
 * order, inside 900 ms, with |yaw| < 40 deg/s. A shake is the same on yaw with
 * |pitch| < 40 deg/s. A tilt-hold is |roll| > 25 deg for 1.2 s while the head
 * rates stay below 20 deg/s. A gesture only re-arms after the rate/angle leaves
 * the trigger band, and a 1.5 s cooldown follows every gesture.
 *
 * Detection is strictly opt-in: with enabled == false the state is cleared and
 * step() returns no action and no visual.
 */
#pragma once

#include <cmath>
#include <cstdint>

namespace hud_gesture {

enum class Action : uint8_t {
    None = 0,
    Nod,
    Shake,
    TiltRight,
    TiltLeft,
};

constexpr float kNodRateDps = 60.0f;
constexpr float kNodYawLimitDps = 40.0f;
constexpr float kCrossWindowS = 0.9f;
constexpr float kRateReleaseDps = 55.0f; // hysteresis below the 60 deg/s trigger
constexpr float kTiltDeg = 25.0f;
constexpr float kTiltReleaseDeg = 20.0f;
constexpr float kTiltHoldS = 1.2f;
constexpr float kTiltRateLimitDps = 20.0f;
constexpr float kCooldownS = 1.5f;

constexpr float kRingS = 0.15f;
constexpr int kArcR = 26;
constexpr int kRingR = 34;

constexpr uint32_t kNodRgb = 0x00E5FFU;
constexpr uint32_t kShakeRgb = 0xFF6A00U;
constexpr uint32_t kTiltRgb = 0xFFFFFFU;

inline const char *action_name(Action action)
{
    switch (action) {
        case Action::Nod: return "nod";
        case Action::Shake: return "shake";
        case Action::TiltRight: return "tiltRight";
        case Action::TiltLeft: return "tiltLeft";
        default: return "none";
    }
}

inline const char *label(Action action)
{
    switch (action) {
        case Action::Nod: return "ACK";
        case Action::Shake: return "DISMISS";
        case Action::TiltRight: return "MODE >";
        case Action::TiltLeft: return "< MODE";
        default: return "";
    }
}

inline uint32_t action_rgb(Action action)
{
    switch (action) {
        case Action::Nod: return kNodRgb;
        case Action::Shake: return kShakeRgb;
        case Action::TiltRight:
        case Action::TiltLeft: return kTiltRgb;
        default: return 0U;
    }
}

inline int8_t action_dir(Action action)
{
    if (action == Action::TiltRight) return 1;
    if (action == Action::TiltLeft) return -1;
    return 0;
}

struct State {
    bool enabled;

    float clock_s;
    float cooldown_s;

    // Edge latches keep a held rate from producing one event per frame.
    bool pitch_pos_armed;
    bool pitch_neg_armed;
    bool yaw_pos_armed;
    bool yaw_neg_armed;

    // The last crossing of each sign, and the first crossing of a gesture.
    bool pitch_pos;
    bool pitch_neg;
    float pitch_pos_s;
    float pitch_neg_s;
    bool yaw_pos;
    bool yaw_neg;
    float yaw_pos_s;
    float yaw_neg_s;
    float nod_start_s;
    float shake_start_s;

    bool tilt_latched;
    float tilt_s;
    int8_t tilt_dir;

    Action ring;
    float ring_start_s;
};

struct Output {
    Action action;
    Action visual;
    float progress;
    float ring; // -1 when no completion ring is active, else 0..1
};

inline void reset(State &s)
{
    s.enabled = false;
    s.clock_s = 0.0f;
    s.cooldown_s = 0.0f;
    s.pitch_pos_armed = true;
    s.pitch_neg_armed = true;
    s.yaw_pos_armed = true;
    s.yaw_neg_armed = true;
    s.pitch_pos = false;
    s.pitch_neg = false;
    s.pitch_pos_s = 0.0f;
    s.pitch_neg_s = 0.0f;
    s.yaw_pos = false;
    s.yaw_neg = false;
    s.yaw_pos_s = 0.0f;
    s.yaw_neg_s = 0.0f;
    s.nod_start_s = -1.0f;
    s.shake_start_s = -1.0f;
    s.tilt_latched = false;
    s.tilt_s = 0.0f;
    s.tilt_dir = 0;
    s.ring = Action::None;
    s.ring_start_s = 0.0f;
}

inline float clamp01(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

inline void clear_crossings(State &s)
{
    s.pitch_pos = false;
    s.pitch_neg = false;
    s.yaw_pos = false;
    s.yaw_neg = false;
    s.nod_start_s = -1.0f;
    s.shake_start_s = -1.0f;
}

inline void rearm_axis(float rate, bool &pos_armed, bool &neg_armed)
{
    if (rate < kRateReleaseDps && rate > -kRateReleaseDps) {
        pos_armed = true;
        neg_armed = true;
    } else if (rate < kRateReleaseDps) {
        pos_armed = true;
    } else if (rate > -kRateReleaseDps) {
        neg_armed = true;
    }
}

inline void expire_crossings(State &s)
{
    if (s.pitch_pos && s.clock_s - s.pitch_pos_s > kCrossWindowS) s.pitch_pos = false;
    if (s.pitch_neg && s.clock_s - s.pitch_neg_s > kCrossWindowS) s.pitch_neg = false;
    if (s.yaw_pos && s.clock_s - s.yaw_pos_s > kCrossWindowS) s.yaw_pos = false;
    if (s.yaw_neg && s.clock_s - s.yaw_neg_s > kCrossWindowS) s.yaw_neg = false;
    if (!s.pitch_pos && !s.pitch_neg) s.nod_start_s = -1.0f;
    if (!s.yaw_pos && !s.yaw_neg) s.shake_start_s = -1.0f;
}

inline Output ring_output(const State &s)
{
    Output out{};
    out.action = Action::None;
    out.visual = Action::None;
    out.progress = 0.0f;
    out.ring = -1.0f;
    if (s.ring == Action::None) return out;
    const float age = s.clock_s - s.ring_start_s;
    if (age >= kRingS) return out;
    out.visual = s.ring;
    out.progress = 1.0f;
    out.ring = clamp01(age / kRingS);
    return out;
}

inline Output step(State &s, float yaw_dps, float pitch_dps, float roll_deg,
                   float dt, bool enabled)
{
    Output out{};
    out.action = Action::None;
    out.visual = Action::None;
    out.progress = 0.0f;
    out.ring = -1.0f;

    if (!enabled) {
        if (s.enabled) reset(s);
        return out;
    }
    if (!s.enabled) {
        reset(s);
        s.enabled = true;
    }

    if (!(dt > 0.0f)) dt = 0.0f;
    if (dt > 0.1f) dt = 0.1f;
    s.clock_s += dt;
    if (s.cooldown_s > 0.0f) {
        s.cooldown_s -= dt;
        if (s.cooldown_s < 0.0f) s.cooldown_s = 0.0f;
    }

    if (s.ring != Action::None && s.clock_s - s.ring_start_s >= kRingS) {
        s.ring = Action::None;
    }

    // A completed gesture still shows its 150 ms ring while the cooldown runs.
    const Output ring = ring_output(s);

    if (s.cooldown_s > 0.0f) {
        clear_crossings(s);
        // Keep the edge latches and the tilt release alive during the cooldown:
        // a head that returns to centre while the 1.5 s run out must be able to
        // start the next gesture immediately, not require a second return.
        rearm_axis(pitch_dps, s.pitch_pos_armed, s.pitch_neg_armed);
        rearm_axis(yaw_dps, s.yaw_pos_armed, s.yaw_neg_armed);
        if (std::fabs(roll_deg) <= kTiltReleaseDeg) s.tilt_latched = false;
        s.tilt_s = 0.0f;
        s.tilt_dir = 0;
        return ring;
    }

    expire_crossings(s);

    // A nod must stay inside the yaw gate; leaving it cancels the partial nod.
    if (std::fabs(yaw_dps) >= kNodYawLimitDps) {
        s.pitch_pos = false;
        s.pitch_neg = false;
        s.nod_start_s = -1.0f;
    }
    if (std::fabs(pitch_dps) >= kNodYawLimitDps) {
        s.yaw_pos = false;
        s.yaw_neg = false;
        s.shake_start_s = -1.0f;
    }

    bool nod = false;
    bool shake = false;
    if (pitch_dps >= kNodRateDps && s.pitch_pos_armed) {
        s.pitch_pos_armed = false;
        if (std::fabs(yaw_dps) < kNodYawLimitDps) {
            s.pitch_pos = true;
            s.pitch_pos_s = s.clock_s;
            if (s.nod_start_s < 0.0f) s.nod_start_s = s.clock_s;
            if (s.pitch_neg && s.clock_s - s.pitch_neg_s <= kCrossWindowS) nod = true;
        }
    } else if (pitch_dps <= -kNodRateDps && s.pitch_neg_armed) {
        s.pitch_neg_armed = false;
        if (std::fabs(yaw_dps) < kNodYawLimitDps) {
            s.pitch_neg = true;
            s.pitch_neg_s = s.clock_s;
            if (s.nod_start_s < 0.0f) s.nod_start_s = s.clock_s;
            if (s.pitch_pos && s.clock_s - s.pitch_pos_s <= kCrossWindowS) nod = true;
        }
    }
    rearm_axis(pitch_dps, s.pitch_pos_armed, s.pitch_neg_armed);

    if (yaw_dps >= kNodRateDps && s.yaw_pos_armed) {
        s.yaw_pos_armed = false;
        if (std::fabs(pitch_dps) < kNodYawLimitDps) {
            s.yaw_pos = true;
            s.yaw_pos_s = s.clock_s;
            if (s.shake_start_s < 0.0f) s.shake_start_s = s.clock_s;
            if (s.yaw_neg && s.clock_s - s.yaw_neg_s <= kCrossWindowS) shake = true;
        }
    } else if (yaw_dps <= -kNodRateDps && s.yaw_neg_armed) {
        s.yaw_neg_armed = false;
        if (std::fabs(pitch_dps) < kNodYawLimitDps) {
            s.yaw_neg = true;
            s.yaw_neg_s = s.clock_s;
            if (s.shake_start_s < 0.0f) s.shake_start_s = s.clock_s;
            if (s.yaw_pos && s.clock_s - s.yaw_pos_s <= kCrossWindowS) shake = true;
        }
    }
    rearm_axis(yaw_dps, s.yaw_pos_armed, s.yaw_neg_armed);

    const bool quiet = std::fabs(yaw_dps) < kTiltRateLimitDps &&
                       std::fabs(pitch_dps) < kTiltRateLimitDps;
    bool tilt = false;
    if (!quiet || std::fabs(roll_deg) <= kTiltDeg) {
        s.tilt_s = 0.0f;
        s.tilt_dir = 0;
        if (std::fabs(roll_deg) <= kTiltReleaseDeg) s.tilt_latched = false;
    } else {
        const int8_t dir = (roll_deg > 0.0f) ? 1 : -1;
        if (s.tilt_latched) {
            // Stay latched until the head returns below the release angle.
        } else {
            if (s.tilt_dir != dir) {
                s.tilt_dir = dir;
                s.tilt_s = 0.0f;
            }
            s.tilt_s += dt;
            if (s.tilt_s >= kTiltHoldS) {
                tilt = true;
            }
        }
    }

    if (nod) {
        s.cooldown_s = kCooldownS;
        clear_crossings(s);
        s.tilt_s = 0.0f;
        s.ring = Action::Nod;
        s.ring_start_s = s.clock_s;
        out.action = Action::Nod;
        out.visual = Action::Nod;
        out.progress = 1.0f;
        out.ring = 0.0f;
        return out;
    }
    if (shake) {
        s.cooldown_s = kCooldownS;
        clear_crossings(s);
        s.tilt_s = 0.0f;
        s.ring = Action::Shake;
        s.ring_start_s = s.clock_s;
        out.action = Action::Shake;
        out.visual = Action::Shake;
        out.progress = 1.0f;
        out.ring = 0.0f;
        return out;
    }
    if (tilt) {
        s.cooldown_s = kCooldownS;
        s.tilt_latched = true;
        s.tilt_s = 0.0f;
        s.ring = (s.tilt_dir > 0) ? Action::TiltRight : Action::TiltLeft;
        s.ring_start_s = s.clock_s;
        out.action = s.ring;
        out.visual = s.ring;
        out.progress = 1.0f;
        out.ring = 0.0f;
        return out;
    }

    // Partial progress for the reticle arc. The most recently started gesture
    // wins when two are partly recognised at once.
    Action visual = Action::None;
    float start = -1.0f;
    float progress = 0.0f;
    if (s.nod_start_s >= 0.0f && (s.pitch_pos || s.pitch_neg)) {
        visual = Action::Nod;
        start = s.nod_start_s;
        progress = clamp01((s.clock_s - s.nod_start_s) / kCrossWindowS);
    }
    if (s.shake_start_s >= 0.0f && (s.yaw_pos || s.yaw_neg) && s.shake_start_s > start) {
        visual = Action::Shake;
        start = s.shake_start_s;
        progress = clamp01((s.clock_s - s.shake_start_s) / kCrossWindowS);
    }
    if (s.tilt_s > 0.0f && s.tilt_dir != 0) {
        const float tilt_start = s.clock_s - s.tilt_s;
        if (tilt_start > start) {
            visual = (s.tilt_dir > 0) ? Action::TiltRight : Action::TiltLeft;
            progress = clamp01(s.tilt_s / kTiltHoldS);
        }
    }

    if (ring.visual != Action::None) return ring;
    if (visual != Action::None && progress > 0.0f) {
        out.visual = visual;
        out.progress = progress;
    }
    return out;
}

} // namespace hud_gesture
