/**
 * @file hud_parallax.hpp
 * Pure C++11 damped spring-damper filter for speed-dependent HUD reticle parallax.
 *
 * Maps yaw/pitch angular rates (°/s) through a smooth tanh saturation curve to
 * target pixel offsets, then integrates a second-order spring-damper per axis
 * with separate outward, cross-over, and return time constants from
 * include/mask/hud_parallax_config.hpp.
 */
#pragma once

#include <cmath>

#include "mask/hud_parallax_config.hpp"

namespace hud_parallax {

struct Config {
    float max_offset_x = hud_parallax_config::kMaxOffsetX;
    float max_offset_y = hud_parallax_config::kMaxOffsetY;
    float yaw_ref_speed_dps = hud_parallax_config::kYawRefSpeedDps;
    float pitch_ref_speed_dps = hud_parallax_config::kPitchRefSpeedDps;
    float speed_curve_exponent = hud_parallax_config::kSpeedCurveExponent;
    float outward_response_ms = hud_parallax_config::kOutwardResponseMs;
    float reverse_response_ms = hud_parallax_config::kReverseResponseMs;
    float return_response_ms = hud_parallax_config::kReturnResponseMs;
    float damping = hud_parallax_config::kDamping;
    float center_snap_px = hud_parallax_config::kCenterSnapPx;
    float center_snap_vel_px = hud_parallax_config::kCenterSnapVelPx;
};

struct Offset {
    float x;
    float y;
};

class ParallaxFilter {
public:
    ParallaxFilter() = default;
    explicit ParallaxFilter(const Config &cfg) : cfg_(cfg) {}

    void set_config(const Config &cfg) { cfg_ = cfg; }
    const Config &config() const { return cfg_; }

    void reset()
    {
        x_ = {};
        y_ = {};
    }

    Offset step(float yaw_dps, float pitch_dps, float dt_sec)
    {
        const float dt = clampf(dt_sec, 0.001f, 0.1f);
        const float tgt_x = target_from_rate(
            yaw_dps, cfg_.max_offset_x, cfg_.yaw_ref_speed_dps, cfg_.speed_curve_exponent);
        const float tgt_y = target_from_rate(
            pitch_dps, cfg_.max_offset_y, cfg_.pitch_ref_speed_dps, cfg_.speed_curve_exponent);

        step_axis(x_, tgt_x, cfg_.max_offset_x, dt);
        step_axis(y_, tgt_y, cfg_.max_offset_y, dt);
        return {x_.pos, y_.pos};
    }

private:
    struct AxisState {
        float pos = 0.0f;
        float vel = 0.0f;
    };

    static float clampf(float v, float lo, float hi)
    {
        return v < lo ? lo : (v > hi ? hi : v);
    }

    static float target_from_rate(float rate_dps, float max_off,
                                  float ref_speed_dps, float exponent)
    {
        if (rate_dps == 0.0f || max_off <= 0.0f) {
            return 0.0f;
        }
        const float safe_ref = std::fmax(ref_speed_dps, 1.0f);
        const float safe_exp = std::fmax(exponent, 0.1f);
        const float ratio = std::fabs(rate_dps) / safe_ref;
        const float u = (safe_exp == 1.0f) ? ratio : std::pow(ratio, safe_exp);
        return std::copysign(max_off * std::tanh(u), -rate_dps);
    }

    void step_axis(AxisState &s, float target, float max_off, float dt_sec) const
    {
        float response_ms = cfg_.return_response_ms;
        if (target != 0.0f) {
            if (target * s.pos < 0.0f) {
                response_ms = cfg_.reverse_response_ms;
            } else if (std::fabs(target) > std::fabs(s.pos)) {
                response_ms = cfg_.outward_response_ms;
            }
        }

        const float tau = std::fmax(response_ms, 20.0f) * 0.001f;
        const float zeta = std::fmax(cfg_.damping, 0.2f);
        const float omega = 1.0f / tau;

        constexpr int kSubsteps = 4;
        const float sub_dt = dt_sec * 0.25f;
        for (int i = 0; i < kSubsteps; ++i) {
            const float acc = (omega * omega) * (target - s.pos) - 2.0f * zeta * omega * s.vel;
            s.vel += acc * sub_dt;
            s.pos += s.vel * sub_dt;
        }

        if (max_off > 0.0f) {
            if (s.pos > max_off) {
                s.pos = max_off;
                if (s.vel > 0.0f) s.vel = 0.0f;
            } else if (s.pos < -max_off) {
                s.pos = -max_off;
                if (s.vel < 0.0f) s.vel = 0.0f;
            }
        } else {
            s.pos = 0.0f;
            s.vel = 0.0f;
        }

        if (target == 0.0f &&
            std::fabs(s.pos) < cfg_.center_snap_px &&
            std::fabs(s.vel) < cfg_.center_snap_vel_px) {
            s.pos = 0.0f;
            s.vel = 0.0f;
        }
    }

    Config cfg_{};
    AxisState x_{};
    AxisState y_{};
};

} // namespace hud_parallax
