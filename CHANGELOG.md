# Changelog

All notable changes to this project. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), versioning follows
[SemVer](https://semver.org/).

## [Unreleased]

### Removed

* Phosphor persistence and the `trails` setting. The RGB565 decay buffer,
  `hud_persistence.hpp`, its PSRAM/heap setup and its tests are gone, so no
  greenish filled area stays behind when the centre HUD is hidden.
* Motion-adaptive declutter and the `declutter` setting. Turning the head no
  longer fades the outer HUD; the motion filter and its NVS/JSON fields are
  gone.
* The idle glint and its diagonal sweep. `hud_alive.hpp` keeps only the 0.4 Hz
  halo breathing.
* The WP10 Flight centre instruments (bank scale, slip/skid ball, head-rate
  vector). The Flight centre is back to its pre-WP10 form: pitch ladder,
  reticle, compass and readouts. The seven Flight golden hashes were
  regenerated; the other 49 stayed.

### Changed

* The mode switch is now a 700 ms 180° spin of the whole HUD, like the Mark VII
  battle-mode change in *The Avengers*: the old face rotates and fades out, a
  five-line accent band crosses the eye line at 350 ms, then the new face
  rotates in. The banner follows at 420 ms. This replaces the earlier 220 ms
  fly-out plus 480 ms assemble-in. A 64.8 KB scratch frame (PSRAM on S3, heap
  on the other boards) allows both faces to overlap; if it cannot be allocated,
  the switch falls back to a plain fade. The backlight never changes.

### Fixed

* The Design Lab now matches the firmware pixel-for-pixel on all 8 steady
  frames. `labparity` enforces exact hashes with no allow-list. The closure
  fixed real bugs on both sides: firmware `init()` kept the mode banner and
  Mark III spin, so a fresh steady frame was not fresh; the Lab fixture
  inherited the damage stream and mock RF scan, and drew firmware
  crisp lines (Mark 46 arrows/crosshair, Radar
  crosshair/sweep/dividers, Mark II ticks, Mark III gauge/ticks, Suit Core
  wireframe/scope/sparkline) through the AA path. The Lab now also uses the
  firmware arc step counts, reticle halo policy, hex core width and Suit Core
  reference-dot opacity. `mark46 steady0` and `mark3 steady0` goldens changed
  only for the two firmware init resets.
* `npm test` now runs `test/hud_parallax_native.cpp` and
  `test/imu_filter_native.cpp`; both existing native tests had no runner.
* WP8 trend coverage now pins cyan growth, amber shrink and the 400 ms expiry.
* The Design Lab AA rasterizer now parses both `#RRGGBB` and `rgb(...)` colours.
  Dimmed AA cores and scaled halos were rendered black before, so WP16 halo
  breathing could not show on an AA halo.
* The Design Lab arc path now applies the same WP16 halo breathing and WP17
  Day/Night halo and stroke-width policy as the firmware `Canvas`; it uses the
  same AA core and halo path and no longer draws width 2 with AA disabled.
* Day/Night backlight bounds are now applied to the final effective value after
  the boot boost and battle-damage scaling, not only before them. The intentional
  faceplate fade remains the only exception.
* Design Lab transition/overlay/radar parity fixes: `renderMark2`,
  `drawMark3Bracket`, `drawMark3Gauge`, `renderMark3`, `renderCombat`,
  `renderFlight` (wiring the previously unused `rungAlpha`), `renderRadar`, and
  `renderStealth` now pass explicit `dimColor` opacity to strokes/arcs instead of
  relying on `ctx.globalAlpha` across `plotLineAA` (`getImageData`/`putImageData`);
  `renderMark3`, `renderCombat`, `renderFlight` compass, `renderRadar`, and
  `renderStealth` round parallax offsets identically to `make_mode_frame()`;
  `renderStealth` uses integer `plotLine` crosshair ticks; `drawProximityFx`
  uses crisp `plotLine` chevrons; `renderRadar` histogram matches firmware
  channel colors, 2 px minimum bar height, and boot wave; alert `+N` uses
  `fullW - 5`; `calibGrid` and `centerDx`/`centerDy` run after overlays, post
  damage, and Day lift even while opening; mid-transition `setMode()` restarts
  immediately; `renderDiag` tracks mode `eyePwm` interactively while keeping
  `[0, 120, 255, 160]` in `__labSteadyFrame`; and `stepHeadKinematics` guards
  gestures during boot and faceplate-open states.
* Firmware HUD and web control hardening: `hud_ui::init()` now
  resets `g_last_now_ms`, timer deadlines, readouts, `g_was_faceplate_open`,
  `g_wf_*`, `g_tof_hist*`, and `g_osc_*`, while `hud_ui::update()` treats the
  first frame after `init()` and `millis()` rollovers as 25 ms; `hud_gesture::step`
  is gated off while OTA is active, booting, or faceplate-open (`gesture_render_native.cpp`
  pins all three busy guards); `web_control::step_hud_mode()` returns early
  during OTA; `web_control::snapshot()` reserves 1152 bytes; and
  `Canvas::lift_day` skips black (`0x0000`) pixels.

### Added

* Legibility profiles (WP17): `hud_profile.hpp` owns `Standard`, `Day`,
  `Night` and `AutoClock`, with AutoClock selecting Day from 08:00 to 18:00 only
  when the clock is valid. Day applies one final LUT that lifts every lit pixel
  whose brightest channel is below 40 % to at least 55 %, uses 2 px AA cores,
  suppresses halos and floors the backlight at 230. Night caps the backlight at
  110 and scales halos by 0.6 without remapping the mode palette. The profile is
  applied in `effective_backlight()` and one post-pass, never per mode. `profile`
  (NVS `hudprof`, JSON `profile`, default Standard) round-trips through the web
  app, preview and Design Lab; `profile_native.cpp`, `profile.test.mjs` and
  `labparity` pin the rules, setting, backlight and Lab parity. All 56 golden
  hashes stayed identical. The ambient-light-sensor idea is documented in
  `docs/hud-roadmap.md` as new hardware and was not implemented. No S3 board was
  attached, so the profile was not hardware-exercised.
* Suit Core system telemetry (WP14): the mode now shows measured internal free
  heap (`ESP.getFreeHeap() / 1024`), a 44-sample frame-time sparkline on a
  0–40 ms scale with a 33 ms / 30 FPS dotted reference, the active Wi-Fi maximum
  TX power (`esp_wifi_get_max_tx_power()` in 0.25 dBm steps, labelled
  `TXMAX` because it is a ceiling), measured FPS,
  temperature, PWM duties and AP clients. `main.cpp` measures the completed
  `hud_ui::update` plus every synchronous LVGL flush chunk forced by
  `lv_refr_now()`, rather than waiting for the 16 ms refresh timer; the first
  frame is honestly `N/A`, FPS is `N/A` before its first window, and
  `free_heap_valid`, `frame_time_valid` and `wifi_tx_valid` keep legal zero
  values distinct from unavailable data. Suit
  Core's single plan-scoped 240 × 135 layout puts the sparkline at y 69–75
  between the oscilloscope (ends y 68) and five 3 × 5 rows at y
  76/82/88/94/100 (1 px spacing); the last row ends above the y 106 alert box.
  `/api/state.hud` exposes the six values and validity flags; the preview and
  Design Lab mirror them, and the Lab feeds the sparkline from its own measured
  browser frame times. `telemetry_native.cpp` and `telemetry.test.mjs` pin
  zero/absent samples, spikes, ring wrap, a steady window, reflow geometry,
  drawn sparkline and text pixels, and unchanged non-Suit-Core frames. All
  seven Suit Core goldens moved (six scene frames plus `steady0`); the other 49
  stayed identical. No S3 board was attached: heap, TX and the real panel flush
  are compiled, not hardware-exercised; the emulator measures its own frame
  time. FPS on the S3 is still not hardware-verified.
* Head gestures (WP13): opt-in and off by default (`gestures`, NVS `hudges`,
  JSON `gestures`). `hud_gesture.hpp` is pure C++ and is fed only by the
  existing `yaw_dps`, `pitch_dps`, `roll_deg` and `dt`. A nod is one pitch
  crossing of each sign (+60/−60 °/s, either order, two crossings total) inside
  900 ms with |yaw| < 40 °/s; a shake is the symmetric yaw rule; a tilt-hold is
  |roll| > 25° for 1.2 s with rates below 20 °/s. Every gesture has a 1.5 s
  cooldown, the rate edges re-arm below 55 °/s and the tilt latch below 20°, so
  a second legitimate nod or tilt does not need an extra return to centre. Nod
  acknowledges through the existing latch-safe `hud_alert::ack`; shake dismisses
  the visible Info/Caution or acks a visible Warning, leaving hidden `+N`
  warnings latched. Tilt calls the new
  `web_control::step_hud_mode(dir)` through `main.cpp`, so NVS, revision and eye
  sync match a web or serial mode change. While partly recognised, a cyan
  `ACK`, amber `DISMISS` or white `MODE >`/`< MODE` arc draws around the reticle
  at r = 26 from −90° over `2π·p`; completion adds a 150 ms ring from r 26 to
  34 on the phosphor palette. The setting round-trips through NVS, the status
  JSON, the web app and the Design Lab; the Lab mirrors the same detector and
  exposes `__labGestureFixture`. `gesture_native.cpp`,
  `gesture_render_native.cpp`, `gesture.test.mjs`, the preview round-trip test
  and `labparity` pin detection, slow/noise/single-turn rejection, cooldown, the
  off state, setting stability, arc/ring pixels and firmware/Lab parity. All 56
  mode golden hashes are unchanged (they use the default off setting and no
  gesture). FPS was not measured
  (no S3 board attached).
* Alert stack and Master Caution (WP12): `hud_alert.hpp` owns one pure queue of
  four `{ text, level, start, until, latched }` entries and one Master Caution
  selected by level (newest wins on a tie). Info and Caution clear after 3.5 s;
  Warnings latch until acknowledged. Ack removes only the visible warning; a
  hidden `+N` warning stays latched and is acknowledged in turn, while timed
  Info/Caution entries are never acked. The queue is edge-triggered from
  existing `HudInput` fields: IMU true -> false (latched Warning; the first
  sample only sets the baseline), temperature above 50 C re-armed below 47 C,
  FPS below 20 for a continuous two seconds re-armed at 25, `free_psram_kb`
  between 1 and 511 re-armed at 640, and any Wi-Fi client-count change (Info). A
  full queue never evicts a latched warning: it replaces the oldest non-latched
  entry at or below the new level, and refuses a message while all slots are
  latched. The
  alert box uses the y 106–124 band, grows from 8 px to 224 px in 120 ms
  (`ease_out_cubic`), types at 18 ms per character, shows `+N` and uses cyan
  `J.A.R.V.I.S. // MSG`, amber `CAUTION` and red `WARNING` headers. Warnings
  flash a 1 px red screen border at 2 Hz for 3 s or until ack. `/api/hud/action`
  `action=ack`, the web-app Acknowledge button and the Design Lab Ack button
  feed `hud_ui::ack_alerts()`. `alert_native.cpp`, `alert_render_native.cpp`,
  `alert.test.mjs` and the preview ack test pin capacity, edge/hysteresis,
  latch/ack, Master Caution, growth/typing endpoints, clipping, colours and the
  API path; `labparity` compares the Lab queue fixture. All 56 mode golden
  hashes are unchanged; the earlier WP tests still pass.
* Mark 46 status hexes (WP11): `hud_status.hpp` owns one pure classification
  table for the five existing `HudInput` subsystems: I (IMU), T (ToF), A (AP),
  E (Eyes) and C (Clock), plus the tone policy, hex positions, 6 px radius and
  boot reveal timing. OK is cyan; IMU loss is a red fault while the footer shows
  `SIM`; out-of-range ToF is amber and a proximity target is red; zero AP
  clients is dim blue, Eyes off is dim cyan and an unsynced clock keeps a dim
  amber outline while its C blinks at 1 Hz (500 ms on/off). The letters replace the 2 x 2 centre dots and the
  boot reveal starts at the same 0.54 + i * 0.045 progress. The Design Lab
  mirrors the rules and geometry in `STATUS_SYM`; `status_native.cpp` pins every
  OK/degraded/fault classification, tone, blink phase and reveal value, and
  `status_render_native.cpp` samples the five glyphs so a wrong or missing state
  changes pixels. All seven Mark46 goldens moved; the other 49 stayed. ESP32-S3
  FPS was not measured (no board attached).
* Stabilised readouts (WP8): one shared `hud_readout.hpp` smooths ToF with an
  80 ms EMA and an 8 mm jump / 250 ms hold window, quantises G-load in 0.05 g
  steps and heading in 1° steps. G text is formatted from integer centi-g, so
  both sides print 1.1 at 1.05 g. Big values roll changed digits over 90 ms
  (right-aligned when the width changes) and ToF values tint cyan when growing
  and amber when shrinking for 400 ms. The
  Design Lab mirrors the same rules and the same jitter fixture; `labparity`
  compares both sides. The golden baseline moved 15 boot hashes (those shots
  catch the readout returning from the 150 mm proximity frame); the other 41
  stayed identical.
* 5x7 numeric readout font (WP7): `draw_text_big()` draws primary values with
  a 6 px advance and a 7 px cap height, and the Design Lab has the same table
  in `drawBigText()`. Mark 46 distance, Combat RNG, Flight G/ToF, Mark III
  gauge values and the Stealth clock use it; labels stay 3x5. The golden
  baseline was regenerated: 30 hashes moved in those five modes, 26 stayed
  (Radar, Mark II, Suit Core and every empty `open40` frame).
  `test/web/font5x7.test.mjs` parses both glyph tables and fails on any
  difference. The added small labels are separate draw calls, so damage frames
  consume four more elements; firmware and Design Lab stay frame-identical.
* Anti-aliased strokes (WP6): diagonal lines, arcs, hex edges and corner
  brackets use Xiaolin Wu coverage in 8.8 fixed point with max-blend per RGB565
  channel; halos are one 3-px span instead of four offset copies. `aaLines`
  (NVS `hudaa`, JSON `aaLines`, default on) can turn it off. The Flight pitch
  rungs and reticle use `draw_line_smooth()`, which keeps the damage element
  count and order. The Design Lab mirrors the coverage maths in its shared
  `strokePath` (same Wu algorithm; it blends expanded 8-bit channels, so a
  partial-coverage pixel can differ by one 565 level). Golden baseline
  regenerated from the real render path: 31 of 56 hashes changed because those
  frames contain AA strokes, 8 more (all `steady0`) because they now render
  from a fresh UI state at t = 8 s, and 17 stayed identical (all six Stealth
  frames, Suit Core steady/boot1-3, and `open40` in seven modes). Removed the unused `Slot` /
  `draw_slot` / `slot_align` API, the Lab `SLOT` table, `kJsonKeyGrid` and the
  four unused `p_damp` aliases.
* Shared mode-frame rig (refactor, zero pixel change): `make_mode_frame()`
  returns the four parallax layers for every mode, `draw_flank_pair()` draws the
  split-in flank bars from one palette struct, and header/footer text uses the
  five named slots. New 56-frame golden baseline (`test/golden/mode_frames.txt`)
  plus a Design Lab steady-frame hook and a locked parity status.
* Optical centre calibration: `centerDx` / `centerDy` (NVS `hudcdx` / `hudcdy`,
  ±20 / ±12 px) shift the finished frame by whole pixels, and `calibGrid`
  replaces the HUD with a 10 px alignment grid (runtime only). Web app sliders
  and a grid switch, Design Lab sliders and key `C`.
* Radar channel wheel and scan waterfall: blips are placed by Wi-Fi channel
  (12 sectors, channel 1 at the top) with RSSI as the radius, several APs on one
  channel spread by 7°, and the last 10 scans are drawn as a 10 × 12 waterfall
  (`scan_seq` in `RfSnapshot`). The histogram no longer animates without data:
  it shows flat bars and `NO SCAN`. Mirrored in the Design Lab
* Animated mode switch: the old mode flies out over 220 ms and the new one
  assembles in over 480 ms on the Mark VII curve with a one-pass accent scan
  line. The backlight and banner keep their timing; boot, fly-out and OTA never
  start a transition. Mirrored in the Design Lab
* Shared proximity warning in every HUD mode: it fires only when the ToF
distance is in range and below 300 mm, with 320 mm exit hysteresis, so the
previous 800 mm / 900 mm thresholds are gone. The warning adds a closing red
corner frame (112 × 51 px down to 64 × 36 px), a 1.5–8 Hz severity pulse and
two inward edge chevrons; Stealth uses its amber palette. Mark 46 and Combat
also show a 48 × 6 px ToF sparkline (48 samples at 62.5 ms, 300 mm dotted
reference, gaps when out of range). Mirrored in the Design Lab and covered by
a native latch and frame test
* Battle-damage redesign with three selectable, film-anchored models
  (`damageStyle`, NVS `dmgsty`): structural cracks/dead panels/sparks
  (`SRC: MARK XLVI // CIVIL WAR`), thermal shimmer/embers/brownout
  (`SRC: MARK XLII // IRON MAN 3`), and signal tears/ghost frames/data
  corruption (`SRC: MARK L // INFINITY WAR`). Every one of the 8 HUD modes has
  its own drawing for each model plus a source plate; the same labels appear in
  the Design Lab and mobile web app. A native 24-frame render test proves the
  drawings are distinct, and a live firmware-vs-Design-Lab test proves all 24
  complete damage-chain frames match with 0 differing RGB565 pixels. A real-server
  preview test covers the setting round-trip
* Mark III (Iron Man 1 classic) HUD mode: warm gold-amber with cyan accents, dual
  curved edge gauges (IMU activity and ToF distance with an empty gauge on
  out-of-range), machined corner brackets, and a segmented reticle whose spin
  follows the measured gyro rates; mirrored in the Design Lab and mobile web app
* Selectable startup animations for every HUD mode: Mark VII Assembly, J.A.R.V.I.S.
  Wake, Power Surge and Nano Weave, switchable in the mobile web app and Design Lab
  and stored in NVS (`bootsty`)
* Mark II (2008 test-flight) HUD mode: monochrome ice-blue blueprint with calibration
  rings, numeric pitch/roll/G-load readouts, raw IMU and ToF tick ladders, and a
  red frost high-G caution flash; mirrored in the Design Lab and mobile web app
* `docs/hud-roadmap.md` as the persistent HUD feature backlog

* Physical S3-N16R8 module pinout with project assignments, adapted from atomic14
  under CC BY-SA 4.0; original vector PDF and license retained for reference

* Local ESP32-S3-WROOM-1/1U-N16R8 board manifest: 16 MB Quad flash, 8 MB Octal
  PSRAM, native USB Serial/JTAG console and 16 MB partition table
* Illustrated S3 module wiring guide with physical module pads, bench PSU,
  four-pin data-only USB header and minimum BOOT/RESET circuitry

* Illustrated wiring example for the supplied small C3 board: display with CS at
  GND, four shared eye signals, UART and I2C IMU; includes boot and power constraints

* README with project overview, hardware table, quick start and roadmap
* Documentation under `docs/`: architecture, hardware, HUD, emulator, UART draft, roadmap
* CI workflow that builds the mask firmware on every push/PR
* Issue templates and a pull request template
* `.editorconfig`, `.gitattributes`, extended `.gitignore`
* Eye lighting module `mask/eyes/` with colour/brightness control, solid and breathing
  effects, an ESP32 LEDC backend and a no-op simulator backend
* Central pin configuration `include/mask/pin_config.hpp` (provisional eye pins for
  common-anode RGB + white LEDs)
* `docs/eyes.md` covering wiring, transistor stages, resistor sizing and the PWM/gamma
  pipeline
* Board selection for the mask firmware: `mask_esp32`, `mask_esp32c3` and
  `mask_esp32s3`, with per-board TFT_eSPI setups and pin headers under
  `include/mask/boards/`

### Changed

* Design Lab Mark 46 HUD and boot colors now use the firmware's exact RGB565 color
  math (truncating color conversion, the LVGL bit-sliced color mixer and dimming),
  and boot primitives composite with the same max or overwrite rule as
  `hud_canvas.hpp`; all four boot styles were verified frame-exact against the
  native firmware renderer at twelve Mark 46 progress points (full HUD plus boot
  overlay)
* The preview server honors `WEB_PREVIEW_PORT`, and a test starts it for real to
  cover the `bootstyle` action end to end
* Default target is now `mask_esp32s3` for a bare N16R8 module; display moved to
  GPIO11/12/13/14 with CS at GND, leaving internally occupied GPIO35/36/37 alone
* Preserved the previous S3 display setup in the documentation archive
* Reserved S3 UART17/18 and I2C8/9; startup reports detected flash/PSRAM sizes

* C3 display CS is now wired to GND (`TFT_CS=-1`), releasing GPIO7; the display
  uses four GPIOs, and the mask pin budget now includes the planned I2C IMU

* Eye lighting now uses four shared R/G/B/W GPIOs and LEDC channels for both eyes;
  ESP32/S3 retain the former left-eye pins, and the old right-eye pins are released
* C3 eye outputs remain disabled pending a board-specific pin plan, rather than
  because of PWM-channel limits

* Historical TFT setups moved from `lib/TFT_config/` to `docs/archive/tft-config/`
* Documentation index and asset notes added; repository tree and board/build guidance corrected
* Windows simulator configuration moved to `scripts/native_simulator.py` with
  configurable MSYS2 paths
* Simulator launcher now reports missing builds and preserves the caller's environment

* Sources separated by controller: `src/mask/` with `hal/` (display) and `hud/` (UI)
* PlatformIO environments renamed: `Hardware` → `mask_esp32s3`,
  `Emulator` → `mask_emulator`; sources are selected via `build_src_filter`
* Display setup extracted from the library: `include/mask/boards/tft_setup_*.h` is now the single
  source for pins, SPI clock, fonts and colour order; TFT_eSPI comes pinned (2.5.43)
  from the PlatformIO registry
* Prepared (commented) environment block for the main controller
* Test image moved from `include/Grafikelemente/` to `assets/graphics/`
* `.vscode/settings.json` freed from a project-specific CMake path
* README, documentation, CI metadata, issue/PR templates and license headers translated
  to English (German comments in the application code were left untouched)
* Eye lighting now documented for the mask's 3.3 V rail (fed by the main controller)
  instead of an assumed 5 V rail; resistor values recalculated, boost fallback added
* The ESP32-C3 builds with
  `MASK_ENABLE_EYES=0` pending an eye/UART/debug pin plan; its six LEDC channels
  are sufficient for the four shared eye signals

### Fixed

* Corrected C3 resource notes: DevKitM-1 USB-UART flashing does not also reserve
  native USB pins; the original eight-channel backend exceeded the C3 LEDC limit

* `run_sim.bat` launched a build folder that no longer existed (`emulator`)

### Unchanged

* HUD rendering (`hud_ui.*`), the display HAL including MADCTL mirroring and the colour
  pipeline, and the TFT_eSPI configuration were not modified in substance.

## [0.1.0]

First state of the HUD: Mark-46 design on 240 × 135 px, parallax reticle, animated side
bars, SDL2 simulator.
