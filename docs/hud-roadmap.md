# HUD Roadmap

Persistent state and backlog for the continuous HUD feature loop. Every entry
follows the rules in [AGENTS.md](../AGENTS.md): English documentation, 1:1
firmware / web app / Design Lab parity, and real-sensor-only telemetry.

## Current State

- 240 × 135 RGB565 software vector HUD in `src/mask/hud/`, rendered identically
  on the ESP32-S3 ST7789 panel and the SDL2 simulator.
- Eight switchable modes: Mark 46 Pro, Combat, Flight, Radar, 3D Suit Core,
  Stealth, Mark II Test-Flight, and Mark III Classic.
- Shared optics and motion: 4-layer damped-spring gyro parallax, 3-step glow,
  four selectable 1.55 s boot animations (Mark VII Assembly, J.A.R.V.I.S. Wake,
  Power Surge, Nano Weave), 580 ms faceplate fly-out, ToF range lock,
  J.A.R.V.I.S. message push, OTA uplink overlay, and three battle-damage models
  (structural, thermal, signal) with a bespoke drawing and film-source plate on
  every mode. The 24 complete damage-chain frames are pixel-identical between
  firmware and the Design Lab. Anti-aliased strokes are on by default
  (`aaLines`) and can be switched off; text and h/v lines stay crisp. Primary
  numeric values (Mark 46 distance, Combat RNG, Flight G/ToF, Mark III gauges
  and the Stealth clock) use the 5x7 `draw_text_big()` font. ToF, G-load and
  heading are stabilised (80 ms EMA, 8 mm / 250 ms ToF window, 0.05 g and
  1° steps) with a 90 ms digit roll and a 400 ms ToF trend tint. The phosphor
  trails, Flight bank/slip/head-vector centre, motion declutter and idle glint
  were removed on user request; the Flight centre is back to its pre-WP10
  form and only halo breathing remains. The Mark 46 hex cluster
  shows five real subsystem states (I/T/A/E/C) from `hud_status.hpp`, with
  OK/degraded/fault tones, an unsynced-clock blink and the unchanged boot
  reveal. The alert stack adds a four-entry Info/Caution/Warning queue with
  edge-triggered monitors, latched warnings, Master Caution and acknowledgement.
  Optional head gestures (`gestures`, NVS `hudges`) drive nod-ack, shake-dismiss
  and tilt-hold mode changes with a reticle arc/ring, all from one pure detector
  shared with the Design Lab. A settled steady HUD adds deterministic halo
  breathing. Legibility profiles (`profile`, NVS `hudprof`) add Day
  (lifted LUT, 2 px AA, no halos, backlight floor 230), Night (backlight cap 110,
  halos ×0.6) and AutoClock (Day 08:00–18:00 with a valid clock).

## Completed

- [x] **Legibility profiles (WP17)** — `hud_profile.hpp` resolves Standard,
  Day, Night and AutoClock and owns the Day LUT, 2 px AA width, halo policy and
  the 230/110 backlight bounds. Day is one final pixel pass; Night never remaps
  a mode palette. `profile` defaults Standard (`hudprof`, `profile`) and
  round-trips through NVS, `/api/state`, the web app and the Lab. Tests pin the
  LUT, backlight, AutoClock boundaries and Lab fixture; all 56 goldens stayed
  identical. The ambient light sensor remains new hardware and is not
  implemented.
- [x] **Halo breathing (WP16, reduced)** — the 8000 ms glint and its 2 px
  diagonal band were removed on user request. `hud_alive.hpp` now owns only the
  0.4 Hz halo breathing; the Canvas scales halos without touching cores, and a
  settled steady frame is required. Tests pin the breath value, real Canvas halo
  scaling, steady-frame breathing with unchanged core pixels and Lab parity.
- **Motion declutter (WP15, descoped)** — the feature and its
  `declutter` setting were removed on user request. The outer HUD no longer
  fades when the head turns; boot, fly-out and steady frames keep their authored
  opacity.
- [x] **Head gestures (WP13)** — `hud_gesture.hpp` is one pure detector for
  nod (pitch ±60 °/s, one crossing each sign inside 900 ms, |yaw| < 40 °/s),
  shake (the symmetric yaw rule) and tilt-hold (|roll| > 25° for 1.2 s with
  rates below 20 °/s). A 1.5 s cooldown follows every gesture and the tilt
  latch re-arms below 20°. The opt-in setting defaults off and round-trips NVS
  `hudges`, JSON `gestures`, the web app and the Lab. Nod acks the visible
  latched warning, shake dismisses the visible Info/Caution, and tilt requests
  the next/previous mode through the persisted `web_control` path (NVS, revision
  and eye sync included). The reticle arc, `ACK`/`DISMISS`/`MODE` labels and
  the 150 ms r 26 → 34 ring use the phosphor palette. Tests pin detection,
  rejection, cooldown, off, setting round-trip, real pixels and Lab parity; all
  56 mode goldens stayed identical.
- [x] **Alert Stack / Master Caution (WP12)** — `hud_alert.hpp` owns a
  four-slot typed queue, priority-aware overflow, edge-triggered IMU-loss,
  temperature, FPS, PSRAM and Wi-Fi monitors with hysteresis, latched Warnings,
  timed Info/Caution and the ack rule that removes only the visible latched
  warning, leaving hidden `+N` warnings and timed entries. The
  y 106–124 box grows from 8 px to 224 px in 120 ms, types at 18 ms per
  character, shows `+N`, uses cyan/amber/red headers and flashes a 1 px red
  screen border at 2 Hz for 3 s or until ack. `action=ack` works from the web
  API, the web app and the Lab; native/render/API tests and `labparity` pin the
  package. All 56 mode goldens stayed identical. FPS was not measured (no S3
  board attached).
- [x] **Mark 46 Status Hexes (WP11)** — `hud_status.hpp` classifies the five
  existing `HudInput` subsystems: I (IMU), T (ToF), A (AP), E (Eyes) and C
  (Clock). OK is cyan; IMU loss is a red fault (`SIM` footer), out-of-range ToF
  is amber and proximity is red, zero AP clients is dim blue, Eyes off is dim
  cyan and an unsynced clock keeps a dim amber outline while its C blinks at
  1 Hz. The letters replace the
  centre dots and the original boot reveal timing is unchanged. The Design Lab
  mirrors the same table and geometry in `STATUS_SYM`; a native classification
  table, a five-glyph pixel test and `labparity` pin both sides. All seven
  Mark46 goldens moved, 49 stayed. FPS was not measured (no S3 board attached).
- **Flight centre (WP10, descoped)** — the bank scale, slip/skid ball and
  head-rate vector were removed on user request. The Flight centre is back to
  its pre-WP10 form: pitch ladder, reticle, compass and readouts only. The seven
  Flight golden hashes moved; the other 49 stayed.
- **Phosphor persistence (WP9, descoped)** — the trail buffer and its
  `trails` setting were removed on user request. No greenish filled areas stay
  behind when the centre HUD is gone; all modes draw only the current frame.
- [x] **Stabilised Readouts (WP8)** — `hud_readout.hpp` holds a jittering ToF
  sample (80 ms EMA; display moves on an 8 mm jump or after 250 ms), steps
  G-load in 0.05 g and heading in 1°. Primary values roll changed digits over
  90 ms and ToF tints cyan/amber on growth/shrink for 400 ms. The Design Lab
  mirrors the rules, a native fixture pins the sequence, and `labparity`
  compares both sides on the same fixture. Golden baseline: 15 boot hashes
  moved (the ToF readout returns from the proximity frame), 41 unchanged.
- [x] **5x7 Numeric Readouts (WP7)** — `draw_text_big()` draws primary values
  with a 5x7 glyph table and a 6 px advance; labels stay 3x5. Mark 46 distance,
  Combat RNG, Flight G/ToF, Mark III gauge values and the Stealth clock use it.
  The Design Lab's `FONT_5X7` / `drawBigText()` table is byte-identical, and
  `test/web/font5x7.test.mjs` fails on any difference. Golden baseline
  regenerated: 30 hashes moved in those five modes, 26 stayed unchanged.
- [x] **Shared Mode-Frame Rig** — `make_mode_frame()`, `draw_flank_pair()`
  and the five named text slots replace the repeated layer math and flank-bar
  geometry. A 56-frame FNV-1a golden baseline pins the refactor to zero pixel
  change, and the Design Lab gained `makeModeFrame` / `drawFlankPair` plus a
  steady-frame parity hook. The damage path is bit-exact (24/24). WP6 unified
  the Lab's line rasteriser (AA now runs through the same `strokePath` in the
  main view and the offscreen canvas). The steady-frame parity hook is now an
  exact pixel contract: all 8 `steady0` frames match the firmware, and
  `labparity` fails on any drift. The closure fixed real bugs: firmware
  `init()` now clears the mode banner and Mark III spin, and the Lab fixture no
  longer inherits the damage stream or mock RF scan. The Lab also uses
  crisp firmware `draw_line`/`draw_hline`/`draw_vline` paths for the Mark 46
  arrows/crosshair, Radar crosshair/sweep/dividers, Mark II
  ticks, Mark III gauge/ticks, and Suit Core wireframe/scope/sparkline, with the
  firmware arc step counts and no extra reticle halo. No steady-frame
  exemption exists in the plan or the test.
- [x] **Anti-Aliased Strokes (WP6)** — diagonal glow lines, arcs, hex edges and
  corner brackets use Xiaolin Wu in 8.8 fixed point with max-blend coverage;
  halos are one 3 px span and the Flight rungs/reticle use
  `draw_line_smooth()`. Setting `aa_lines` (NVS `hudaa`, JSON `aaLines`, default
  on). The Design Lab runs the same Wu algorithm (expanded 8-bit blend, so a
  partial pixel can differ by one level). The golden baseline was regenerated:
  31 hashes moved by AA, 8 by the fixed zero-parallax setup (fresh UI, t = 8 s),
  17 stayed (all six Stealth frames, Suit Core steady/boot1–3, and the empty
  `open40` frame). Steady-frame parity is now a pixel contract: all 8
  `steady0` frames match the firmware exactly and `labparity` fails on any
  drift. The parity closure is described under the shared mode-frame rig.
- [x] **Optical Alignment Calibration** — `centerDx` / `centerDy` shift the
  finished frame by whole pixels (max ±20 / ±12) and a 10 px test grid replaces
  the HUD while `calibGrid` is on. Persisted in NVS (`hudcdx`, `hudcdy`),
  editable from the web app and the Design Lab (key `C`).
- [x] **Radar Channel Wheel & Scan Waterfall** — the blip angle is now the
  Wi-Fi channel (12 sectors, channel 1 at the top) and the radius stays RSSI,
  so the display cannot be read as direction finding. A 10 × 12 waterfall keeps
  one row per completed scan and the no-data state is flat bars plus
  `NO SCAN`. Mirrored in the Design Lab.
- [x] **700 ms Mode-Switch Spin** — a 180° turn of the whole HUD like the
  Mark VII battle-mode change: the old face rotates and fades out, a hot band
  crosses the eye line at 350 ms, then the new face rotates in; the banner
  starts at 420 ms. One 64.8 KB scratch frame allows the overlap, with a plain
  fade fallback if allocation fails. The backlight stays constant and boot,
  fly-out and OTA keep their own timing. Mirrored in the Design Lab.
- [x] **Shared Proximity Warning & ToF Sparkline** — one proximity state for all
  eight modes: enter below 300 mm, clear above 320 mm or out of range, with a
  closing red corner frame, a severity pulse and edge chevrons (amber and
  quieter in Stealth). Mark 46 and Combat add a 48 × 6 px ToF sparkline at a
  fixed 62.5 ms step with a dotted 300 mm line. Replaces the old 800 mm /
  900 mm per-mode thresholds in firmware, Design Lab and docs.
- [x] **Mark II (2008 Test-Flight HUD)** — monochrome ice-blue blueprint, graded
  40-step calibration ruler ring, counter-rotating calibration arcs, roll-locked
  test horizon, crisp `P` / `R` / `G` readouts, raw IMU-activity and ToF tick
  ladders, and a red frost `HIGH G // LIMIT` caution flash. Implemented in
  `src/mask/hud/hud_ui.cpp`, the mobile web app, and `docs/hud-design-lab.html`.
- [x] **Mark III (Iron Man 1 Classic HUD)** — warm gold-amber primary with cyan
  accents, two bold curved edge gauges (IMU activity in %, numeric ToF in mm with
  an empty gauge and `>2000 MM` on out-of-range), machined corner brackets, and a
  segmented reticle whose spin speed follows the measured gyro rates.
  Implemented in `src/mask/hud/hud_ui.cpp`, the mobile web app, and
  `docs/hud-design-lab.html`.

- [x] **Battle-Damage Redesign** — replaced the single glitch modifier with
  three selectable, film-anchored models and 24 mode-specific drawings:
  structural cracks, dead panels and sparks (`SRC: MARK XLVI // CIVIL WAR`);
  thermal shimmer, embers and brownout (`SRC: MARK XLII // IRON MAN 3`); signal
  tears, ghost frames and data corruption (`SRC: MARK L // INFINITY WAR`).
  Stored in NVS `dmgsty`, exposed in the web app and Design Lab, and covered by
  three checks: a native 24-frame distinctness test, a real-server preview test,
  and a live headless-Chrome test that compares all 24 explicit-mode/style
  complete damage-chain frames against the Design Lab with 0 differing RGB565
  pixels, including the post pass and source plate.
  The source plate is rendered in every mode in firmware and Lab; the web app
  shows the same string under the damage-model selector.

- [x] **Selectable Boot Animations** — one `BootStyle` setting applied by
  `make_boot_fx` / `render_boot_energy` to every mode: Mark VII Assembly (the
  original cascade), J.A.R.V.I.S. Wake (lens cores, visor slit, iris ring),
  Power Surge (dark hold, amber power line, squared shock frame, 1.3x snap), and
  Nano Weave (44 deterministic gold/cyan particles spiralling into a lattice).
  Stored in NVS `bootsty`, exposed in the web app and Design Lab.

## Active Implementation Plan

The graphics upgrade (17 work packages: proximity warning below 300 mm, mode
transitions, radar channel wheel, optical calibration, anti-aliasing, alert
stack, head gestures, and more) is specified in
[hud-graphics-implementation-plan.md](hud-graphics-implementation-plan.md).
Work through it before the backlog below. WP1–WP17 are resolved: implemented, reduced to halo breathing (WP16), or descoped on user request (WP9, WP10, WP15).

## Backlog (priority order)

1. **Mark XLII (Iron Man 3) Follow-Cam Compass** — a second heading ring that
   stores the current IMU heading on a long press / `Space` and shows the real
   angular delta back to it; no RF direction finding, pure 6/9-DOF heading.
2. **War Machine Heavy-Ops HUD** — heavy corner blocks, dual numeric ToF range
   ladders, G-load and Wi-Fi spectrum readouts drawn from the same real sensors;
   no fabricated ammunition or target counts.
3. **Mark L (Infinity War) Nanotech Lattice** — the ToF distance stream builds a
   slowly reconfiguring lattice of depth ticks around the reticle, with a real
   distance histogram along the bottom edge.
4. **Mark VI Laser Range Grid** — layered ToF meter bands projected across the
   visor, with band edges that track measured distance and yaw/pitch rate
   vectors; the grid stays empty beyond 2000 mm.

## Hardware-Dependent Follow-ups

- **Ambient light sensor** — automatic display brightness from a real lux
  sensor (for example an I²C ambient-light IC). This is new hardware: the
  firmware, wiring, calibration and Lab model are not implemented. WP17 uses
  only the stored profile and the ESP32 clock; do not fabricate a lux value.

## Backlog Rules

- Keep at least three items in the backlog. When fewer than three remain,
  append five fresh, creative, hardware-authentic HUD ideas.
- Every idea must render only real or planned helmet telemetry (6/9-DOF IMU
  attitude, rates, G-load and temperature; numeric ToF in mm; 2.4 GHz Wi-Fi RSSI
  and channels; ESP32 system metrics; eye PWM duties; clock/uptime).
- Every completed item must land in firmware, web app, Design Lab, and the HUD
  documentation in the same change.
