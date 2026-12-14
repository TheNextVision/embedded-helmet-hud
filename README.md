<div align="center">

# Iron Man Helmet HUD

**Firmware for a fully custom-modelled, 3D-printed Iron Man helmet with HUD, eye lighting and motorised mechanics.**

[![PlatformIO](https://img.shields.io/badge/PlatformIO-ESP32-orange?logo=platformio&logoColor=white)](https://platformio.org/)
[![LVGL](https://img.shields.io/badge/LVGL-8.x-blue)](https://lvgl.io/)
[![License](https://img.shields.io/badge/License-All%20Rights%20Reserved-lightgrey.svg)](LICENSE)
[![Status](https://img.shields.io/badge/Status-in%20development-yellow.svg)](#roadmap)

</div>

---

## Overview

This repository contains the firmware for the Iron Man helmet. The helmet is modelled
from scratch in Blender and 3D-printed; the electronics are split across **two
microcontrollers**:

| Controller | Location | Responsibilities |
| --- | --- | --- |
| **Mask controller** (bare ESP32-S3-N16R8 module) | moving faceplate | HUD rendering, display, eye lighting, possibly a microphone later |
| **Main controller** (ESP32 / ESP32‑C3) | fixed helmet shell | servos, sensors, buttons, power monitoring, central logic |

The two are connected by a short **UART link** running through the mask hinge. The HUD
renders entirely on the mask controller – only commands, states and measurements cross
the wire.

**Current focus: the electronics and firmware of the faceplate.** The HUD is finished
and running; the eye LEDs and the main controller come next.

## Current status

| Component | Status |
| --- | --- |
| HUD (240 × 135 ST7789, LVGL 8.x) | ✅ finished, runs on hardware |
| PC simulator (SDL2) for HUD development | ✅ finished |
| Eye lighting (RGB + white) | 🟡 module implemented, wiring provisional |
| Mobile offline S3 webapp + rendered helmet + Wi-Fi OTA | ✅ implemented and simulation-tested; hardware validation pending |
| UART protocol mask ↔ main controller | 📝 designed, not implemented |
| Motorised faceplate / backplate | 🚧 planned |
| Sensors (ToF/IR, gyro), audio, power monitoring | 🚧 planned |

The HUD is the Mark‑46 design from *Civil War*: cyan holographic telemetry, red target
tracking elements, a reticle with a parallax effect when the head turns, and two animated
side bars. A detailed description is in [docs/hud.md](docs/hud.md).

The S3 also serves a fully local mobile [helmet webapp](docs/web-control.md): join
the access point defined in `include/secrets.h` and open `http://192.168.4.1/` after
installing the firmware and LittleFS image. It controls the existing RGBW eye
outputs, with optional brief startup flicker followed by steady light.
White, ice blue and red are the three eye colour options; actual OTA transfers
temporarily pulse the eyes green without changing the user's settings. Compact
rendered image sequences replace the earlier 3D viewer. Faceplate movement is a
visual preview until servo hardware and limits are implemented. Settings can arm
password-protected Wi-Fi OTA for five minutes, using the same PlatformIO workflow
as the Lightsaber and Speedometer projects. No hardware was flashed during development.

## Repository structure

```text
iron-man-helmet-hud/
├── src/mask/                  # Firmware and simulator entry point
│   ├── main.cpp               # Boot, loop and mock sensor data
│   ├── hal/                   # Display: TFT_eSPI ⇄ LVGL
│   ├── eyes/                  # Eye effects and PWM backend
│   ├── web/                   # S3 AP, local HTTP, shared eye state and OTA
│   └── hud/                   # Hardware-independent LVGL UI
├── boards/                    # Project-local S3-N16R8 board manifest
├── include/
│   ├── lv_conf.h              # Shared LVGL configuration
│   └── mask/
│       ├── pin_config.hpp     # Board selection and eye pins
│       └── boards/            # Active per-board display setups and pin headers
├── lib/lv_sdl/                # Vendored SDL2 driver (PC simulator)
├── assets/                    # Diagnostic graphics; see assets/README.md
├── web/                       # Mobile web sources and rendered WebP helmet images
├── data/                      # Packed gzip assets for S3 LittleFS
├── docs/                      # Documentation index: docs/README.md
│   └── archive/               # Historical configurations, excluded from builds
├── scripts/native_simulator.py # Windows MSYS2/SDL2 setup
├── platformio.ini             # Three ESP32 targets and the PC simulator
├── run_sim.bat                # Windows simulator launcher
└── .github/                   # Issue and PR templates
```

The main controller is planned; `src/main_ctrl/` will be created when its firmware
is implemented. Generated output and downloaded dependencies live in `.pio/` and
are ignored by Git.

## Mask controller hardware

The firmware builds for three boards; the display wiring differs per board.

| Board | Environment | Display pins | Status |
| --- | --- | --- | --- |
| classic ESP32 | `mask_esp32` | MOSI 23, SCLK 18, CS tied low, DC 16, RST 17 | enough pins for the eyes, display pins provisional |
| ESP32‑C3 DevKitM‑1 | `mask_esp32c3` | MOSI 6, SCLK 4, CS tied low, DC 5, RST 10 | HUD only, pins provisional |
| ESP32‑S3-WROOM-1/1U-N16R8 | `mask_esp32s3` *(default)* | MOSI 11, SCLK 12, CS tied low, DC 13, RST 14 | bare module, bench 3.3 V PSU, native USB; new wiring not yet hardware-tested |

Common to all boards: 240 × 135 px ST7789 panel, SPI, 40 MHz, BGR, beam-splitter
optics with MADCTL mirroring. Pin tables, the display configuration and the colour
pipeline (byte swap + BGR) are documented in [docs/hardware.md](docs/hardware.md); the
per-board setups live in [`include/mask/boards/`](include/mask/boards/).

### Selected mask: bare S3-N16R8 module

Start with the **[sorted soldering connection list](docs/mask-verbindungsliste.md)**,
the **[S3 module wiring guide](docs/s3-module-wiring.md)** or open the
**[Altium-style interactive wiring schematic](docs/mask-wiring-diagram.html)**
([SVG](assets/wiring/esp32s3-mask-complete-wiring.svg) ·
[PNG](assets/wiring/esp32s3-mask-complete-wiring.png)): it includes the
ESP32-S3-N16R8 pad layout, ST7789 display wire colours, MPU-92.65 IMU (no external pull-ups), 4× AO3400
eye MOSFETs (one per colour channel) with all resistors, `EN` RC reset circuit (auto-reset via native USB, no pushbuttons needed), four-pin native-USB
header and the four-wire hinge link (`+3.3 V`, `GND`, `TX`, `RX`; 3.3 V regulator
located in the helmet).

![Complete solder-ready mask wiring diagram](assets/wiring/esp32s3-mask-complete-wiring.png)

## Quick start

### Prerequisites

* [PlatformIO](https://platformio.org/) (VS Code extension or CLI)
* For the Windows simulator additionally SDL2 and MSYS2 (details:
  [docs/emulator.md](docs/emulator.md))

### Build and flash the firmware

```bash
pio run                      # default: bare S3-N16R8 module
pio run -e mask_esp32        # alternative: classic ESP32; C3: mask_esp32c3 (HUD only)
pio run -t upload            # flash
pio device monitor           # serial output (115200 baud)
```

Alternatively in VS Code: select the environment in the status bar and click *Build* /
*Upload*.

### Test the HUD without hardware

```bash
pio run -e mask_emulator     # builds the SDL2 simulator
run_sim.bat                  # Windows simulator launcher
```

The simulator renders exactly the same UI code (`src/mask/hud/`) in a window and feeds
it mock sensor data.

## PlatformIO layout: one project, several environments

The helmet has two controllers – yet there is **one** PlatformIO project at the
repository root. Each controller (or test target) is its own environment, and the sources
are separated by controller:

| Environment | Board | Sources | Purpose |
| --- | --- | --- | --- |
| `mask_esp32` | classic ESP32 | `src/mask/` | mask firmware with eye lighting |
| `mask_esp32c3` | ESP32‑C3 DevKitM‑1 | `src/mask/` | HUD only (eye pin assignment pending) |
| `mask_esp32s3` *(default)* | bare ESP32‑S3-N16R8 | `src/mask/` | 16 MB flash, 8 MB Octal PSRAM, native USB console |
| `mask_emulator` | native | `src/mask/` without `hal/display_hal.cpp` | HUD in an SDL2 window |
| `main_esp32` *(prepared)* | ESP32 / ESP32‑C3 | `src/main_ctrl/` | main controller (no code yet) |

Selection happens through `build_src_filter` in `platformio.ini`. The benefits: one
checkout, one `pio run`, one VS Code window, and shared libraries/headers (`lib/`,
`include/`) in a single place for both controllers. The trade-off compared to two
separate PlatformIO projects is discussed in [docs/architecture.md](docs/architecture.md).

## Documentation

| Document | Content |
| --- | --- |
| [docs/README.md](docs/README.md) | documentation index and reading guide |
| [docs/s3-module-wiring.md](docs/s3-module-wiring.md) | active S3-N16R8 module wiring, 4-wire hinge, IMU, BOM and programming |
| [docs/mask-verbindungsliste.md](docs/mask-verbindungsliste.md) | sorted soldering & connection list (`U1–U3`, `R1–R19`, `C1–C3`, `Q1–Q4`) |
| [docs/mask-wiring-diagram.html](docs/mask-wiring-diagram.html) | interactive zoom/filter Altium-style schematic with check-off tracker |
| [docs/c3-wiring-example.md](docs/c3-wiring-example.md) | illustrated C3 wiring example: display, eyes, UART and I2C IMU |
| [docs/eyes.md](docs/eyes.md) | eye LED wiring, colour model and PWM backend |
| [docs/architecture.md](docs/architecture.md) | system design, controller roles, module boundaries, boot sequence, open points |
| [docs/hardware.md](docs/hardware.md) | pin assignment, display configuration, colour pipeline, planned peripherals |
| [docs/hud.md](docs/hud.md) | HUD design, widgets, sensor API, parallax, implementation notes |
| [docs/emulator.md](docs/emulator.md) | building and running the PC simulator, troubleshooting |
| [docs/uart-protocol.md](docs/uart-protocol.md) | draft of the controller-to-controller link (planned) |
| [docs/roadmap.md](docs/roadmap.md) | milestones and next steps |
| [CHANGELOG.md](CHANGELOG.md) | changes per version |

## Roadmap

* [x] Get the HUD running with the lens optics
* [x] Repository structure, docs and build for mask controller + simulator
* [x] Eye lighting (RGB + white) as its own module
* [x] Multi-board build: ESP32-S3-N16R8 (default), classic ESP32 and ESP32-C3
* [ ] Confirm eye LED pins, resistors and power budget on the real wiring
* [ ] Main controller skeleton + UART link with heartbeat
* [ ] Servo control for faceplate and backplate
* [ ] Sensors (distance, gyro), audio, power monitoring

Details and reasoning: [docs/roadmap.md](docs/roadmap.md).

## License

Copyright (c) 2026 TheNextVision. All rights reserved. The project's own code is provided for viewing and technical evaluation only; see [LICENSE](LICENSE). Third-party components
keep their own licenses:

* [TFT_eSPI](https://github.com/Bodmer/TFT_eSPI) – FreeBSD (details: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md))
* [LVGL](https://github.com/lvgl/lvgl) – MIT
* SDL driver from [lv_drivers](https://github.com/lvgl/lv_drivers) – MIT

The adapted physical S3 module pinout is CC BY-SA 4.0; see
[illustration sources and license](assets/wiring/SOURCES.md).

## Acknowledgements

Thanks to Bodmer (TFT_eSPI) and the LVGL team – without these two libraries this HUD
would not exist.
