# System architecture

This document describes the helmet's design, the split across two controllers and the
decisions behind the repository and PlatformIO layout.

**State:** The mask controller implements the HUD and eye lighting (wiring provisional). The main controller exists only as
an architecture so far and has no code yet.

## 1. Overview

```text
                       moving faceplate
        ┌────────────────────────────────────────────────┐
        │  Mask controller — ESP32-S3                    │
        │  • HUD rendering (LVGL 8.x), 240 × 135 ST7789  │
        │  • Display driven over SPI                     │
        │  • Eye lighting (RGB + white)   [implemented]   │
        │  • Microphone / speech recognition [optional]  │
        └───────────────────────┬────────────────────────┘
                                │  UART: TX, RX, GND
                                │  (through the mask hinge,
                                │   goal: minimum wire count)
        ┌───────────────────────┴────────────────────────┐
        │  Main controller — ESP32 / ESP32-C3  [planned] │
        │  • Servos: faceplate, backplate                │
        │  • Sensors: left/right distance, position      │
        │    sensors, fault detection                    │
        │  • Buttons, battery and current monitoring     │
        │  • central system logic / state machine        │
        └────────────────────────────────────────────────┘
```

Core principle: **the HUD renders entirely locally** on the mask controller. Only control
commands, states and measurements travel over UART – no image data. That keeps the link
through the moving hinge small and robust.

## 2. Controller roles

### Mask controller (ESP32-S3-N16R8 module) — implemented

* Initialises the display and LVGL and keeps the HUD screen up to date.
* Processes sensor frames (mock data today, real values from the main controller later).
* Drives the eye LEDs on ESP32/S3 (wiring provisional); control stays local even without
  the main controller.
* Is deliberately structured so the UI layer could also run on an ESP32-C3 or a classic
  ESP32 (see section 6).

### Main controller (ESP32 / ESP32-C3) — planned

* Executes the motion sequences (open/close faceplate, backplate).
* Reads buttons and sensors and monitors the battery.
* Holds the overall state and decides what the mask controller should display.
* Safety-relevant logic (end stops, jamming, emergency stop) belongs here – not in the HUD.

The board choice for the main controller is still open. The environment is prepared as a
commented block in `platformio.ini`. That choice does not affect the firmware structure:
application code stays free of Arduino-specific details wherever that makes sense.

## 3. Communication between the controllers — planned

* Physical: UART, 3 wires (TX, RX, GND), 3.3 V level.
* Content: commands (e.g. "open faceplate", "switch HUD mode"), states (faceplate
  open/closed, error code), telemetry (distance, battery level).
* Planned: checksum, sequence number, heartbeat and clear error handling (link loss →
  defined state).
* The draft is in [uart-protocol.md](uart-protocol.md); there is deliberately no final
  byte layout yet.

## 4. PlatformIO layout

### Decision: one project, several environments

There is **one** PlatformIO project at the repository root. Each controller or test
target is an environment:

| Environment | Board | Source folder | Purpose |
| --- | --- | --- | --- |
| `mask_esp32` | `esp32doit-devkit-v1` | `src/mask/` | classic ESP32 with eye lighting |
| `mask_esp32c3` | `esp32-c3-devkitm-1` | `src/mask/` | HUD only (eye pin assignment pending) |
| `mask_esp32s3` (default) | project-local `mask_esp32s3_n16r8` | `src/mask/` | bare WROOM-1/1U-N16R8, bench PSU, native USB console |
| `mask_emulator` | `native` (SDL2) | `src/mask/` without `hal/display_hal.cpp` | HUD development on the PC |
| `main_esp32` (prepared) | ESP32 / ESP32-C3 | `src/main_ctrl/` | main controller |

Separation happens through `build_src_filter`. Shared libraries (`lib/`) and headers
(`include/`) live in one place and are reachable for both controllers – exactly what the
shared UART protocol will need.

**Alternatives and why not:**

* *Two separate PlatformIO projects in subfolders* (`firmware/mask/`,
  `firmware/main/`) separate more cleanly, but cost: two `platformio.ini` files,
  duplicated library resolution via `lib_extra_dirs`, two VS Code windows or a manually
  switched working directory, and no shared `pio run`. For a project with two small
  firmwares and one shared protocol library, the overhead outweighs the benefit.
* *A single environment for everything* fails because the hardware and simulator builds
  need different frameworks, flags and sources.

**When to switch?** If the main controller gains its own extensive dependencies (e.g.
dedicated audio libraries), or if both firmwares are to be versioned and released
separately, moving to two projects is justified. The source folders are already separated
so that this remains a pure move.

The selected S3 module has 16 MB Quad flash and 8 MB Octal PSRAM. Its local board
manifest lives under `boards/`; new display pins avoid GPIO35/36/37. Native USB
uses GPIO19/20. See [the module wiring guide](s3-module-wiring.md) for the four-pin
connector and bench supply. UART and I2C GPIOs are reserved, but their drivers are
still planned.

### Source layout

```text
src/
├── mask/                   # mask controller
│   ├── main.cpp            # boot, loop, sensor mock
│   ├── hal/                # hardware abstraction (TFT_eSPI ⇄ LVGL)
│   ├── eyes/               # eye lighting (colour model, effects, PWM backend)
│   └── hud/                # HUD UI (pure LVGL)
└── main_ctrl/              # planned: main controller
```

Rules:

* `hud/` uses only LVGL and standard C++ headers, without `Arduino.h` or `TFT_eSPI.h`.
  That is what lets the same UI run on hardware and in the simulator.
* `hal/display_hal.*` is the only place that knows about TFT_eSPI and the MADCTL
  configuration.
* `main.cpp` wires both together and contains the platform-specific entry points
  (`setup()`/`loop()` on hardware, `main()` with SDL on the PC).
* Board differences live in `include/mask/boards/`: one TFT_eSPI setup and one pin
  header per board. Each environment defines a `MASK_BOARD_*` macro and force-includes
  its setup; `include/mask/pin_config.hpp` selects the matching pin header. Adding a
  board means adding two files and one environment block, not touching the application
  code.

Implemented and planned modules:

| Module | Task |
| --- | --- |
| `mask/eyes/` | eye LED control (RGB + white), effects — implemented, pins provisional |
| `mask/comms/` | UART link to the main controller (framing, heartbeat) |
| `main_ctrl/motion/` | servos including end stops and jam detection |
| `main_ctrl/sensors/` | distance sensors, position sensors |
| `main_ctrl/power/` | battery voltage, load shedding, shutdown sequence |

A shared protocol header would become a library under `lib/` (e.g. `lib/helmet_comm/`)
so both environments use the same definition. The name is not fixed yet.

## 5. Boot sequence of the mask controller

```text
setup()
 ├─ Serial.begin(115200)
 ├─ srand(micros())                 // mock sensor data
 ├─ display_hal::init()
 │   ├─ tft.init(), rotation 1, swap bytes
 │   ├─ MADCTL 0x36 = 0x68          // mirroring + BGR for the optics
 │   └─ lv_init() + register display driver
 ├─ set tick timestamp
 ├─ hud_ui::init()                  // build the screen
 └─ eyes::init()                    // 4 shared LEDC channels for both eyes

loop()
 ├─ lv_tick_inc()                   // time base
 ├─ sensor frame every 50 ms        // currently mock: distance, load, gyro
 ├─ eyes::update()                  // non-blocking LED effect
 ├─ lv_timer_handler()              // drawing/animation
 └─ delay(1)                        // don't starve other tasks
```

The simulator does exactly the same, just with `main()` and `std::chrono` instead of
`millis()`.

## 6. Portability of the mask firmware

The mask firmware builds unchanged for the ESP32-S3, the classic ESP32 and the
ESP32-C3; only the board files under `include/mask/boards/` differ. Therefore:

* UI code knows only LVGL.
* The display HAL fully encapsulates TFT_eSPI; a different driver only touches these files.
* Fixed pins live in the TFT_eSPI configuration, not in application code.
* The draw buffer is static (2 × 240 × 20 px ≈ 19 KB) and needs no PSRAM. PSRAM is
  therefore an option, not a requirement.

## 7. Open points

* Pin assignment for eye LEDs, sensors, servos, buttons and UART – depends on the final
  board layout and will be documented centrally once it is fixed.
* UART protocol: frame format, baud rate, error behaviour (see
  [uart-protocol.md](uart-protocol.md)).
* Power supply: battery chemistry, voltage ranges and shutdown sequence are not decided
  yet; there is deliberately no code for this.
* Audio: voice amplifier vs. I²S DSP vs. offline speech recognition – not decided yet.
