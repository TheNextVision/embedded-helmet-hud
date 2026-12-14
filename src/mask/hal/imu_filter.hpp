/**
 * @file imu_filter.hpp
 * Pure C++11 IMU conditioning and 6/9-DOF attitude estimation for the HUD.
 *
 * Keeps the original GyroProcessor API intact while adding FullAxisMap and
 * AttitudeProcessor for 3-axis gyro + 3-axis accel (+ optional magnetometer)
 * fusion, temperature conversion, impact detection, and faceplate-open state.
 */
#pragma once

#include <cmath>
#include <cstdint>

namespace imu_filter {

struct GyroRates {
    float yaw_dps;
    float pitch_dps;
};

struct AxisMap {
    uint8_t yaw_axis;
    uint8_t pitch_axis;
    float yaw_sign;
    float pitch_sign;
};

struct FullAxisMap {
    uint8_t yaw_axis;
    uint8_t pitch_axis;
    uint8_t roll_axis;
    float yaw_sign;
    float pitch_sign;
    float roll_sign;
};

struct ImuMotion {
    float yaw_dps;
    float pitch_dps;
    float roll_dps;
    float ax_g;
    float ay_g;
    float az_g;
    float g_force;
    float pitch_deg;
    float roll_deg;
    float heading_deg;
    float temp_c;
    bool impact_triggered;
    bool faceplate_open;
};

class GyroProcessor {
public:
    static constexpr float kLsbPerDps = 65.5f;          // +-500 deg/s (FS_SEL = 1)
    static constexpr float kQuietThresholdDps = 3.0f;   // stationary drift window
    static constexpr float kBiasAlpha = 0.005f;         // slow quiet-time bias EMA
    static constexpr float kDeadzoneDps = 1.2f;         // soft-knee micro-jitter cut

    void set_bias(float bx, float by, float bz)
    {
        bias_[0] = bx;
        bias_[1] = by;
        bias_[2] = bz;
    }

    void bias(float &bx, float &by, float &bz) const
    {
        bx = bias_[0];
        by = bias_[1];
        bz = bias_[2];
    }

    GyroRates process_raw(int16_t rx, int16_t ry, int16_t rz, const AxisMap &map)
    {
        float roll_unused = 0.0f;
        return process_raw_3(rx, ry, rz, {map.yaw_axis, map.pitch_axis, 2, map.yaw_sign, map.pitch_sign, 1.0f},
                             roll_unused);
    }

    GyroRates process_raw_3(int16_t rx, int16_t ry, int16_t rz, const FullAxisMap &map, float &roll_dps_out)
    {
        const float raw_dps[3] = {
            static_cast<float>(rx) / kLsbPerDps,
            static_cast<float>(ry) / kLsbPerDps,
            static_cast<float>(rz) / kLsbPerDps,
        };

        float unbiased[3] = {
            raw_dps[0] - bias_[0],
            raw_dps[1] - bias_[1],
            raw_dps[2] - bias_[2],
        };

        if (std::fabs(unbiased[0]) < kQuietThresholdDps &&
            std::fabs(unbiased[1]) < kQuietThresholdDps &&
            std::fabs(unbiased[2]) < kQuietThresholdDps) {
            for (int i = 0; i < 3; ++i) {
                bias_[i] += (raw_dps[i] - bias_[i]) * kBiasAlpha;
                unbiased[i] = raw_dps[i] - bias_[i];
            }
        }

        const uint8_t yi = map.yaw_axis < 3 ? map.yaw_axis : 0;
        const uint8_t pi = map.pitch_axis < 3 ? map.pitch_axis : 0;
        const uint8_t ri = map.roll_axis < 3 ? map.roll_axis : 2;

        roll_dps_out = soft_deadzone(unbiased[ri], kDeadzoneDps) * map.roll_sign;
        return {
            soft_deadzone(unbiased[yi], kDeadzoneDps) * map.yaw_sign,
            soft_deadzone(unbiased[pi], kDeadzoneDps) * map.pitch_sign,
        };
    }

private:
    static float soft_deadzone(float value, float threshold)
    {
        if (std::fabs(value) <= threshold) return 0.0f;
        return value - std::copysign(threshold, value);
    }

    float bias_[3] = {0.0f, 0.0f, 0.0f};
};

class AttitudeProcessor {
public:
    static constexpr float kAccelLsbPerG = 8192.0f; // +-4 g (AFS_SEL = 1)
    static constexpr float kRadToDeg = 57.2957795f;

    void reset()
    {
        raw_pitch_deg_ = 0.0f;
        raw_roll_deg_ = 0.0f;
        heading_deg_ = 0.0f;
        impact_cooldown_ms_ = 0;
        open_hold_ms_ = 0;
        close_hold_ms_ = 0;
        faceplate_open_ = false;
    }

    void set_level_offsets(float pitch_deg, float roll_deg)
    {
        pitch_offset_deg_ = clamp_offset(pitch_deg);
        roll_offset_deg_ = clamp_offset(roll_deg);
    }

    void level_offsets(float &pitch_deg, float &roll_deg) const
    {
        pitch_deg = pitch_offset_deg_;
        roll_deg = roll_offset_deg_;
    }

    void calibrate_level_here(float &pitch_deg_out, float &roll_deg_out)
    {
        pitch_offset_deg_ = clamp_offset(raw_pitch_deg_);
        roll_offset_deg_ = clamp_offset(raw_roll_deg_);
        pitch_deg_out = pitch_offset_deg_;
        roll_deg_out = roll_offset_deg_;
    }

    void reset_level_offsets()
    {
        pitch_offset_deg_ = 0.0f;
        roll_offset_deg_ = 0.0f;
    }

    ImuMotion update(int16_t ax_raw, int16_t ay_raw, int16_t az_raw,
                     float yaw_dps, float pitch_dps, float roll_dps,
                     float temp_c, const FullAxisMap &map, float dt_sec,
                     bool has_mag = false, float mag_heading_deg = 0.0f)
    {
        const float dt = dt_sec < 0.001f ? 0.001f : (dt_sec > 0.1f ? 0.1f : dt_sec);
        const uint32_t dt_ms = static_cast<uint32_t>(dt * 1000.0f + 0.5f);

        const float acc[3] = {
            static_cast<float>(ax_raw) / kAccelLsbPerG,
            static_cast<float>(ay_raw) / kAccelLsbPerG,
            static_cast<float>(az_raw) / kAccelLsbPerG,
        };

        const uint8_t yi = map.yaw_axis < 3 ? map.yaw_axis : 1;
        const uint8_t pi = map.pitch_axis < 3 ? map.pitch_axis : 0;
        const uint8_t ri = map.roll_axis < 3 ? map.roll_axis : 2;

        const float v_vert = acc[yi];
        // The pitch axis carries lateral acceleration; the roll sign makes a
        // right-hand bank positive for the attitude estimate.
        const float v_lat = acc[pi] * map.roll_sign;
        const float v_fwd = acc[ri] * map.pitch_sign;
        const float g_force = std::sqrt(acc[0] * acc[0] + acc[1] * acc[1] + acc[2] * acc[2]);

        // Tilt angles derived from gravity projection onto mapped helmet axes.
        // Nose-up (+pitch) rotates gravity (+Y) toward -Z, so negate v_fwd to match +pitch_dps.
        const float acc_pitch = std::atan2(-v_fwd, std::sqrt(v_vert * v_vert + v_lat * v_lat)) * kRadToDeg;
        const float acc_roll = std::atan2(v_lat, std::sqrt(v_vert * v_vert + v_fwd * v_fwd)) * kRadToDeg;

        constexpr float kAlpha = 0.96f;
        raw_pitch_deg_ = kAlpha * (raw_pitch_deg_ + pitch_dps * dt) + (1.0f - kAlpha) * acc_pitch;
        raw_roll_deg_ = kAlpha * (raw_roll_deg_ + roll_dps * dt) + (1.0f - kAlpha) * acc_roll;
        const float pitch_cal = raw_pitch_deg_ - pitch_offset_deg_;
        const float roll_cal = raw_roll_deg_ - roll_offset_deg_;

        // +yaw_dps means turning LEFT -> heading decreases; wrap cleanly to [0, 360).
        heading_deg_ = wrap360(heading_deg_ - yaw_dps * dt);
        if (has_mag) {
            const float err = wrap180(mag_heading_deg - heading_deg_);
            heading_deg_ = wrap360(heading_deg_ + err * 0.04f);
        }

        if (impact_cooldown_ms_ > dt_ms) {
            impact_cooldown_ms_ -= dt_ms;
        } else {
            impact_cooldown_ms_ = 0;
        }
        bool impact = false;
        if (impact_cooldown_ms_ == 0 && std::fabs(g_force - 1.0f) > 1.15f) {
            impact = true;
            impact_cooldown_ms_ = 500;
        }

        // Fast lift detection: triggers during brisk upward flip (>22 deg & >45 deg/s)
        // or sustained >32 deg tilt (>=120 ms); clears with hysteresis below 18 deg.
        if ((pitch_cal > 22.0f && pitch_dps > 45.0f) || std::fabs(pitch_cal) > 32.0f) {
            open_hold_ms_ += dt_ms;
            close_hold_ms_ = 0;
            if ((pitch_cal > 22.0f && pitch_dps > 45.0f) || open_hold_ms_ >= 120) {
                faceplate_open_ = true;
            }
        } else if (std::fabs(pitch_cal) < 18.0f) {
            close_hold_ms_ += dt_ms;
            open_hold_ms_ = 0;
            if (close_hold_ms_ >= 220) {
                faceplate_open_ = false;
            }
        }

        return {
            yaw_dps, pitch_dps, roll_dps,
            acc[0], acc[1], acc[2], g_force,
            pitch_cal, roll_cal, heading_deg_, temp_c,
            impact, faceplate_open_,
        };
    }

private:
    static float clamp_offset(float deg)
    {
        return deg < -60.0f ? -60.0f : (deg > 60.0f ? 60.0f : deg);
    }

    static float wrap360(float deg)
    {
        float r = std::fmod(deg, 360.0f);
        if (r < 0.0f) r += 360.0f;
        return r;
    }

    static float wrap180(float deg)
    {
        float r = wrap360(deg);
        if (r >= 180.0f) r -= 360.0f;
        return r;
    }

    float raw_pitch_deg_ = 0.0f;
    float raw_roll_deg_ = 0.0f;
    float pitch_offset_deg_ = 0.0f;
    float roll_offset_deg_ = 0.0f;
    float heading_deg_ = 0.0f;
    uint32_t impact_cooldown_ms_ = 0;
    uint32_t open_hold_ms_ = 0;
    uint32_t close_hold_ms_ = 0;
    bool faceplate_open_ = false;
};

} // namespace imu_filter
