# Roadmap

Guiding principle: keep what exists clean and working first, then extend step by step.
Hardware details are documented once they are fixed – never assumed beforehand.

## M0 — HUD (done)

* [x] Implement the HUD design (Mark 46) with LVGL on 240 × 135
* [x] Display HAL including mirroring (MADCTL) for the lens optics
* [x] Fix the colour pipeline (byte swap + BGR)
* [x] Parallax reticle, animated side bars, micro telemetry
* [x] SDL2 simulator for fast iteration

## M1 — Repository and structure (done)

* [x] Separate sources by controller (`src/mask/`, prepared: `src/main_ctrl/`)
* [x] Environments `mask_esp32s3` and `mask_emulator`
* [x] README plus architecture, hardware, HUD and emulator documentation
* [x] CI build, issue/PR templates, license

## Current mask hardware

* [x] Select bare ESP32-S3-N16R8, 16 MB flash / 8 MB PSRAM
* [x] Native USB Serial/JTAG programming and a four-pin data connector plan
* [x] Bench PSU at 3.3 V; illustrated module wiring and BOOT/RESET circuit
* [ ] Verify the new module assembly, detected PSRAM and USB programming on hardware

## M2 — Eye lighting

* [x] Module `mask/eyes/`: colour, brightness, effects, synchronised for both eyes
* [x] Central pin configuration (`include/mask/pin_config.hpp`) and [eyes.md](eyes.md)
* [ ] Confirm the pin assignment against the real harness and update `pin_config.hpp`
* [ ] Verify resistors, colour balance and the 3.3 V current budget (or a local LED boost supply) on hardware
* [ ] HUD indication for the eye state (optional)

## M3 — Link to the main controller

* [ ] Choose the main controller board, create `src/main_ctrl/`, enable the environment
* [ ] Finalise the protocol from [uart-protocol.md](uart-protocol.md)
* [ ] Shared library under `lib/` for frames and messages
* [ ] Implement heartbeat, error counters and link-loss behaviour
* [ ] Feed real measurements from the main controller into the HUD (replace the mock)

## M4 — Mechanics

* [ ] Servo for the faceplate: end stops, ramp, current limiting
* [ ] Backplate servo(s) including a safe sequence for putting the helmet on/off
* [ ] Position sensors and jam detection
* [ ] Emergency stop and a defined state on faults
* [ ] Optional: LED strip in the backplate gap

## M5 — Sensors

* [ ] Choose left/right distance sensors (IR, ToF or ultrasonic)
* [ ] Warning thresholds and HUD representation
* [x] Gyro/IMU for the parallax with real data

## M6 — Audio and power supply

* [ ] Add a voice amplifier (microphone + speaker)
* [ ] Optional: I²S DSP with an Iron Man voice effect
* [ ] Optional: offline speech recognition for commands
* [ ] Battery monitoring, power-saving modes, orderly shutdown

## Technical debt / cleanup

* [x] Archive historical TFT setups outside `lib/`; active setups live in `include/mask/boards/`
* [x] Centralise Windows simulator dependencies and support configurable MSYS2 paths
* [ ] Screenshot of the HUD for the README and `docs/hud.md`
* [ ] `assets/graphics/Testbild_1.h` is currently unused (test image) – keep it or
  replace it with real HUD assets
