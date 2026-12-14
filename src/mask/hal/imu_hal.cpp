/**
 * @file imu_hal.cpp
 * Local I2C IMU backend (MPU-6500 / MPU-92.65 / MPU-9250) for ESP32-S3.
 */
#include "imu_hal.hpp"

#if defined(ARDUINO) && defined(MASK_BOARD_ESP32S3)

#include <Arduino.h>
#include <Wire.h>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "imu_filter.hpp"
#include "mask/pin_config.hpp"

namespace {

constexpr uint8_t kMpuAddrLow = 0x68;
constexpr uint8_t kMpuAddrHigh = 0x69;
constexpr uint8_t kMagAddr = 0x0C;
constexpr uint32_t kI2cFreqHz = 100000UL;
constexpr uint16_t kI2cTimeoutMs = 10;

constexpr uint8_t kRegIcmWhoAmI = 0x00;
constexpr uint8_t kRegConfig = 0x1A;
constexpr uint8_t kRegGyroConfig = 0x1B;
constexpr uint8_t kRegAccelConfig = 0x1C;
constexpr uint8_t kRegAccelConfig2 = 0x1D;
constexpr uint8_t kRegIntPinCfg = 0x37;
constexpr uint8_t kRegAccelXoutH = 0x3B;
constexpr uint8_t kRegGyroXoutH = 0x43;
constexpr uint8_t kRegUserCtrl = 0x6A;
constexpr uint8_t kRegPwrMgmt1 = 0x6B;
constexpr uint8_t kRegWhoAmI = 0x75;
constexpr uint8_t kRegBankSel = 0x7F;

constexpr uint8_t kAkRegWia = 0x00;
constexpr uint8_t kAkRegSt1 = 0x02;
constexpr uint8_t kAkRegHxl = 0x03;
constexpr uint8_t kAkRegCntl1 = 0x0A;
constexpr uint8_t kAkRegAsax = 0x10;

constexpr int kCalibSamples = 40;
constexpr unsigned long kCalibDelayMs = 4;

bool g_available = false;
uint8_t g_addr = 0;
uint8_t g_who = 0;
bool g_mag_available = false;
float g_mag_scale[3] = {0.15f, 0.15f, 0.15f};
imu_filter::GyroProcessor g_processor;
imu_filter::AttitudeProcessor g_attitude;

const imu_filter::FullAxisMap kAxisMap = {
    pins::kImuYawAxis,
    pins::kImuPitchAxis,
    pins::kImuRollAxis,
    pins::kImuYawSign,
    pins::kImuPitchSign,
    pins::kImuRollSign,
};

bool i2c_ping(uint8_t addr)
{
    Wire.beginTransmission(addr);
    return Wire.endTransmission(true) == 0;
}

bool i2c_write_reg(uint8_t addr, uint8_t reg, uint8_t value)
{
    Wire.beginTransmission(addr);
    Wire.write(reg);
    Wire.write(value);
    return Wire.endTransmission(true) == 0;
}

bool i2c_read_bytes(uint8_t addr, uint8_t reg, uint8_t *buf, size_t len)
{
    Wire.beginTransmission(addr);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) {
        return false;
    }
    const size_t got = Wire.requestFrom(static_cast<int>(addr), static_cast<int>(len), static_cast<int>(true));
    if (got != len) {
        while (Wire.available() > 0) {
            (void)Wire.read();
        }
        return false;
    }
    for (size_t i = 0; i < len; ++i) {
        buf[i] = static_cast<uint8_t>(Wire.read());
    }
    return true;
}

bool is_supported_who_am_i(uint8_t who, uint8_t reg00)
{
    switch (who) {
        case 0x70: // MPU-6500
        case 0x71: // MPU-9250
        case 0x73: // MPU-9255
        case 0x68: // MPU-6050 / MPU-9150
        case 0x19: // MPU-6886
        case 0x11: // ICM-20600
        case 0x12: // ICM-20602
        case 0x98: // ICM-20689
            return true;
        default:
            return reg00 == 0xEA; // ICM-20948
    }
}

bool read_raw_gyro(int16_t &rx, int16_t &ry, int16_t &rz)
{
    uint8_t raw[6] = {};
    if (!i2c_read_bytes(g_addr, kRegGyroXoutH, raw, sizeof(raw))) {
        return false;
    }
    rx = static_cast<int16_t>((raw[0] << 8) | raw[1]);
    ry = static_cast<int16_t>((raw[2] << 8) | raw[3]);
    rz = static_cast<int16_t>((raw[4] << 8) | raw[5]);
    return true;
}

bool init_ak8963()
{
    if (!i2c_ping(kMagAddr)) return false;
    uint8_t wia = 0;
    if (!i2c_read_bytes(kMagAddr, kAkRegWia, &wia, 1) || wia != 0x48) {
        return false;
    }
    i2c_write_reg(kMagAddr, kAkRegCntl1, 0x00);
    delay(5);
    i2c_write_reg(kMagAddr, kAkRegCntl1, 0x0F);
    delay(5);
    uint8_t asa[3] = {128, 128, 128};
    if (i2c_read_bytes(kMagAddr, kAkRegAsax, asa, 3)) {
        for (int i = 0; i < 3; ++i) {
            const float adj = (static_cast<float>(asa[i]) - 128.0f) * 0.5f / 128.0f + 1.0f;
            g_mag_scale[i] = adj * 0.15f;
        }
    }
    i2c_write_reg(kMagAddr, kAkRegCntl1, 0x00);
    delay(5);
    i2c_write_reg(kMagAddr, kAkRegCntl1, 0x16); // 16-bit continuous mode 2 (100 Hz)
    delay(5);
    return true;
}

bool read_mag_heading(float &heading_deg_out)
{
    if (!g_mag_available) return false;
    uint8_t st1 = 0;
    if (!i2c_read_bytes(kMagAddr, kAkRegSt1, &st1, 1) || !(st1 & 0x01U)) {
        return false;
    }
    uint8_t raw[7] = {};
    if (!i2c_read_bytes(kMagAddr, kAkRegHxl, raw, sizeof(raw))) {
        return false;
    }
    if (raw[6] & 0x08U) return false; // Overflow
    const int16_t mx_raw = static_cast<int16_t>((raw[1] << 8) | raw[0]);
    const int16_t my_raw = static_cast<int16_t>((raw[3] << 8) | raw[2]);
    const float mx = static_cast<float>(mx_raw) * g_mag_scale[0];
    const float my = static_cast<float>(my_raw) * g_mag_scale[1];
    float deg = std::atan2(my, mx) * imu_filter::AttitudeProcessor::kRadToDeg;
    if (deg < 0.0f) deg += 360.0f;
    heading_deg_out = deg;
    return true;
}

} // namespace

namespace imu_hal {

bool init()
{
    g_available = false;
    g_addr = 0;
    g_who = 0;
    g_mag_available = false;
    g_attitude.reset();

    Wire.begin(pins::kImuSda, pins::kImuScl);
    Wire.setClock(kI2cFreqHz);
    Wire.setTimeOut(kI2cTimeoutMs);

    uint8_t who = 0;
    const uint8_t candidates[2] = {kMpuAddrLow, kMpuAddrHigh};
    for (uint8_t addr : candidates) {
        if (!i2c_ping(addr)) continue;
        uint8_t reg00 = 0;
        uint8_t id = 0;
        (void)i2c_read_bytes(addr, kRegIcmWhoAmI, &reg00, 1);
        if (!i2c_read_bytes(addr, kRegWhoAmI, &id, 1)) continue;
        if (reg00 == 0xEA) {
            (void)i2c_write_reg(addr, kRegBankSel, 0x00);
        }
        if (is_supported_who_am_i(id, reg00)) {
            g_addr = addr;
            who = id;
            break;
        }
    }

    if (g_addr == 0) {
        Serial.println("[IMU] not found — using mock motion");
        return false;
    }
    g_who = who;

    if (!i2c_write_reg(g_addr, kRegPwrMgmt1, 0x01)) {
        Serial.println("[IMU] wake failed — using mock motion");
        return false;
    }
    delay(20);

    // +-500 deg/s gyro (FS_SEL=1), +-4g accel (AFS_SEL=1 -> 8192 LSB/g), ~20 Hz DLPF.
    (void)i2c_write_reg(g_addr, kRegGyroConfig, 0x08);
    (void)i2c_write_reg(g_addr, kRegAccelConfig, 0x08);
    (void)i2c_write_reg(g_addr, kRegConfig, 0x04);
    if (who != 0x68) {
        (void)i2c_write_reg(g_addr, kRegAccelConfig2, 0x04);
    }

    // Enable direct I2C bypass so optional AK8963 magnetometer at 0x0C is reachable.
    (void)i2c_write_reg(g_addr, kRegUserCtrl, 0x00);
    (void)i2c_write_reg(g_addr, kRegIntPinCfg, 0x02);
    delay(15);
    g_mag_available = init_ak8963();

    double sum[3] = {0.0, 0.0, 0.0};
    int valid = 0;
    for (int i = 0; i < kCalibSamples; ++i) {
        int16_t rx = 0, ry = 0, rz = 0;
        if (read_raw_gyro(rx, ry, rz)) {
            sum[0] += static_cast<double>(rx) / imu_filter::GyroProcessor::kLsbPerDps;
            sum[1] += static_cast<double>(ry) / imu_filter::GyroProcessor::kLsbPerDps;
            sum[2] += static_cast<double>(rz) / imu_filter::GyroProcessor::kLsbPerDps;
            ++valid;
        }
        delay(kCalibDelayMs);
    }

    const float bx = valid > 0 ? static_cast<float>(sum[0] / valid) : 0.0f;
    const float by = valid > 0 ? static_cast<float>(sum[1] / valid) : 0.0f;
    const float bz = valid > 0 ? static_cast<float>(sum[2] / valid) : 0.0f;
    g_processor.set_bias(bx, by, bz);
    g_available = true;

    Serial.printf("[IMU] 0x%02X WHO_AM_I=0x%02X mag=%s bias=(%.2f, %.2f, %.2f) deg/s\n",
                  g_addr, who, g_mag_available ? "AK8963" : "none", bx, by, bz);
    return true;
}

bool available()
{
    return g_available;
}

bool read_gyro(GyroSample &out)
{
    if (!g_available) return false;
    int16_t rx = 0, ry = 0, rz = 0;
    if (!read_raw_gyro(rx, ry, rz)) {
        return false;
    }
    const imu_filter::AxisMap map2 = {kAxisMap.yaw_axis, kAxisMap.pitch_axis, kAxisMap.yaw_sign, kAxisMap.pitch_sign};
    const imu_filter::GyroRates rates = g_processor.process_raw(rx, ry, rz, map2);
    out.yaw_dps = rates.yaw_dps;
    out.pitch_dps = rates.pitch_dps;
    return true;
}

bool read_full(ImuSample &out, float dt_sec)
{
    if (!g_available) return false;
    uint8_t raw[14] = {};
    if (!i2c_read_bytes(g_addr, kRegAccelXoutH, raw, sizeof(raw))) {
        return false;
    }

    const int16_t ax_raw = static_cast<int16_t>((raw[0] << 8) | raw[1]);
    const int16_t ay_raw = static_cast<int16_t>((raw[2] << 8) | raw[3]);
    const int16_t az_raw = static_cast<int16_t>((raw[4] << 8) | raw[5]);
    const int16_t t_raw  = static_cast<int16_t>((raw[6] << 8) | raw[7]);
    const int16_t gx_raw = static_cast<int16_t>((raw[8] << 8) | raw[9]);
    const int16_t gy_raw = static_cast<int16_t>((raw[10] << 8) | raw[11]);
    const int16_t gz_raw = static_cast<int16_t>((raw[12] << 8) | raw[13]);

    const float temp_c = (g_who == 0x68)
                             ? (static_cast<float>(t_raw) / 340.0f + 36.53f)
                             : (static_cast<float>(t_raw) / 333.87f + 21.0f);

    float roll_dps = 0.0f;
    const imu_filter::GyroRates rates = g_processor.process_raw_3(gx_raw, gy_raw, gz_raw, kAxisMap, roll_dps);

    float mag_hdg = 0.0f;
    const bool has_mag = read_mag_heading(mag_hdg);

    const imu_filter::ImuMotion m = g_attitude.update(
        ax_raw, ay_raw, az_raw,
        rates.yaw_dps, rates.pitch_dps, roll_dps,
        temp_c, kAxisMap, dt_sec,
        has_mag, mag_hdg);

    out.yaw_dps = m.yaw_dps;
    out.pitch_dps = m.pitch_dps;
    out.roll_dps = m.roll_dps;
    out.ax_g = m.ax_g;
    out.ay_g = m.ay_g;
    out.az_g = m.az_g;
    out.g_force = m.g_force;
    out.pitch_deg = m.pitch_deg;
    out.roll_deg = m.roll_deg;
    out.heading_deg = m.heading_deg;
    out.temp_c = m.temp_c;
    out.impact_triggered = m.impact_triggered;
    out.faceplate_open = m.faceplate_open;
    return true;
}

void set_level_offsets(float pitch_deg, float roll_deg)
{
    g_attitude.set_level_offsets(pitch_deg, roll_deg);
}

void calibrate_level(float &pitch_out, float &roll_out)
{
    g_attitude.calibrate_level_here(pitch_out, roll_out);
}

void reset_level()
{
    g_attitude.reset_level_offsets();
}

} // namespace imu_hal

#else // Non-S3 hardware or PC simulator

namespace imu_hal {

bool init() { return false; }
bool available() { return false; }
bool read_gyro(GyroSample & /*out*/) { return false; }
bool read_full(ImuSample & /*out*/, float /*dt_sec*/) { return false; }
void set_level_offsets(float /*pitch_deg*/, float /*roll_deg*/) {}
void calibrate_level(float &pitch_out, float &roll_out) { pitch_out = 0.0f; roll_out = 0.0f; }
void reset_level() {}

} // namespace imu_hal

#endif // ARDUINO && MASK_BOARD_ESP32S3
