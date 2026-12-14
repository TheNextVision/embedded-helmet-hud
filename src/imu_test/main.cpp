/**
 * @file main.cpp
 * Standalone I2C scanner, chip identifier & live tester for MPU-92.65 /
 * MPU-9250 / MPU-6500 / MPU-6050 breakout boards (no external libraries).
 *
 * Detects which chip is actually populated on the board using the WHO_AM_I
 * register (0x75) and the AK8963 bypass probe (0x0C), and streams all sensor
 * readings (accelerometer, gyroscope, temperature, optional magnetometer) over
 * Serial at 115200 baud.
 */
#include <Arduino.h>
#include <Wire.h>
#include <cmath>
#include <cstdint>

#if defined(MASK_BOARD_ESP32S3)
#include "mask/boards/pins_esp32s3.hpp"
#ifndef IMU_TEST_SDA
#define IMU_TEST_SDA pins::kImuSda
#endif
#ifndef IMU_TEST_SCL
#define IMU_TEST_SCL pins::kImuScl
#endif
#else
#if defined(CONFIG_IDF_TARGET_ESP32C3)
#ifndef IMU_TEST_SDA
#define IMU_TEST_SDA 8
#endif
#ifndef IMU_TEST_SCL
#define IMU_TEST_SCL 9
#endif
#else
#ifndef IMU_TEST_SDA
#define IMU_TEST_SDA 21
#endif
#ifndef IMU_TEST_SCL
#define IMU_TEST_SCL 22
#endif
#endif
#endif

namespace {

constexpr uint8_t kSdaPin = static_cast<uint8_t>(IMU_TEST_SDA);
constexpr uint8_t kSclPin = static_cast<uint8_t>(IMU_TEST_SCL);
constexpr uint32_t kI2cFreqHz = 100000UL;
constexpr unsigned long kSampleIntervalMs = 200UL;

// Standard I2C addresses for InvenSense/TDK MPU & ICM families + AK8963
constexpr uint8_t kMpuAddrLow = 0x68;
constexpr uint8_t kMpuAddrHigh = 0x69;
constexpr uint8_t kMagAddr = 0x0C;

// Key MPU registers
constexpr uint8_t kRegBankSel = 0x7F;
constexpr uint8_t kRegWhoAmI = 0x75;
constexpr uint8_t kRegIcmWhoAmI = 0x00;
constexpr uint8_t kRegPwrMgmt1 = 0x6B;
constexpr uint8_t kRegConfig = 0x1A;
constexpr uint8_t kRegGyroConfig = 0x1B;
constexpr uint8_t kRegAccelConfig = 0x1C;
constexpr uint8_t kRegAccelConfig2 = 0x1D;
constexpr uint8_t kRegIntPinCfg = 0x37;
constexpr uint8_t kRegAccelXoutH = 0x3B;
constexpr uint8_t kRegUserCtrl = 0x6A;

// AK8963 magnetometer registers (via I2C bypass at 0x0C)
constexpr uint8_t kAkRegWia = 0x00;
constexpr uint8_t kAkRegInfo = 0x01;
constexpr uint8_t kAkRegSt1 = 0x02;
constexpr uint8_t kAkRegHxl = 0x03;
constexpr uint8_t kAkRegCntl1 = 0x0A;
constexpr uint8_t kAkRegAsax = 0x10;

struct SensorState {
    bool mpu_found = false;
    uint8_t mpu_addr = 0;
    uint8_t who_am_i = 0;
    uint8_t reg00 = 0;
    const char *chip_name = "Unknown";
    bool is_6500_family = false;
    bool is_6050_family = false;

    bool mag_found = false;
    uint8_t mag_wia = 0;
    uint8_t mag_info = 0;
    float mag_scale[3] = {0.15f, 0.15f, 0.15f};
};

SensorState g_sensor;
bool g_stream_paused = false;
unsigned long g_last_sample_ms = 0;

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

bool i2c_read_reg(uint8_t addr, uint8_t reg, uint8_t &out)
{
    return i2c_read_bytes(addr, reg, &out, 1);
}

const char *decode_who_am_i(uint8_t who, uint8_t reg00, bool &is_6500_family, bool &is_6050_family)
{
    is_6500_family = false;
    is_6050_family = false;

    switch (who) {
        case 0x70:
            is_6500_family = true;
            return "MPU-6500 (6-axis: Accel + Gyro, no magnetometer)";
        case 0x71:
            is_6500_family = true;
            return "MPU-9250 (6-axis + optional AK8963 magnetometer)";
        case 0x73:
            is_6500_family = true;
            return "MPU-9255 (6-axis + optional AK8963 magnetometer)";
        case 0x68:
            is_6050_family = true;
            return "MPU-6050 / MPU-9150";
        case 0x19:
            is_6500_family = true;
            return "MPU-6886";
        case 0x11:
            is_6500_family = true;
            return "ICM-20600";
        case 0x12:
            is_6500_family = true;
            return "ICM-20602";
        case 0x98:
            is_6500_family = true;
            return "ICM-20689";
        default:
            if (reg00 == 0xEA) {
                return "ICM-20948 (Reg 0x00 = 0xEA)";
            }
            return "Unknown sensor / clone (see WHO_AM_I hex)";
    }
}

bool init_ak8963()
{
    if (!i2c_ping(kMagAddr)) {
        return false;
    }
    uint8_t wia = 0;
    uint8_t info = 0;
    if (!i2c_read_reg(kMagAddr, kAkRegWia, wia)) {
        return false;
    }
    (void)i2c_read_reg(kMagAddr, kAkRegInfo, info);
    g_sensor.mag_wia = wia;
    g_sensor.mag_info = info;

    if (wia != 0x48) {
        Serial.printf("  [MAG] Device found at 0x%02X, but WIA=0x%02X (expected 0x48 for AK8963).\n",
                      kMagAddr, wia);
        return false;
    }

    // Read Fuse ROM calibration values (ASAX/ASAY/ASAZ)
    i2c_write_reg(kMagAddr, kAkRegCntl1, 0x00); // Power down
    delay(10);
    i2c_write_reg(kMagAddr, kAkRegCntl1, 0x0F); // Fuse ROM access mode
    delay(10);

    uint8_t asa[3] = {128, 128, 128};
    if (i2c_read_bytes(kMagAddr, kAkRegAsax, asa, 3)) {
        for (int i = 0; i < 3; ++i) {
            const float adj = (static_cast<float>(asa[i]) - 128.0f) * 0.5f / 128.0f + 1.0f;
            g_sensor.mag_scale[i] = adj * 0.15f; // 16-bit mode: 0.15 uT/LSB
        }
    }

    i2c_write_reg(kMagAddr, kAkRegCntl1, 0x00); // Power down before mode change
    delay(10);
    i2c_write_reg(kMagAddr, kAkRegCntl1, 0x16); // 16-bit output, 100 Hz continuous mode 2
    delay(10);

    Serial.printf("  [MAG] AK8963 confirmed (WIA=0x%02X, INFO=0x%02X, ASA=%u/%u/%u)\n",
                  wia, info, asa[0], asa[1], asa[2]);
    return true;
}

void print_wiring_hint()
{
    Serial.println("Wiring (I2C, 3.3 V logic):");
    Serial.printf("  VCC   -> 3.3 V\n");
    Serial.printf("  GND   -> GND\n");
    Serial.printf("  SDA   -> GPIO %u\n", kSdaPin);
    Serial.printf("  SCL   -> GPIO %u\n", kSclPin);
    Serial.println("  NCS   -> leave open or tie to 3.3 V (enables I2C mode)");
    Serial.println("  ADD   -> open/GND => address 0x68 | tied to 3.3 V => address 0x69");
    Serial.println();
}

void run_full_probe()
{
    g_sensor = SensorState{};

    Serial.println();
    Serial.println("==================================================================");
    Serial.println("  MPU-92.65 / MPU-6500 / MPU-9250 I2C Identification & Test");
    Serial.println("==================================================================");
    Serial.printf("I2C configuration: SDA = GPIO %u | SCL = GPIO %u | Clock = %lu Hz\n",
                  kSdaPin, kSclPin, static_cast<unsigned long>(kI2cFreqHz));
    print_wiring_hint();

    // 1. Full I2C bus scan (0x03..0x77)
    Serial.println("[1/3] Scanning I2C bus (0x03 .. 0x77) ...");
    uint8_t found_count = 0;
    for (uint8_t addr = 0x03; addr <= 0x77; ++addr) {
        if (i2c_ping(addr)) {
            Serial.printf("  -> ACK at 0x%02X", addr);
            if (addr == kMpuAddrLow) Serial.print("  (MPU AD0=LOW default)");
            else if (addr == kMpuAddrHigh) Serial.print("  (MPU AD0=HIGH)");
            else if (addr == kMagAddr) Serial.print("  (AK8963 magnetometer)");
            Serial.println();
            ++found_count;
        }
    }
    if (found_count == 0) {
        Serial.println("  !! No I2C device responded !!");
        Serial.println();
        Serial.println("Troubleshooting checklist:");
        Serial.println("  1. Is clean 3.3 V present on VCC and is GND shared?");
        Serial.printf("  2. Are SDA (GPIO %u) and SCL (GPIO %u) possibly swapped?\n", kSdaPin, kSclPin);
        Serial.println("  3. Is NCS open or tied to 3.3 V? (If NCS is tied to GND, SPI is active!)");
        Serial.println("  4. Are pull-up resistors (typ. 4.7 kOhm / 10 kOhm to 3.3 V) present?");
        Serial.println("     -> The blue MPU-92.65 board usually has 10k pull-ups populated.");
        Serial.println();
        Serial.println("Tip: Press 'r' + Enter in the Serial Monitor to restart the scan.");
        return;
    }

    // 2. Probe MPU candidates 0x68 and 0x69
    Serial.println();
    Serial.println("[2/3] Reading WHO_AM_I register (0x75) ...");
    const uint8_t candidates[2] = {kMpuAddrLow, kMpuAddrHigh};
    for (uint8_t addr : candidates) {
        if (!i2c_ping(addr)) {
            continue;
        }

        // Ensure Bank 0 is selected if an ICM-20948 responds
        uint8_t reg00 = 0;
        uint8_t who = 0;
        (void)i2c_read_reg(addr, kRegIcmWhoAmI, reg00);
        if (!i2c_read_reg(addr, kRegWhoAmI, who)) {
            Serial.printf("  -> 0x%02X: failed to read 0x75\n", addr);
            continue;
        }

        // If ICM-20948 is detected, select Bank 0
        if (reg00 == 0xEA) {
            (void)i2c_write_reg(addr, kRegBankSel, 0x00);
        }

        bool is_6500 = false;
        bool is_6050 = false;
        const char *decoded = decode_who_am_i(who, reg00, is_6500, is_6050);
        Serial.printf("  -> Address 0x%02X: WHO_AM_I (0x75) = 0x%02X | Reg 0x00 = 0x%02X\n",
                      addr, who, reg00);
        Serial.printf("     Detected: %s\n", decoded);

        if (!g_sensor.mpu_found) {
            g_sensor.mpu_found = true;
            g_sensor.mpu_addr = addr;
            g_sensor.who_am_i = who;
            g_sensor.reg00 = reg00;
            g_sensor.chip_name = decoded;
            g_sensor.is_6500_family = is_6500;
            g_sensor.is_6050_family = is_6050;
        }
    }

    if (!g_sensor.mpu_found) {
        Serial.println("  No MPU found at 0x68 or 0x69.");
        return;
    }

    // 3. Wake sensor, configure, and enable I2C bypass for AK8963
    Serial.println();
    Serial.println("[3/3] Initializing sensor & checking AK8963 magnetometer via bypass ...");
    const uint8_t a = g_sensor.mpu_addr;

    // Reset not strictly required; set clock source directly to Auto-PLL (0x01) = wake-up
    if (!i2c_write_reg(a, kRegPwrMgmt1, 0x01)) {
        Serial.println("  Warning: failed to write PWR_MGMT_1.");
    }
    delay(20);

    // Gyro +-250 deg/s (FS_SEL=0 -> 131 LSB/(deg/s)), Accel +-2g (AFS_SEL=0 -> 16384 LSB/g)
    (void)i2c_write_reg(a, kRegGyroConfig, 0x00);
    (void)i2c_write_reg(a, kRegAccelConfig, 0x00);
    // DLPF ~41 Hz for clean readings
    (void)i2c_write_reg(a, kRegConfig, 0x03);
    if (g_sensor.is_6500_family) {
        (void)i2c_write_reg(a, kRegAccelConfig2, 0x03);
    }

    // Disable internal I2C master and enable direct bypass onto SDA/SCL
    (void)i2c_write_reg(a, kRegUserCtrl, 0x00);
    (void)i2c_write_reg(a, kRegIntPinCfg, 0x02);
    delay(15);

    g_sensor.mag_found = init_ak8963();
    if (!g_sensor.mag_found) {
        Serial.println("  [MAG] No AK8963 magnetometer reachable at 0x0C.");
    }

    // Summary
    Serial.println();
    Serial.println("+----------------------------------------------------------------+");
    Serial.println("| RESULT                                                         |");
    Serial.printf("|   I2C address : 0x%02X                                           |\n", g_sensor.mpu_addr);
    Serial.printf("|   WHO_AM_I    : 0x%02X                                           |\n", g_sensor.who_am_i);
    Serial.printf("|   Chip type   : %-46s |\n", g_sensor.chip_name);
    if (g_sensor.mag_found) {
        Serial.println("|   Magnetometer: AK8963 active at 0x0C (true 9-axis sensor)     |");
    } else if (g_sensor.who_am_i == 0x70) {
        Serial.println("|   Magnetometer: none -> 6-axis MPU-6500                        |");
    } else {
        Serial.println("|   Magnetometer: not found (6-axis Accel + Gyro only)           |");
    }
    Serial.println("|   HUD suitability: Accel + 3-axis gyro fully usable            |");
    Serial.println("+----------------------------------------------------------------+");
    Serial.println();
    Serial.println("Commands: 'r' = repeat scan/identification | 'p' = pause/resume stream");
    Serial.println("Starting live sampling every 200 ms ...");
    Serial.println();
}

void read_and_print_sample()
{
    if (!g_sensor.mpu_found) {
        return;
    }

    uint8_t raw[14] = {};
    if (!i2c_read_bytes(g_sensor.mpu_addr, kRegAccelXoutH, raw, sizeof(raw))) {
        Serial.println("[ERR] I2C read error on sensor registers (0x3B..0x48)");
        return;
    }

    const int16_t ax_raw = static_cast<int16_t>((raw[0] << 8) | raw[1]);
    const int16_t ay_raw = static_cast<int16_t>((raw[2] << 8) | raw[3]);
    const int16_t az_raw = static_cast<int16_t>((raw[4] << 8) | raw[5]);
    const int16_t t_raw = static_cast<int16_t>((raw[6] << 8) | raw[7]);
    const int16_t gx_raw = static_cast<int16_t>((raw[8] << 8) | raw[9]);
    const int16_t gy_raw = static_cast<int16_t>((raw[10] << 8) | raw[11]);
    const int16_t gz_raw = static_cast<int16_t>((raw[12] << 8) | raw[13]);

    constexpr float kAccelScale = 16384.0f; // +-2g
    constexpr float kGyroScale = 131.0f;    // +-250 deg/s

    const float ax = static_cast<float>(ax_raw) / kAccelScale;
    const float ay = static_cast<float>(ay_raw) / kAccelScale;
    const float az = static_cast<float>(az_raw) / kAccelScale;
    const float a_mag = std::sqrt(ax * ax + ay * ay + az * az);

    const float gx = static_cast<float>(gx_raw) / kGyroScale;
    const float gy = static_cast<float>(gy_raw) / kGyroScale;
    const float gz = static_cast<float>(gz_raw) / kGyroScale;

    const float temp_c = g_sensor.is_6050_family
                             ? (static_cast<float>(t_raw) / 340.0f + 36.53f)
                             : (static_cast<float>(t_raw) / 333.87f + 21.0f);

    Serial.printf("ACC[g]: %+6.3f %+6.3f %+6.3f (|a|=%5.3f) | GYRO[deg/s]: %+7.2f %+7.2f %+7.2f | T:%5.1f C",
                  ax, ay, az, a_mag, gx, gy, gz, temp_c);

    if (g_sensor.mag_found) {
        uint8_t st1 = 0;
        if (i2c_read_reg(kMagAddr, kAkRegSt1, st1) && (st1 & 0x01U)) {
            uint8_t mag_raw[7] = {};
            if (i2c_read_bytes(kMagAddr, kAkRegHxl, mag_raw, sizeof(mag_raw))) {
                const uint8_t st2 = mag_raw[6];
                if (st2 & 0x08U) {
                    Serial.print(" | MAG: OVERFLOW");
                } else {
                    const int16_t mx_raw = static_cast<int16_t>((mag_raw[1] << 8) | mag_raw[0]);
                    const int16_t my_raw = static_cast<int16_t>((mag_raw[3] << 8) | mag_raw[2]);
                    const int16_t mz_raw = static_cast<int16_t>((mag_raw[5] << 8) | mag_raw[4]);
                    const float mx = static_cast<float>(mx_raw) * g_sensor.mag_scale[0];
                    const float my = static_cast<float>(my_raw) * g_sensor.mag_scale[1];
                    const float mz = static_cast<float>(mz_raw) * g_sensor.mag_scale[2];
                    Serial.printf(" | MAG[uT]: %+6.1f %+6.1f %+6.1f", mx, my, mz);
                }
            }
        } else {
            Serial.print(" | MAG: waiting");
        }
    }

    Serial.println();
}

void handle_serial_commands()
{
    while (Serial.available() > 0) {
        const int ch = Serial.read();
        if (ch == 'r' || ch == 'R') {
            g_stream_paused = false;
            run_full_probe();
            g_last_sample_ms = millis();
        } else if (ch == 'p' || ch == 'P') {
            g_stream_paused = !g_stream_paused;
            Serial.printf("\n[INFO] Live stream %s.\n", g_stream_paused ? "paused" : "resumed");
        }
    }
}

} // namespace

void setup()
{
    Serial.begin(115200);

    // Wait briefly for native USB-CDC (ESP32-S3 / C3) without blocking headless boot
    const unsigned long wait_start = millis();
    while (!Serial && (millis() - wait_start < 3500UL)) {
        delay(10);
    }

    Wire.begin(kSdaPin, kSclPin);
    Wire.setClock(kI2cFreqHz);

    run_full_probe();
    g_last_sample_ms = millis();
}

void loop()
{
    handle_serial_commands();

    const unsigned long now = millis();
    if (!g_stream_paused && g_sensor.mpu_found && (now - g_last_sample_ms >= kSampleIntervalMs)) {
        g_last_sample_ms = now;
        read_and_print_sample();
    }

    delay(5);
}
