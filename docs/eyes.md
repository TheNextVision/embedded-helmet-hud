# Eye lighting

**Status: module implemented; pin assignment and resistor values still provisional.**

Each eye carries one 4-pin RGB LED and one white LED. Both eyes share four PWM signals
(R/G/B/W), driven by `src/mask/eyes/`.

## Concept

* **Common-anode RGB LEDs.** The anode is the shared pin; each colour has its own
  cathode. The white LED has a separate anode and cathode.
* **One low-side switch per channel (shared by both eyes).** Four logic-level
  N-MOSFETs (`AO3400`, one per R/G/B/W channel) pull the cathodes of both eyes
  to ground. The ESP32-S3 GPIO only drives the MOSFET gate (~40 mA max per
  channel, ~2 mV drop across the MOSFET).
* **Both eyes in sync.** Left and right always show the same colour and effect;
  each eye branch keeps its own cathode series resistor before joining at the
  shared MOSFET drain.

## LED specifications

### RGB LEDs

| Property | Value |
| --- | --- |
| Type | 4-pin rectangular RGB LED, 2 × 5 × 5 mm, diffused lens |
| Viewing angle | 120° |
| Polarity | common anode (shared anode, one cathode per colour) |
| Forward voltage | 3.0–3.3 V per the listing |
| Pin 1 | red cathode |

### White LEDs

Each eye has a separate two-pin white LED. Connect its anode to `+3.3 V` and
its cathode through its own series resistor to the shared white-channel MOSFET
(`Q4`). Choose the resistance from the actual LED's forward voltage and rated current.

## LED rail: 3.3 V

During S3 module bring-up, the mask is fed with **3.3 V from the bench PSU**;
USB VBUS is isolated. Later, the main controller supplies that 3.3 V rail through
the hinge. The eye LEDs use the same 3.3 V rail, with suitable transistor stages.
See [S3 module wiring](s3-module-wiring.md) for the current connections.

That rail is tight for the RGB part. With Vf specified at 3.0–3.3 V, green and blue have
almost no headroom: after the switch's drop, only 0–0.3 V remains across the series
resistor. Practical consequences:

* **Red** (Vf ≈ 2.0 V) is unproblematic and keeps a normal series resistor.
* **Green/blue** light up, but brightness varies from sample to sample and drops as soon
  as the 3.3 V rail sags. Measure each channel and choose its resistor individually.
* **White LEDs** also need sufficient voltage across the series resistor. Check the actual forward voltage at the intended current.

Use a **logic-level N-MOSFET** (e.g. AO3400) rather than a bipolar transistor: its
on-resistance costs millivolts, while an NPN loses roughly 0.2 V of Vce(sat) — which is
most of the available margin here.

If the green/blue channels turn out too dim or too uneven, the clean fix is a small
3.3 V → 5 V boost module inside the mask that feeds only the LED anodes (about 270 mA
drawn from 3.3 V at full white). Running a 5 V wire through the hinge is the alternative.
Both are fallbacks, not requirements — try the 3.3 V rail first and measure.

## Why transistors are required

* An ESP32-S3 GPIO is a 3.3 V logic pin with a recommended continuous current of about
  20 mA and a limited total per chip. Eight LEDs at 15–20 mA each would exceed that.
* The GPIO stays a clean logic signal; the LED current flows through the transistor.
* At 3.3 V the switch's voltage drop matters, which is why the MOSFET is preferred over
  an NPN stage (see above).

## Wiring (shared MOSFET per colour, separate LED series resistors)

Each R/G/B/W GPIO drives one shared low-side logic-level N-MOSFET (`AO3400`),
switching both eyes simultaneously. **Keep separate series resistors for each
eye branch** so LED forward-voltage tolerances do not unbalance current between
left and right; tie the two cathode resistors together at the shared MOSFET
drain. Do not use one shared resistor in the RGB common-anode lead.

```text
  RGB left common anode ── +3.3 V     RGB right common anode ── +3.3 V
  left colour cathode                right colour cathode
          │                                  │
      R_series L                         R_series R
          │                                  │
          └──────────────┬───────────────────┘
                       drain
                   1× AO3400 (shared)
                   source ── GND
                   gate
                     │
                   100 Ω ── shared colour GPIO
                     │
                   10 kΩ ── GND
```

* Repeat for R, G, B and the white LEDs (4× `AO3400`, 4× `100 Ω`, 4× `10 kΩ`
  plus 8× individual `R_series` resistors in total).
* All sources and controller grounds share GND. Each MOSFET gate has a `10 kΩ`
  pulldown to ground so the LEDs stay off while the GPIO floats.
* With these low-side N-MOSFET stages, **GPIO high = LED on**.
  `pins::kEyeActiveHigh` in the board pin header is therefore `true`.
* LED current flows through the MOSFETs, not through the GPIOs.

## Series resistors (3.3 V rail)

`R = (3.3 V − Vf) / I`, MOSFET drop neglected:

| Channel | Vf | Target current | Calculated | Use |
| --- | --- | --- | --- | --- |
| Red | 2.0 V | 20 mA | 65 Ω | 68 Ω |
| Green | 3.0 V | 20 mA | 15 Ω | 10–15 Ω, measure |
| Blue | 3.0 V | 20 mA | 15 Ω | 10–15 Ω, measure |
| White LED | depends on part | per datasheet | calculate from measured Vf | size R18/R19 for the actual LEDs |

The green and blue values are **starting points**, not fixed numbers: the current changes
by ~7 mA for every 0.1 V of Vf difference. Measure one channel with a multimeter before
soldering all four, and check that the 3.3 V rail does not sag below ~3.2 V under load.

At full output the RGB branches budget about **120 mA** (6 × 20 mA). Add the
current of both white LEDs, the ESP32-S3 and the display. The 3.3 V feed through the hinge must
handle roughly 300 mA in total.

## Pins (provisional)

| Channel | ESP32‑S3 | classic ESP32 | ESP32‑C3 |
| --- | --- | --- | --- |
| R | GPIO 4 | GPIO 4 | — |
| G | GPIO 5 | GPIO 5 | — |
| B | GPIO 6 | GPIO 13 | — |
| W | GPIO 7 | GPIO 14 | — |
| Scope | both eyes | both eyes | pin plan pending |

These are the defaults in `include/mask/boards/pins_*.hpp`; the board selected by the
environment decides which set is compiled. The S3-N16R8 eye pins avoid the display
(GPIO11–14), native USB (GPIO19/20) and reserved UART/I2C signals and the classic-ESP32 set avoids its display pins.

All four pins are shared by both eyes. The former right-eye GPIOs (ESP32:
21/22/25/26, S3: 15/16/17/18) are no longer eye outputs; join both eyes'
cathode branches (after each eye's own series resistor) to the shared MOSFET
drain per colour channel before using this firmware on hardware.
S3 GPIO17/18 are now reserved for the main-controller UART. Each of the four
MOSFET gates keeps its `100 Ω` series resistor and `10 kΩ` pulldown.

The C3 has six LEDC channels, enough for this four-channel backend. Eye pins remain
unassigned and `MASK_ENABLE_EYES=0` until the board's display/UART/debug pin plan is
settled; see [hardware.md](hardware.md#esp32-c3-hud-supported-current-eye-backend-disabled).

Confirm every pin against the real harness; no other file hard-codes one.

## PWM and gamma

* LEDC, **5 kHz**, **8-bit** resolution — above the audible range and fine for LEDs.
* One LEDC channel per output; all four share the same frequency and resolution.
* Output is gamma-corrected (γ ≈ 2.0) before it reaches the PWM register, so a breathing
  fade looks linear to the eye instead of jumping at the dark end.
* Duty cycles are cached: unchanged channels are not rewritten every loop iteration.

## Effects and API

```cpp
namespace eyes {
    struct Color { uint8_t r, g, b, w; };

    void init();
    void set_color(Color color);
    void set_brightness(uint8_t level);   // 0..255, on top of the effect
    void set_startup_flicker(bool enabled);
    void set_power(bool on, uint32_t now_ms);
    State state(uint32_t now_ms);
    void update(uint32_t now_ms);         // call from the main loop
}
```

* Eyes boot OFF. Stored-in-RAM defaults: cyan-blue (`0, 120, 255`), white channel
  `160`, brightness `200`, startup flicker enabled.
* Only an OFF-to-ON transition starts an optional 780 ms startup sequence with
  two slower interruptions; after that
  the eyes stay solid. Repeated ON commands, colour changes and reconnection do not
  restart the sequence. There are no periodic user-selectable effects.
* During an actual OTA transfer only, a temporary green indicator pulses slowly
  (2.8 s period). It also works when user power is OFF. User values are preserved
  and restored on error; after success the indicator stays until reboot.
* The shared sequence is generated from `web/eyes.json`; see
  [mobile web control](web-control.md). Timing uses unsigned elapsed time and
  handles the `millis()` rollover. `update()` is non-blocking.

## Simulator

`eyes_hal` has a no-op backend for the PC build, so the same effect code compiles and
runs without hardware. The simulator verifies timing and state handling, not light
output; wiring and colour balance still have to be checked on the helmet.

## Open points

* Confirm the pin assignment against the final harness and update `pin_config.hpp`.
* Measure Vf and current of the actual LEDs; pick the green/blue/white resistors accordingly.
* Confirm the 3.3 V feed can supply ~300 mA and stays above ~3.2 V under load.
* Decide whether a local 5 V boost is needed for the green/blue channels.
* Optional: show the eye state in the HUD (status hex or micro text).
