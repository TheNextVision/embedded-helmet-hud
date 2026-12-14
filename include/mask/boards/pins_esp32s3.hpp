/**
 * @file pins_esp32s3.hpp
 * ESP32-S3-WROOM-1/1U-N16R8: shared eyes and reserved peripheral signals.
 * See docs/s3-module-wiring.md for module pad numbers, PSU, USB, boot and reset.
 * Display pins live in tft_setup_esp32s3.h. Eyes + IMU are active; UART is reserved.
 * Avoid GPIO0/3/45/46 (strapping) and GPIO35/36/37 (Octal PSRAM).
 */
#pragma once

#include <cstdint>

namespace pins {

// Four shared controls: the matching transistor stages of BOTH eyes.
constexpr uint8_t kEyeR = 4;
constexpr uint8_t kEyeG = 5;
constexpr uint8_t kEyeB = 6;
constexpr uint8_t kEyeW = 7;
constexpr bool kEyeActiveHigh = true;

// Planned peripheral assignments, independent of native-USB debug output.
constexpr uint8_t kMainUartTx = 17;
constexpr uint8_t kMainUartRx = 18;
constexpr uint8_t kImuSda = 8;
constexpr uint8_t kImuScl = 9;

// Physical MPU-92.65 / MPU-6500 mounting inside the faceplate nose-bridge bay:
// PCB stands vertically (long edge up/down = Y -> yaw, short edge left/right = X -> pitch).
// Axis index: 0 = X, 1 = Y, 2 = Z. Flip sign (+1.0f / -1.0f) if direction is inverted.
constexpr uint8_t kImuYawAxis = 1;
constexpr uint8_t kImuPitchAxis = 0;
constexpr uint8_t kImuRollAxis = 2;
// Roll sign inverted (-1.0f) to match physical nose-bridge PCB orientation on the horizon.
constexpr float kImuYawSign = 1.0f;
constexpr float kImuPitchSign = 1.0f;
constexpr float kImuRollSign = -1.0f;

// Fixed native USB Serial/JTAG pins, reserved for the programming connector.
constexpr uint8_t kUsbDm = 19;
constexpr uint8_t kUsbDp = 20;

} // namespace pins
