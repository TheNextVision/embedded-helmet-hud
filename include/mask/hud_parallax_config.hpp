/**
 * @file hud_parallax_config.hpp
 * User configuration for the HUD reticle (gyro parallax).
 *
 * Adjust feel, maximum deflection, and response speed with a few parameters
 * here. After making changes, rebuild and flash (`pio run -e mask_esp32s3 -t upload`).
 */
#pragma once

namespace hud_parallax_config {

// --- Maximum deflection in pixels (display: 240 x 135 px) ------------------
// Left/right: plenty of clearance up to the side flank bars (60 px).
// Up/down:    keep vertical travel more compact to avoid clipping top/bottom.
constexpr float kMaxOffsetX = 60.0f;
constexpr float kMaxOffsetY = 24.0f;

// --- Speed-dependent sensitivity (smooth saturation curve via tanh) --------
// Reference angular rate in deg/s where ~76% of max deflection is reached.
// Smaller value = more sensitive (reaches large travel on slower head turns).
// Larger value  = stronger scaling with faster head rotation.
constexpr float kYawRefSpeedDps   = 65.0f;
constexpr float kPitchRefSpeedDps = 60.0f;

// Curve shape: 1.0 = linear around small rates;
// > 1.0 (e.g. 1.3) = calmer on slow turns, stronger punch on fast turns;
// < 1.0 (e.g. 0.8) = responds more strongly to very slow head movement.
constexpr float kSpeedCurveExponent = 1.0f;

// --- Feel, damping & response times (second-order spring-damper) -----------
// LARGER times in milliseconds yield softer, more damped motion:
// - kOutwardResponseMs: damped swing outward (prevents harsh snap from center).
// - kReverseResponseMs: smooth cross-over when reversing back across center.
// - kReturnResponseMs:  slow, smooth glide back to center when head stops.
constexpr float kOutwardResponseMs = 95.0f;
constexpr float kReverseResponseMs = 220.0f;
constexpr float kReturnResponseMs  = 380.0f;

// Damping ratio (zeta):
//   1.00 = critically damped (no overshoot)
// > 1.00 = overdamped / softer (e.g. 1.05 - 1.30)
// < 1.00 = slight spring overshoot (e.g. 0.75 - 0.90)
constexpr float kDamping = 1.05f;

// Center deadband snap (prevents tiny residual creep around 0 px).
constexpr float kCenterSnapPx    = 0.25f;
constexpr float kCenterSnapVelPx = 1.5f;

} // namespace hud_parallax_config
