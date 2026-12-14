# ESP32-S3-N16R8 mask module

**Selected mask hardware:** a bare ESP32-S3 module with **16 MB flash / 8 MB PSRAM**,
powered at **3.3 V** from the helmet's regulator over a **four-wire hinge harness**
(`+3.3 V`, `GND`, `UART TX`, `UART RX` — no voltage regulator inside the mask), with
native USB on a custom four-pin service connector.
This plan assumes **ESP32-S3-WROOM-1-N16R8 or WROOM-1U-N16R8**. Confirm the full
marking before using the physical pad numbers; N16R8 alone specifies the memory,
not every possible module footprint. WROOM-1U uses an external antenna.

## Complete solder-ready wiring diagram

For building and soldering the complete mask (ESP32-S3 bare module, ST7789 HUD
display with physical wire colours, MPU-92.65 IMU, 4× AO3400 eye MOSFETs — one
shared per colour channel with separate per-eye series resistors, EN/BOOT
minimum circuit, 4-pin `J_USB`, 4-wire hinge link `J_HELM` and full BOM):

- **Sorted soldering & connection list (`R1–R19`, `C1–C3`, `Q1–Q4`):** [`docs/mask-verbindungsliste.md`](mask-verbindungsliste.md)
- **Interactive workbench (switchable: Altium EDA schematic + physical Pads 1–40 view, click to check off):** [`docs/mask-wiring-diagram.html`](mask-wiring-diagram.html)
- **Full-resolution vector schematics:** [`esp32s3-mask-complete-wiring.svg`](../assets/wiring/esp32s3-mask-complete-wiring.svg) (Altium/EDA) · [`esp32s3-mask-physical-wiring.svg`](../assets/wiring/esp32s3-mask-physical-wiring.svg) ([PNG](../assets/wiring/esp32s3-mask-physical-wiring.png), physical Pads 1–40 view)

![Complete solderable wiring diagram for the Iron Man mask](../assets/wiring/esp32s3-mask-complete-wiring.png)

## Physical module pad pinout

![Physical S3-N16R8 module pinout with the mask project assignments](../assets/wiring/esp32s3-n16r8-module-pinout.png)

The pinout is a **top view, with the antenna at the top**. Left, bottom and right
connections follow the physical module pad arrangement. Pad 41 is the exposed
ground pad on the underside. Pad numbers refer to the **module**, not to GPIO
numbers, a DevKit header or a connector's pins. The new assembly has not been
verified on hardware. Read the pad order around the outline: left edge **1–14**
from top to bottom, bottom edge **15–26** from left to right, right edge **27–40**
from bottom to top. The antenna remains at the top.

## Firmware target

`mask_esp32s3` is now the default environment. Its project-local board manifest is
[`boards/mask_esp32s3_n16r8.json`](../boards/mask_esp32s3_n16r8.json):

| Setting | Value |
| --- | --- |
| CPU | ESP32-S3, 240 MHz |
| Flash | 16 MB Quad SPI, 80 MHz |
| PSRAM | 8 MB Octal SPI, enabled (`BOARD_HAS_PSRAM`) |
| Arduino memory configuration | `qio_opi` |
| Partition table | Arduino `default_16MB.csv` |
| Programming / serial console | Native USB Serial/JTAG, USB CDC on boot |
| Display | ST7789, 240 × 135 logical pixels, SPI2/FSPI at 40 MHz |

Boot logging reports detected flash and PSRAM sizes. The firmware does not wait
for a USB host: the HUD and eyes can start while the module is powered only by
the bench PSU. The LVGL display buffers still use internal RAM; enabling PSRAM
does not automatically move them.

The previous S3 display harness used GPIO35/36/37. **Do not use those on N16R8**:
they are internally connected to Octal PSRAM. That old setup is preserved in
[the archive](archive/tft-config/tft_setup_esp32s3-pre-n16r8.h), not used by the
new target. See the [official module datasheet](https://documentation.espressif.com/esp32-s3-wroom-1_wroom-1u_datasheet_en.pdf)
for the memory variant and module pad table.

## Connection table

| Function | GPIO / signal | WROOM-1/1U module pad | Connect to |
| --- | --- | --- | --- |
| Supply | 3V3 | 2 | Regulated bench PSU +3.3 V |
| Ground | GND | 1, 40, exposed pad 41 | Common ground / PSU negative |
| Enable/reset | EN | 3 | `10 kΩ` pull-up to pad 2 (`3V3`) + `1 µF` to pad 1 (`GND`) |
| Eyes: red | GPIO4 | 4 | R driver control of both eyes |
| Eyes: green | GPIO5 | 5 | G driver control of both eyes |
| Eyes: blue | GPIO6 | 6 | B driver control of both eyes |
| Eyes: white | GPIO7 | 7 | W driver control of both eyes |
| Main-controller UART TX | GPIO17 | 10 | Main-controller RX |
| Main-controller UART RX | GPIO18 | 11 | Main-controller TX |
| IMU I2C SDA | GPIO8 | 12 | IMU SDA (direct, uses breakout on-board pull-up) |
| Native USB D− | GPIO19 | 13 | J_USB pin 2, through a 22 Ω series resistor |
| Native USB D+ | GPIO20 | 14 | J_USB pin 3, through a 22 Ω series resistor |
| IMU I2C SCL | GPIO9 | 17 | IMU SCL (direct, uses breakout on-board pull-up) |
| Display MOSI / SDA | GPIO11 | 19 | ST7789 data input; display SDA means SPI data |
| Display SCLK | GPIO12 | 20 | ST7789 clock |
| Display DC | GPIO13 | 21 | ST7789 data/command |
| Display RST | GPIO14 | 22 | ST7789 reset |
| Display Backlight (BLK) | GPIO21 | 23 | ST7789 `BLK` (`TFT_BL=21`, active HIGH / PWM) |
| Display CS | GND | Common ground | Permanent selection; `TFT_CS=-1` |
| Boot strap | GPIO0 | 27 | Leave free (internal pull-up; brief GND touch only for emergency recovery) |

No MISO is needed for this display. Only one SPI device is planned, so CS remains
tied to GND. `BLK` connects to `GPIO21` (`TFT_BL=21`, `TFT_BACKLIGHT_ON=HIGH`) to
control and dim the display's on-board backlight transistor. See
[Display cable colour code](hardware.md#display-cable-colour-code) for the display
harness wire colours (`GND` black, `VCC` 3.3 V red, `SCLK` white, `SDA`/MOSI green,
`RST` yellow, `DC` light blue, `CS` white, `BLK` white → `GPIO21`).

The four eye pins carry **logic signals for transistor stages**, not LED current.
Both eyes share R/G/B/W, with individual current limiting for the LED branches.
See [Eye lighting](eyes.md#wiring-shared-control-separate-led-branches).

## Four-wire hinge link (`J_HELM`, regulator in the helmet)

No voltage regulator sits inside the mask: a regulated **3.3 V** buck converter in
the helmet (minimum 500 mA for S3 peaks; **≥ 800 mA–1 A** recommended for ~300 mA
continuous plus Wi-Fi bursts) feeds the mask across four hinge wires:

| `J_HELM` pin | Signal | Suggested wire | Mask connection |
| --- | --- | --- | --- |
| 1 | `+3.3 V` | Red, AWG 22–24 | ESP32 `3V3` (pad 2), Display `VCC`, IMU `VCC`, eye LED anodes / white `+`, `EN` pull-up |
| 2 | `GND` | Black, AWG 22–24 | ESP32 `GND` (pads 1, 40, EPAD 41), Display `GND` & `CS`, IMU `GND`, MOSFET sources, `J_USB` pin 4 |
| 3 | `UART TX` | Green, 3.3 V logic (label clearly vs. `J_USB`) | ESP32 `GPIO17` (pad 10) → helmet main-controller `RX` |
| 4 | `UART RX` | White, 3.3 V logic (label clearly vs. `J_USB`) | Helmet main-controller `TX` → ESP32 `GPIO18` (pad 11) |

## MPU-92.65 IMU wiring (`I²C`)

Connect the blue 10-pin MPU-92.65 / MPU-6500 / MPU-9250 breakout to the S3 `I²C` pins:

- `VCC` → `+3.3 V`, `GND` → `GND`
- `SDA` → `GPIO8` (pad 12), `SCL` → `GPIO9` (pad 17)
- `NCS` → leave open or tie to `+3.3 V` (**never tie to `GND`**, which forces SPI mode)
- `AD0` → leave open or tie to `GND` (`0x68`; tie to `3.3 V` for `0x69`)
- `EDA`, `ECL`, `INT`, `FSYNC` → `NC`
- **Pull-ups:** no external I²C pull-up resistors are needed — the blue MPU-92.65 breakout includes on-board pull-ups on `SDA`/`SCL`. Connect pads 12 and 17 directly.
- Verify the soldered IMU with `pio run -e imu_test_esp32s3 -t upload` (`src/imu_test/main.cpp`).

## Mask bill of materials (BOM)

| Qty | Component | Role / notes |
| --- | --- | --- |
| 1 | `ESP32-S3-WROOM-1/1U-N16R8` | Bare mask controller module |
| 1 | `ST7789` 240 × 135 IPS display | SPI HUD (`CS` tied to `GND`, `BLK` → `GPIO21`) |
| 1 | `MPU-92.65` IMU breakout | 10-pin blue `I²C` module (`0x68`) |
| 2 + 2 | Common-anode RGB LEDs + two-pin white LEDs | Left and right eye lighting (`+3.3 V`) |
| 4 | `AO3400` logic-level N-MOSFET (`SOT-23`) | Shared low-side eye switches (1× per R/G/B/W channel, max. 40 mA) |
| 4 | `100 Ω` resistors | MOSFET gate series resistors |
| 5 | `10 kΩ` resistors | `4×` MOSFET gate pull-downs + `1×` `R_EN` (pad 2 `3V3` ↔ pad 3 `EN`) |
| 2 | `68 Ω` resistors | Eye Red cathode series resistors (L + R) |
| 4 | `10–15 Ω` resistors *(starting value, measure!)* | Eye Green (`2×`) & Blue (`2×`) cathode series resistors |
| 2 | Resistors sized for the actual white LEDs | White LED cathode series resistors (L + R) |
| 2 | `22 Ω` resistors | Native USB `D−` (`GPIO19` pad 13) & `D+` (`GPIO20` pad 14), close to module |
| 3 | Capacitors (`10 µF ≥ 6.3 V`, `100 nF`, `1 µF`) | `10 µF // 100 nF` (pad 2 `3V3` ↔ pad 1 `GND`); `1 µF` (pad 3 `EN` ↔ pad 1 `GND`) |
| 2 | 4-pin keyed connectors (`J_HELM`, `J_USB`) | Hinge harness + data-only USB service header (`VBUS` NC) |

## Bench power and minimum module circuit

<details>
<summary>Power, USB and BOOT/RESET connection overview</summary>

![S3-N16R8 logical power and connector overview](../assets/wiring/esp32s3-n16r8-mask-wiring.png)

This earlier overview groups functions symbolically. Use the physical module
pinout above and the pad table for locating solder connections.

</details>


The module has no DevKit regulator: feed its **3V3 pad with 3.3 V**, never with USB
5 V. Connect all module grounds, including the exposed ground pad in a PCB assembly.
Use at least 10 µF plus a local 100 nF bypass near the supply input. The PSU must
supply the module's current peaks; Espressif recommends at least 500 mA supply
capability for the S3, with additional capacity for the display and LEDs.

EN must not float: connect a `10 kΩ` pull-up directly from pad 2 (`3V3`) to pad 3 (`EN`)
and a `1 µF` capacitor from pad 3 (`EN`) to pad 1 (`GND`). **Physical RESET and BOOT buttons
are not required for normal USB uploads**: Native USB Serial/JTAG handles auto-reset into
and out of download mode automatically, and `GPIO0` (pad 27) already has an internal pull-up.
Keep `GPIO0`, `GPIO46`, `GPIO3` and `GPIO45` free (`GPIO46` keeps its default pull-down).
If a brand-new or crashed firmware ever prevents automatic USB enumeration, simply bridge
pad 27 (`GPIO0`) to `GND` and briefly tap pad 3 (`EN`) to `GND` with tweezers or a jumper wire.
No eFuse changes are required by this plan.

These are bring-up component values; confirm the rail rise time and reset operation
on the actual assembled module. For layout, keep the PCB antenna area clear of
copper, wires and the metal helmet; the 1U variant requires the correct external
antenna. See [Espressif hardware design guidelines](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32s3/schematic-checklist.html).

## Custom four-pin USB connector

**The numbering below is our own connector assignment**, not a universal four-pin
header standard. Mark pin 1 and use a keyed connector or a clearly documented view.

| J_USB pin | USB cable / adapter signal | Module connection |
| --- | --- | --- |
| 1 | VBUS, +5 V from the USB host | **Not connected** in this bench-powered setup |
| 2 | D− | 22 Ω in series to GPIO19, module pad 13 |
| 3 | D+ | 22 Ω in series to GPIO20, module pad 14 |
| 4 | GND | Module GND and bench PSU negative |

The USB host and module need the shared ground. Supply comes exclusively from
the bench PSU; USB VBUS must not feed 3V3 or be tied to the PSU output. An eventual
USB-powered design needs its own regulated 5 V-to-3.3 V power path and supply
selection. For a production self-powered USB device, review VBUS sensing and
attach/detach requirements separately; this is a short-cable bench programming
connection using the hardware USB Serial/JTAG controller.

Place both 22 Ω series resistors near the module and keep D+/D− short and routed
as a pair. Do not swap them: **S3 D− = GPIO19; D+ = GPIO20**, unlike the C3 pin pair.
Add suitable USB ESD protection at the connector for a permanent PCB. Use a proper
USB data cable/adapter. If the four-pin connector is later replaced by a raw USB-C
receptacle, its CC resistors and connector wiring must also be designed.
See [USB Serial/JTAG documentation](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/usb-serial-jtag-console.html).

## Program and check

1. Check supply, ground, EN/BOOT wiring and the module marking before applying power.
2. Set the bench supply to 3.3 V; connect the USB data header with VBUS left isolated.
3. For the first download, hold BOOT, press/release RESET, then release BOOT.
   With BOOT low during reset and GPIO46 low, the ROM downloader can enumerate over USB.
4. Find the device with `pio device list`, then build/upload from the project root:

   ```powershell
   pio run
   pio run -e mask_esp32s3 -t upload --upload-port COM7
   pio device monitor -e mask_esp32s3 --port COM7
   ```

   Replace COM7 with the actual USB port. After the initial application starts,
   USB serial may re-enumerate; check the port again if necessary.
5. Reset normally with BOOT released. Check the detected flash/PSRAM sizes, HUD
   colour/mirroring and the four shared eye outputs. Repeat manual BOOT/RESET if
   an application prevents automatic USB download.

This work prepares the module target, display, local I²C IMU gyro parallax, eye lighting and USB console.
**The UART framing/link to the main controller is still unimplemented**; its GPIOs are
reserved in `include/mask/boards/pins_esp32s3.hpp`. Distance/load flank bars remain mocked.
No IMU interrupt or audio pins have been allocated, leaving room for later additions.

## Illustration and sources

The physical pinout adapts [atomic14's original diagram](https://github.com/atomic14/esp32-s3-pinouts),
available as a sharp [vector PDF](../assets/wiring/reference/atomic14-esp32-s3.pdf).
The source drawing labels its module WROOM-2; the physical pad arrangement was
checked against the [WROOM-1/1U datasheet](https://documentation.espressif.com/esp32-s3-wroom-1_wroom-1u_datasheet_en.pdf),
and the project image identifies WROOM-1-N16R8. The adaptation replaces alternate
function tags with project assignments and marks Octal-PSRAM pads unavailable.

The original diagram and adapted physical pinout are **CC BY-SA 4.0**, separately
from the firmware's MIT license. See [source and license records](../assets/wiring/SOURCES.md).
Built-in Imagegen produced the annotation; its [prompt](../assets/wiring/esp32s3-n16r8-module-pinout.prompt.txt)
is retained alongside the image. The earlier logical overview and its
[prompts](../assets/wiring/esp32s3-n16r8-mask-wiring.prompt.txt) remain available
for the power/connector explanation. Neither illustration is a fabrication drawing.
