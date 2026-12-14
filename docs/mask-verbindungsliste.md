# Iron Man Mask — Sorted Soldering & Connection List

This list is sorted by **soldering order**. All component designators (`U1–U3`, `J1–J2`, `Q1–Q4`, `R1–R19`, `C1–C3`) match the Altium/KiCad schematic 1:1:

- **Interactive schematic (switchable: Altium EDA & Module view Pads 1–40, with progress checklist):** [docs/mask-wiring-diagram.html](mask-wiring-diagram.html)
- **Schematic Altium EDA (PNG / SVG):** [esp32s3-mask-complete-wiring.png](../assets/wiring/esp32s3-mask-complete-wiring.png) · [esp32s3-mask-complete-wiring.svg](../assets/wiring/esp32s3-mask-complete-wiring.svg)
- **Module View Pads 1–40 (PNG / SVG):** [esp32s3-mask-physical-wiring.png](../assets/wiring/esp32s3-mask-physical-wiring.png) · [esp32s3-mask-physical-wiring.svg](../assets/wiring/esp32s3-mask-physical-wiring.svg)

---

## 1. Power, Ground & Reset RC (`U1`, `J1`, `C1–C3`, `R1`)

> The 3.3 V regulator (≥ 800 mA recommended, min. 500 mA) sits **in the helmet**, not in the mask. Exactly **4 wires** pass through the hinge (`J1`): `+3.3 V`, `GND`, `UART TX`, `UART RX`.

| # | From | Via Component | To | Wire / Note |
| --- | --- | --- | --- | --- |
| 1 | `U1` Pad 1, Pad 40, Pad 41 (EPAD) | direct | `GND` (star ground) | Make sure to solder **bottom thermal EPAD 41** cleanly to `GND` |
| 2 | `J1` Pin 1 (`+3.3 V`) | direct (hinge) | `U1` Pad 2 (`3V3`) + `+3.3 V` rail | Red, AWG 22–24 |
| 3 | `J1` Pin 2 (`GND`) | direct (hinge) | `U1` Pad 1 (`GND`) + `GND` rail | Black, AWG 22–24 |
| 4 | `U1` Pad 2 (`3V3`) | **`C1` (`10 µF`, ≥ 6.3 V)** | `U1` Pad 1 (`GND`) | Bulk decoupling directly at module (`+` to `3V3`, `−` to `GND`) |
| 5 | `U1` Pad 2 (`3V3`) | **`C2` (`100 nF` ceramic)** | `U1` Pad 1 (`GND`) | Directly in parallel with `C1` close to Pad 2 / Pad 1 |
| 6 | `U1` Pad 2 (`3V3`) | **`R1` (`10 kΩ`)** | `U1` Pad 3 (`EN`) | Mandatory pull-up so `EN` never floats |
| 7 | `U1` Pad 3 (`EN`) | **`C3` (`1 µF` ceramic)** | `U1` Pad 1 (`GND`) | Mandatory RC reset delay at power-on |

---

## 2. Native USB Service Header (`J2`, `R2`, `R3`)

> No `RESET`/`BOOT` buttons required: Native USB Serial/JTAG handles auto-reset for `pio run -t upload`. Only for emergency recovery (bricked flash/crash), briefly touch Pad 27 (`GPIO0`) and Pad 3 (`EN`) to `GND` with tweezers.

| # | From | Via Component | To | Wire / Note |
| --- | --- | --- | --- | --- |
| 8 | `J2` Pin 1 (`VBUS +5 V`) | **OPEN / INSULATED (`NC`)** | — | **Never** connect to `+3.3 V` or `U1`! |
| 9 | `J2` Pin 2 (`USB D−`) | **`R2` (`22 Ω`)** | `U1` Pad 13 (`GPIO19`) | **White** (`R2` close to Pad 13; do not swap `D−` with `D+`) |
| 10 | `J2` Pin 3 (`USB D+`) | **`R3` (`22 Ω`)** | `U1` Pad 14 (`GPIO20`) | **Green** (`R3` close to Pad 14) |
| 11 | `J2` Pin 4 (`GND`) | direct | `GND` | Common ground with PC while flashing |

---

## 3. HUD Display `ST7789` 240 × 135 (`U2`) — *no resistors needed*

> Label the three **white** wires (`SCL`, `CS`, `BLK`) clearly **before trimming**! `SDA` on the display is SPI MOSI (not I²C).

| # | From (`U2` Display) | Via Component | To (`U1` / Rail) | Wire Color & Note |
| --- | --- | --- | --- | --- |
| 12 | `U2` Pin `GND` | direct | `GND` | **Black** |
| 13 | `U2` Pin `VCC` | direct | `+3.3 V` rail | **Red** |
| 14 | `U2` Pin `SDA` (MOSI) | direct | `U1` Pad 19 (`GPIO11`) | **Green** (SPI2 MOSI) |
| 15 | `U2` Pin `SCL` (SCLK) | direct | `U1` Pad 20 (`GPIO12`) | **White ⚠️ label!** (SPI2 SCLK, 40 MHz) |
| 16 | `U2` Pin `DC` | direct | `U1` Pad 21 (`GPIO13`) | **Light Blue** (Data / Command) |
| 17 | `U2` Pin `RES` (RST) | direct | `U1` Pad 22 (`GPIO14`) | **Yellow** (Display Reset) |
| 18 | `U2` Pin `CS` | direct | `GND` | **White** (`TFT_CS = -1`, permanently enabled) |
| 19 | `U2` Pin `BLK` | direct | `U1` Pad 23 (`GPIO21`) | **White ⚠️ label!** (Backlight ON/OFF & PWM, `TFT_BL=21`) |

---

## 4. IMU `MPU-92.65` (`U3`) — *no external I²C pull-ups needed*

> The blue `MPU-92.65` breakout already includes on-board pull-ups. Verify afterwards with `pio run -e imu_test_esp32s3 -t upload`.

| # | From (`U3` IMU) | Via Component | To (`U1` / Rail) | Note |
| --- | --- | --- | --- | --- |
| 20 | `U3` Pin `VCC` | direct | `+3.3 V` rail | 3.3 V only |
| 21 | `U3` Pin `GND` | direct | `GND` | Common ground |
| 22 | `U3` Pin `SDA` | direct | `U1` Pad 12 (`GPIO8`) | **Blue** (Qwiic standard, I²C data) |
| 23 | `U3` Pin `SCL` | direct | `U1` Pad 17 (`GPIO9`) | **Yellow** (Qwiic standard, I²C clock 100 kHz) |
| 24 | `U3` Pin `AD0` | direct | `GND` (or open) | Locks I²C address to `0x68` |
| 25 | `U3` Pin `NCS` | direct | `+3.3 V` (or open) | **NEVER** tie to `GND` (would select SPI instead of I²C!) |
| 26 | `U3` Pins `EDA`, `ECL`, `INT`, `FSYNC` | **OPEN (`NC`)** | — | Not needed (polling) |

---

## 5. Eye Drivers `4× AO3400` (`Q1–Q4`, `R4–R19`)

> **1 MOSFET per color channel** shared by both eyes (`GPIO high = LED ON`). **Mandatory:** Each eye keeps its own current-limiting resistor in the cathode branch — only **after** both resistors do Left & Right join at the MOSFET's `Drain (Pin 3)`.
>
> **AO3400 SOT-23 (top view):** Pin 1 = Gate (bottom-left) · Pin 2 = Source (bottom-right → `GND`) · Pin 3 = Drain (top-center).  
> **4-pin RGB LED (2×5×5 mm):** Pin 1 = Red cathode · Pin 2 (longest leg) = `+CA` (`+3.3 V`) · Pin 3 = Green cathode · Pin 4 = Blue cathode.

| # | Channel | Signal (`U1`) | Gate-R & PD | MOSFET (`SOT-23`) | Cathode Resistors (L & R) → `Drain (3)` | Anodes (`+`) |
| --- | --- | --- | --- | --- | --- | --- |
| 27 | **Red (`R`)** | `U1` Pad 4 (`GPIO4`) | `R4` (`100 Ω`) + `R8` (`10 kΩ` → `GND`) | `Q1` (`S→GND`) | `R12` (**`68 Ω`** Left) + `R13` (**`68 Ω`** Right) | RGB Pin 2 `+CA` → `+3.3 V` |
| 28 | **Green (`G`)** | `U1` Pad 5 (`GPIO5`) | `R5` (`100 Ω`) + `R9` (`10 kΩ` → `GND`) | `Q2` (`S→GND`) | `R14` (**`10–15 Ω*`** Left) + `R15` (**`10–15 Ω*`** Right) | RGB Pin 2 `+CA` → `+3.3 V` |
| 29 | **Blue (`B`)** | `U1` Pad 6 (`GPIO6`) | `R6` (`100 Ω`) + `R10` (`10 kΩ` → `GND`) | `Q3` (`S→GND`) | `R16` (**`10–15 Ω*`** Left) + `R17` (**`10–15 Ω*`** Right) | RGB Pin 2 `+CA` → `+3.3 V` |
| 30 | **White (`W`)** | `U1` Pad 7 (`GPIO7`) | `R7` (`100 Ω`) + `R11` (`10 kΩ` → `GND`) | `Q4` (`S→GND`) | `R18` (Left) + `R19` (Right), size per LED | White LED anodes `+` → `+3.3 V` |

*\* Starting values for `G`/`B`: measure current per branch before final soldering (target ~15–20 mA). Size `W` resistors according to the forward voltage and rated current of the actual white LEDs.*

---

## 6. Helmet UART (`J1` Pins 3 & 4) — *no resistors needed*

| # | From | Via Component | To | Wire / Note |
| --- | --- | --- | --- | --- |
| 31 | `U1` Pad 10 (`GPIO17`, `UART_TX`) | direct (hinge `J1` Pin 3) | Main controller `RX` (in helmet) | **Green**, 3.3 V logic (clearly distinguish `J1` from `J2`/USB) |
| 32 | Main controller `TX` (in helmet) | direct (hinge `J1` Pin 4) | `U1` Pad 11 (`GPIO18`, `UART_RX`) | **White**, 3.3 V logic (clearly distinguish `J1` from `J2`/USB) |

---

## 7. Restricted & Boot Pins on `U1` (DO NOT connect!)

- **Pads 28, 29, 30 (`GPIO35, GPIO36, GPIO37`):** Reserved internally for 8 MB Octal PSRAM — **never connect!**
- **Pads 15, 16, 26, 27 (`GPIO3, GPIO46, GPIO45, GPIO0`):** Boot/strapping pins — leave unconnected.
- **Unused GPIO pads (`8, 9, 18, 24–25, 31–39`):** Leave unconnected.

---

## 8. Compact Bill of Materials by Designator

| Designator | Qty | Value / Type | Position / Function |
| --- | --- | --- | --- |
| `U1` | 1× | `ESP32-S3-WROOM-1/1U-N16R8` | Mask controller (incl. EPAD 41 to `GND`) |
| `U2` | 1× | `ST7789` 240 × 135 IPS | HUD display (SPI2, 40 MHz) |
| `U3` | 1× | `MPU-92.65` IMU breakout | 10-pin blue board, I²C (`0x68`) |
| `J1`, `J2` | 2× | 4-pin plug/socket (keyed) | `J1` = Hinge `J_HELM` · `J2` = USB `J_USB` |
| `Q1–Q4` | 4× | `AO3400` N-MOSFET (`SOT-23`) | Low-side switches for `R`, `G`, `B`, `W` |
| `D1L/R`, `D2L/R` | 2× + 2× | 4-pin RGB LEDs (`+CA`) + 2-pin white LEDs | Left & right eye lighting |
| `R1` | 1× | `10 kΩ` | `EN` pull-up (`U1` Pad 2 ↔ Pad 3) |
| `R2`, `R3` | 2× | `22 Ω` | USB `D−` / `D+` (`U1` Pads 13/14 ↔ `J2` 2/3) |
| `R4–R7` | 4× | `100 Ω` | MOSFET gate series resistors (`U1` Pads 4–7 ↔ `Q1–Q4`) |
| `R8–R11` | 4× | `10 kΩ` | MOSFET gate pull-downs (`Gate` ↔ `GND`) |
| `R12`, `R13` | 2× | `68 Ω` | Red cathode resistors (L & R) |
| `R14–R17` | 4× | `10–15 Ω` | Green/Blue cathode resistors (L & R) |
| `R18`, `R19` | 2× | per white LED | White cathode resistors (L & R) |
| `C1` | 1× | `10 µF` (≥ 6.3 V) | `3V3` bulk decoupling (`U1` Pad 2 ↔ `GND`) |
| `C2` | 1× | `100 nF` (ceramic) | `3V3` high-frequency decoupling (`U1` Pad 2 ↔ `GND`) |
| `C3` | 1× | `1 µF` (ceramic) | `EN` reset RC delay (`U1` Pad 3 ↔ `GND`) |
