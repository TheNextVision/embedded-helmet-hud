# Hardware

This document describes the mask hardware and distinguishes selected wiring from
hardware already verified. The selected target is now a bare **S3-N16R8 module**
with bench power and native USB; see [the illustrated module guide](s3-module-wiring.md).

## Mask controller boards

The firmware builds for three boards. Only one is wired at a time; the environment
selects the matching display setup and pin header.

| Board | Environment | Status |
| --- | --- | --- |
| ESP32‑C3 DevKitM‑1 (`esp32-c3-devkitm-1`) | `mask_esp32c3` | current test board, pins provisional |
| classic ESP32 (`esp32doit-devkit-v1`) | `mask_esp32` | display pins carried over from the old setup |
| ESP32‑S3-WROOM-1/1U-N16R8 (`mask_esp32s3_n16r8`) | `mask_esp32s3` (default) | new bare-module wiring; 16 MB flash / 8 MB Octal PSRAM, native USB |

Common to all boards: Arduino (`espressif32@6.6.0`), 240 × 135 px ST7789 panel, SPI,
RGB565, 40 MHz clock (20 MHz reads), beam splitter in the field of view so the display
is mirrored via MADCTL.

### Display pins per board

| Signal | ESP32‑C3 | ESP32‑S3 | classic ESP32 |
| --- | --- | --- | --- |
| MOSI / SDA | 6 | 11 | 23 |
| SCLK | 4 | 12 | 18 |
| CS | tied to GND (`TFT_CS -1`) | tied to GND (`TFT_CS -1`) | tied low (`TFT_CS -1`) |
| DC | 5 | 13 | 16 |
| RST | 10 | 14 | 17 |
| SPI port | FSPI (default) | SPI2/FSPI (default) | VSPI (default) |
| MISO | not connected | not connected | not connected |
| Backlight (BL) | not defined | `21` (`TFT_BL`, active HIGH) | not defined |

The new S3-N16R8 wiring, C3 pins and classic-ESP32 pins are **provisional**.
The previous S3 harness was verified on the panel but used GPIO35–37, which must
not be connected on N16R8 because they belong to Octal PSRAM.

The pins are not in application code but in the TFT_eSPI configuration (see below).
That keeps `display_hal.cpp` free of pin numbers.

### Display cable colour code

Wire colours of the harness leading to the ST7789 display module:

| Display pin | Signal | Wire colour | Notes |
| --- | --- | --- | --- |
| `GND` | Ground | Black | Common ground |
| `VCC` | Supply (3.3 V) | Red | 3.3 V power rail |
| `SCL` / `SCLK` | Serial Clock | White | Shared colour with `BLK` (and `CS` if wired separately) — keep track of the white wires |
| `SDA` / `MOSI` | Serial Data | Green | SPI MOSI |
| `RES` / `RST` | Reset | Yellow | Display reset |
| `DC` | Data / Command | Light blue | Register / data select |
| `CS` | Chip Select | White | Tied to GND in active `TFT_CS -1` setups |
| `BLK` | Backlight | White | On S3 wired to `GPIO21` (pad 23, `TFT_BL=21`); mark all three white wires clearly |

### Display configuration

* Driver: `ST7789_DRIVER` (full variant, not `ST7789_2_DRIVER`)
* Resolution in the setup: `TFT_WIDTH 135`, `TFT_HEIGHT 240` (portrait) –
  `tft.setRotation(1)` turns that into 240 × 135 landscape
* `TFT_RGB_ORDER`: not set; this panel's BGR order is enforced explicitly through
  MADCTL instead (see colour pipeline)
* `TFT_INVERSION_ON` / `_OFF`: both commented out (default)
* All active setups use `TFT_CS=-1`, disabling GPIO control: wire display CS to GND. The display is the only SPI device on that bus.
  On C3 this releases GPIO7; do not leave display CS floating.

## Where the TFT configuration lives

**One file per board:** `include/mask/boards/tft_setup_esp32c3.h`,
`tft_setup_esp32.h` and `tft_setup_esp32s3.h`. Each holds the driver, pins, SPI clock,
fonts and colour order for that board. `platformio.ini` force-includes the selected one
into every translation unit and defines `USER_SETUP_LOADED` so TFT_eSPI ignores its own
`User_Setup*.h` files. Pins are therefore not scattered across the library but versioned
per board in one place.

TFT_eSPI itself comes from the PlatformIO registry, pinned to `2.5.43` – the version the
hardware was verified with.

Historical setup files are kept in [archive/tft-config/](archive/tft-config/). They
are excluded from the build; change only the active files in `include/mask/boards/`.

## Colour pipeline (important)

Two independent effects must both be right, otherwise the colours are wrong:

1. **Byte order.** LVGL fills the draw buffer with native, little-endian RGB565 values
   (`LV_COLOR_16_SWAP=0`). TFT_eSPI swaps each word exactly once on the way out
   (`tft.setSwapBytes(true)`). A second swap – i.e. `LV_COLOR_16_SWAP=1` *and*
   `setSwapBytes(true)` – cancels the first one.
2. **Channel order.** The panel is wired for BGR. In `display_hal::init()`, after
   `tft.init()`, MADCTL (`0x36`) is written with the value `0x68`
   (MY=0, MX=1, MV=1, ML=1). MX/MV produce the mirroring needed by the lens optics,
   ML switches to BGR.

Typical failure modes:

| Observation | Cause |
| --- | --- |
| Cyan appears green | double byte swap (LVGL + TFT_eSPI) |
| Cyan appears yellow | red/blue swapped – BGR bit in MADCTL missing |
| Image mirrored | MADCTL mirroring (MX/MV) wrong |
| Colours inverted | check `TFT_INVERSION_ON`/`_OFF` in the user setup |

The SDL simulator does **not** show these faults, because it reads colours through
`lv_color_to32` and knows nothing about the optics. Always check colours on the real
panel.

## Buffers and memory

* Two draw buffers of 240 × 20 px (`lv_color_t`, 2 bytes) = 9,600 bytes each, allocated
  statically – no heap, no PSRAM required.
* Anti-aliasing is enabled in the display driver; otherwise 1 px wide semi-transparent
  lines disappear on the panel.
* The selected N16R8 build has 16 MB flash and 8 MB Octal PSRAM. The HUD buffers
  remain in internal RAM; build output reports usage of the selected app partition.

## Eye lighting (implemented, wiring provisional)

Each eye has one 4-pin **common-anode** RGB LED (2 × 5 × 5 mm, diffused, 120°, Vf
3.0–3.3 V, pin 1 = red cathode) and one separate two-pin white LED.
Four shared PWM signals drive both eyes synchronously through four shared
low-side logic-level N-MOSFETs (`AO3400`, one per R/G/B/W channel); a GPIO
cannot supply the LED current directly. The anodes sit on the 3.3 V rail that
feeds the mask, while left and right cathode branches keep separate series
resistors before joining at the shared MOSFET drain. Wiring, resistor sizing and the
colour pipeline are described in [eyes.md](eyes.md).

| Channel | ESP32‑S3 | classic ESP32 | ESP32‑C3 |
| --- | --- | --- | --- |
| R | GPIO 4 | GPIO 4 | — |
| G | GPIO 5 | GPIO 5 | — |
| B | GPIO 6 | GPIO 13 | — |
| W | GPIO 7 | GPIO 14 | — |
| Scope | shared by both eyes | shared by both eyes | pin plan pending |

### ESP32-C3: HUD supported, current eye backend disabled

For the smaller USB-C board supplied separately, see the **[illustrated C3 wiring
example](c3-wiring-example.md)**. Its 13 header GPIOs and native-USB arrangement
differ from the DevKitM-1 described below.

The configured board is the **ESP32-C3-DevKitM-1**. Its headers expose 15 GPIOs
(0–10 and 18–21). The display uses GPIO4/5/6/10; CS is wired to GND,
so GPIO7 is free.

The eye backend uses **four shared LEDC channels**, one R/G/B/W signal for both
eyes. This fits the C3's **six LEDC channels**. The C3 is therefore a viable
candidate for HUD plus synchronised eyes; PWM-channel count is no longer a blocker.
`mask_esp32c3` still builds with `MASK_ENABLE_EYES=0` because no eye/UART/debug pin
plan has been selected for the actual hardware.

GPIO availability also depends on the actual board and debug connection:

| Resource | GPIOs / constraint |
| --- | --- |
| Display, current setup | 4, 5, 6, 10; CS wired to GND |
| DevKitM-1 USB-UART bridge / UART0 console | 20, 21; the bridge TX already drives ESP32 RX (GPIO20), so do not add another transmitter there |
| Native USB Serial/JTAG, if used | 18, 19; these can be GPIOs when native USB is not used |
| Strapping pins | 2, 8, 9; attached circuits must preserve reset/boot levels |
| On-board peripherals | RGB LED on GPIO8, BOOT button on GPIO9 |

The DevKitM-1 USB connector uses its USB-UART bridge in the standard board
configuration. Reserving GPIO18/19 as well is **not required just to flash or
monitor through that bridge**. The previous six-free-pins calculation reserved
both interfaces and was overly restrictive.

The four shared signals control the corresponding LED driver stages for both
eyes. With CS tied to GND, the complete planned mask needs:

| Function | GPIO count |
| --- | --- |
| Display (MOSI, SCLK, DC, RST) | 4 |
| Shared R/G/B/W eye controls | 4 |
| UART to the main controller (TX, RX) | 2 |
| I2C IMU (SDA, SCL; polled, no interrupt pin) | 2 |
| **Application total** | **12** |
| Separate USB-UART console on GPIO20/21, if retained | +2 |

This is a pin-budget calculation, not a final wiring assignment. Of 15 exposed
GPIOs, three (2/8/9) are strapping pins. Retaining the separate console leaves
13 application GPIOs, including those three restricted pins: the 12-signal plan
must therefore use at least two strapping pins. Avoiding all strapping pins
leaves exactly 12 GPIOs in total, including the USB-UART bridge pins; there is
no room for a separate console, and the bridge connection must still be handled.
Native USB would also reserve two GPIOs, 18/19. Additional IMU interrupt or
backlight PWM signals require further GPIOs.

A final pin plan must account for the exact board,
console, boot levels and UART bridge; this is not a hardware-verified C3 setup.
LED load current still belongs in suitable transistor stages with individual
current limiting, not in the GPIOs. On ESP32/S3, the former left-eye pins now serve
both eyes; the old right-eye GPIOs are no longer driven.

Official references: [DevKitM-1 board guide](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32c3/esp32-c3-devkitm-1/user_guide.html),
[C3 LEDC channels](https://docs.espressif.com/projects/esp-idf/en/stable/esp32c3/api-reference/peripherals/ledc.html),
[C3 GPIO restrictions](https://docs.espressif.com/projects/esp-idf/en/stable/esp32c3/api-reference/peripherals/gpio.html).

The classic ESP32 has about 20 output-capable GPIOs after the flash pins (6–11) and the
input-only pins (34–39), so display, eyes and the UART link all fit. On WROVER modules
GPIO16/17 belong to the PSRAM; the default `esp32doit-devkit-v1` is a WROOM board, where
they are free.

The S3 and classic-ESP32 pin sets are **provisional** defaults in `include/mask/boards/`;
confirm them against the real harness. `pins::kEyeActiveHigh` selects NPN/N-MOSFET
(high = on) or PNP/P-MOSFET (low = on) driver stages.

## Planned peripherals

| Component | Plan | Pins |
| --- | --- | --- |
| Eyes left/right | 1 × common-anode RGB LED (2 × 5 × 5 mm, 4-pin, Vf 3.0–3.3 V) + 1 × two-pin white LED each, driven in sync | four shared R/G/B/W signals; per-board pins in [eyes.md](eyes.md) |
| Faceplate | 1 servo, end stop/jam detection | open |
| Backplate | 1–2 servos, optional LED strip in the gap | open |
| Distance sensing | 1 sensor left/right (IR, ToF or ultrasonic) | open |
| Buttons | several, hidden | open |
| Audio | voice amplifier, optional I²S DSP/speech recognition | open |
| Battery | chemistry, voltage ranges, protection | open |
| Link to main controller | UART TX/RX/GND through the hinge | open |
| Mask IMU | I2C SDA/SCL; model and polling/interrupt choice open | open |

Once these points are fixed they move into a central pin configuration
(`include/mask/pin_config.hpp` or similar) and into the table above. Until then there is
deliberately no code for them.

## Power supply

**Current bring-up:** a regulated bench PSU supplies the bare S3 module at 3.3 V.
The four-pin native-USB connector carries data and shared ground; USB VBUS is not
connected to the module supply. See [S3 module wiring](s3-module-wiring.md#bench-power-and-minimum-module-circuit)
for EN/BOOT components and decoupling. The main-controller supply described below
is the later integration plan, not the current bench source.


The mask controller is fed with **3.3 V from the main controller** through the hinge;
there is no 5 V rail inside the mask. Logic level is therefore 3.3 V for the ESP32‑S3,
the display module and the eye LEDs. The feed has to carry the mask controller (roughly
150 mA) plus the eye lighting (up to ~150 mA), so size the wire and the main
controller's regulator for about 300 mA.

Battery concept, voltage monitoring and shutdown sequence are not decided yet – there is
neither a schematic nor code for this.
