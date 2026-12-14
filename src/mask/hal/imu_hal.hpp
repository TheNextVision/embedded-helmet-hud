/**
 * @file imu_hal.hpp
 * Hardware abstraction layer for the mask controller's local I2C IMU.
 *
 * Active on ESP32-S3 (MPU-6500 / MPU-92.65 on GPIO8/9); no-op fallback on the
 * PC simulator and other targets so main.cpp stays platform-clean.
 */
#pragma once

namespace imu_hal {

struct GyroSample {
    float yaw_dps;
    float pitch_dps;
};

struct ImuSample {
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

/** Probe and configure the local I2C IMU and run a short resting bias
 *  calibration (~160 ms). Returns true if a supported IMU is online. */
bool init();

/** Returns true when real IMU hardware was detected during init(). */
bool available();

/** Read one conditioned gyro sample (yaw/pitch in deg/s). Returns false on
 *  missing IMU or transient I2C read errors without blocking. */
bool read_gyro(GyroSample &out);

/** Read full 6/9-DOF motion, temperature, impact, and faceplate-tilt state. */
bool read_full(ImuSample &out, float dt_sec);

/** Apply, capture, or reset horizon level zero offsets (degrees). */
void set_level_offsets(float pitch_deg, float roll_deg);
void calibrate_level(float &pitch_out, float &roll_out);
void reset_level();

} // namespace imu_hal
