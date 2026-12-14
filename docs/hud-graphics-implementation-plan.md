# HUD Graphics Implementation Plan

Step-by-step plan for the graphical upgrade of the helmet HUD: 17 work packages
in 5 phases. It is written for an autonomous coding agent. Work through the
packages **in order**, one package per commit, and tick the checkbox in the
[Progress](#progress) table when a package is done.

> **Non-negotiable rules** (from [`AGENTS.md`](../AGENTS.md)):
> 1. **English only** for code, comments, docs and commit messages. The only
>    exception is German UI text in the bilingual dictionaries (`web/app.js`,
>    `web/index.html`) and the Design Lab UI chrome.
> 2. **1:1 parity.** Every visual change in `src/mask/hud/` must be mirrored
>    in `docs/hud-design-lab.html` in the same commit, and vice versa.
> 3. **Real-sensor-only telemetry.** Render only IMU (attitude, rates,
>    G-load, temperature), numeric ToF in mm, 2.4 GHz Wi-Fi RSSI/channels,
>    ESP32 system metrics, eye PWM duties, and clock/uptime. No invented
>    values, no RF direction finding.
> 4. `src/mask/hud/` may include only `<lvgl.h>` and standard C++ headers.
>    No `Arduino.h`, no `TFT_eSPI.h`, no ESP-IDF headers.
> 5. Do not revert or reformat unrelated uncommitted changes in the working tree.
> 6. **Bitdefender:** never use a PowerShell command line that decodes Base64,
>    writes a binary file, and deletes the source. After a block, report it;
>    do not retry it in another shell.

---

## 1. Orientation – where everything lives

| Area | File(s) | Notes |
|---|---|---|
| HUD engine (all modes, overlays, boot, damage) | `src/mask/hud/hud_ui.cpp` | `render_mark46`, `render_mark2`, `render_mark3`, `render_combat`, `render_flight`, `render_radar`, `render_suit_core_3d`, `render_stealth`, `render_active_mode`, `render_overlays`, `update()` |
| Raster primitives | `src/mask/hud/hud_canvas.hpp` | `draw_line` (Bresenham), `draw_line_glow`, `draw_arc`, `draw_hex`, `draw_corner_brackets`, `draw_text` (3 × 5 font), damage hooks (`next_dmg_elem`) |
| Shared types / settings / sensor input | `src/mask/hud/hud_types.hpp` | `HudSettings`, `HudInput`, `RfSnapshot`, enums |
| Public HUD API | `src/mask/hud/hud_ui.hpp` | `set_settings`, `push_alert`, `trigger_*`, `update` |
| Parallax spring | `src/mask/hud/hud_parallax.hpp`, `include/mask/hud_parallax_config.hpp` | |
| Damage helpers | `src/mask/hud/hud_damage.hpp` | |
| Sensor → `HudInput` wiring | `src/mask/main.cpp` (around `hud_ui::update(in)`) | fills `fps`, `free_psram_kb`, `wifi_clients`, etc. |
| IMU HAL / filter | `src/mask/hal/imu_hal.cpp`, `src/mask/hal/imu_filter.hpp` | Axis map and attitude filter; the removed WP10 lateral/slip output is gone. |
| Wi-Fi scanner | `src/mask/web/rf_scanner.cpp/.hpp` | fills `RfSnapshot` |
| Web API, NVS persistence | `src/mask/web/web_control.cpp` | `/api/state` snapshot, `/api/hud` (`hudCommand`), `/api/hud/action` (`hudAction`), `saveHudNvs()`, `number()` helper (unsigned only) |
| Setting "owner" headers (pattern to copy) | `src/mask/web/hud_damage_style.hpp`, `src/mask/web/hud_boot_style.hpp` | NVS key, JSON key, range, load/save, JSON field |
| Mobile web app | `web/index.html`, `web/app.js` (DE/EN dictionary, `data-i18n`), `web/state.js`, `web/style.css` | |
| Packed web assets | `data/*.gz` ← `python scripts/pack_web.py`; checked by `scripts/check_web_assets.py` | Re-pack after **every** web change. |
| Local preview server | `scripts/web_preview.py` | mirrors the `/api/hud` validation |
| Design Lab (JS twin of the firmware) | `docs/hud-design-lab.html` | `state` (~L566), primitives `strokePath`/`strokeArc`/`strokeHex`/`drawPixelText`, `renderMark46`… `renderDiag` (= Suit Core) … `renderStealth`, `renderActiveMode`, `renderOverlays`, `frame()`, `setMode()`, RGB565 offscreen parity path (`labDamageBytes`, `dim565`) |
| Showcase (Mark 46 only) | `showcase/hud_canvas.js` | update only if Mark 46 visuals change noticeably |
| Docs to keep current | `docs/hud.md`, `docs/hud-roadmap.md`, `docs/web-control.md`, `CHANGELOG.md` | |
| Native C++ tests | `test/hud_engine_native.cpp`, `test/boot_style_native.cpp`, `test/damage_*_native.cpp`, `test/hud_parallax_native.cpp`, `test/lvgl_stub/` | compiled by the Node tests with `g++ -std=c++11` |
| Node tests | `test/web/*.test.mjs` (`hud`, `labparity` = headless Chrome Lab-vs-firmware pixel compare, `preview`, `state`, `bootstyle`, `damage*`) | `npm test` |

### Build & verify commands (run after every package)

```bash
pio run -e mask_emulator          # also populates .pio/libdeps/mask_emulator/lvgl for tests
pio run -e mask_esp32s3           # main target
pio run -e mask_esp32 -e mask_esp32c3
npm test                          # all node + native + Lab parity tests
python scripts/pack_web.py        # only if web/ changed
```

Check visuals in the SDL simulator (`run_sim.bat`, see `docs/emulator.md`) and
in the Design Lab (open `docs/hud-design-lab.html` in Chrome). Compare both
side by side for every mode you touched.

### Pipeline for a new persisted setting (checklist)

1. Add the field with its default to `HudSettings` in `hud_types.hpp`. Clamp it in `hud_ui::set_settings`.
2. Create an owner header `src/mask/web/hud_<name>.hpp` modelled on
   `hud_damage_style.hpp`, with `kNvsKey` (≤ 15 chars, unique), `kJsonKey`,
   range, `load`, `save` and `json_field`.
3. `web_control.cpp`: load in the NVS load block, save in `saveHudNvs()`,
   emit in `snapshot()`, and parse and validate in `hudCommand`. Signed values
   need a new `signed_number()` helper next to `number()`.
4. `web/state.js` (default + mapping), `web/index.html` (control with
   `data-i18n`), `web/app.js` (DE + EN strings, sync from state, `sendHud({...})`).
5. `scripts/web_preview.py`: default state + identical validation.
6. Design Lab: `state` field, UI control (German chrome is allowed), keyboard shortcut if useful.
7. Tests: a native owner test like `test/damage_style_native.cpp` plus its `.test.mjs` runner; extend `test/web/state.test.mjs`.
8. `python scripts/pack_web.py`, then update `docs/web-control.md`.

### Common Definition of Done (every package)

- [ ] Firmware and Design Lab show the same result. Check every mode the package touches.
- [ ] All builds above pass; `npm test` is green, including `labparity`.
- [ ] New logic has a native test. Existing tests only change when the visuals change on purpose; give the reason in the commit message.
- [ ] Frame rate on ESP32-S3 (the Suit Core `RATE: .. FPS` readout) is still at least 30 FPS in Mark 46, Flight and Radar. Note the before/after numbers in the commit message for engine packages.
- [ ] `docs/hud.md`, `docs/hud-roadmap.md` (move the item to *Completed*), `CHANGELOG.md` and, for settings, `docs/web-control.md` are updated.
- [ ] One English commit per package: `hud: <package title>`.

---

## Phase 1 – Quick wins

### WP1 – Proximity warning below 30 cm (300 mm)

**Goal:** a single, shared proximity warning that fires **only below
300 mm**, with "parking sensor" visuals instead of text only.

**1a. Unify the threshold (firmware + Lab + docs)**
- Add to `hud_ui.cpp`: `constexpr int kProxEnterMm = 300; constexpr int kProxExitMm = 320;`
  (hysteresis). Add a state flag `g_prox_active`, updated once per frame in `update()`:
  enter when `in.distance_in_range && in.distance_mm < kProxEnterMm`, leave when
  `!in.distance_in_range || in.distance_mm > kProxExitMm`.
- Replace every existing threshold so that all of them use `g_prox_active`:
  - Mark 46: `in.distance_mm < 800` → text `PROX <300MM` (`hud_ui.cpp` ~L529).
  - Mark II: ~L692 and ~L701-L702 (`PROX <800` → `PROX <300`).
  - Combat: ~L990-L991 (`< 900` → `g_prox_active`).
  - Design Lab: ~L1462-L1463, ~L1592, ~L1599-L1601, ~L1825, and the mode
    description at ~L454 (German UI text: `Proximity-Warnung (<300 mm)`).
  - `docs/hud.md` line 10: `< 900 mm` → `< 300 mm`.
- Search the whole repo for any remaining `800`/`900` proximity logic (`rg "PROX|< ?(800|900)"`).

**1b. Proximity visuals (all modes)** – new function
`draw_proximity_fx(Canvas&, const HudInput&, const AnimFx&)`, called from
`render_active_mode` after the mode renderer. Run it only when `g_prox_active`,
`!fx.booting` and `fx.open_p == 0`, so it never draws during boot or fly-out.
- Severity: `s = clamp01((300 - distance_mm) / 250.0f)` (0 at 300 mm, 1 at ≤ 50 mm).
- Pulse: frequency `f = 1.5 Hz + 6.5 Hz * s`. Accumulate the phase in `update()`
  (`g_prox_phase += 2π·f·dt`), like `g_mark3_rot_rad`, so the pulse never jumps
  when `f` changes. `pulse = 0.5 + 0.5·sin(phase)`, opacity `= 110 + 145·pulse`.
- Closing frame: `draw_corner_brackets(kCx, kCy, hw, hh, 9, …)` with
  `hw = lerp(112, 64, s)` and `hh = lerp(62, 36, s)`, red core with `c_red_h()` halo
  (Stealth: `c_stealth()`, no halo, opacity × 0.6).
- Edge chevrons: two inward-pointing 5 px chevrons at the left (x 3..8) and
  right (x 231..236) edge, `y = kCy`. They flash with the pulse.
- No extra text beyond each mode's existing proximity line, to avoid clutter.

> Note: the vertical half-height is 51 px at the entry, not 62 px. At 62 px the
> top bracket edges land on the y 3–15 title/footer text rows in Mark 46 and
> Combat and overwrite them at 295–300 mm; 51 px keeps the frame 1 px below the
> text without changing the closing feel. Horizontal reach stays 112 -> 64 px.

> Note: a full-frame prox comparison was not added to `labparity.test.mjs`. That
> test compares the damage chain on black by design (`docs/hud.md`). WP5 later
> added the exact steady-frame contract: every `steady0` frame is now compared
> pixel-for-pixel against the firmware golden, not only against a status list.

**1c. ToF history sparkline (Mark 46 and Combat)**
- A ring buffer of 48 samples, written at fixed 62.5 ms steps derived from
  `now_ms` (deterministic, 3 s window). Out-of-range samples are stored as `-1`
  and drawn as gaps.
- Mark 46: 48 × 6 px box centred under the distance readout (`l2x`, `l2y + 27`).
  Combat: under `RNG …` (`l2y + 31`). Scale is 0–2000 mm. Draw the 300 mm
  threshold as a dotted line. Check that nothing overlaps (brackets, alert box at y 106–124).

**Tests:** native test: 299 mm → prox on; 310 mm after being on → still on
(hysteresis); 330 mm → off; out-of-range → off. A frame at 1000 mm contains
no proximity pixels, while a frame at 150 mm differs from the 1000 mm frame in
the bracket region. Lab-vs-firmware check of one prox frame, if
`labparity.test.mjs` can be extended with low effort.

### WP2 – 180° mode-switch spin

**Now:** a mode change starts a 700 ms 180° spin of the whole HUD, matching the
Mark VII battle-mode change in *The Avengers*. `set_settings` still switches the
logical mode at once; the renderer turns the old and new faces around the HUD
centre and overlaps them through the handoff.
- State: `g_prev_mode`, `g_switch_start_ms`, `kSwitchTotalMs = 700` and
  `kSwitchBannerMs = 420`. Start a transition only if not booting, not opening
  and not in OTA. A new switch during a running spin restarts it, with the
  *currently displayed* mode as `g_prev_mode`.
- Angles: `oldTurn = smoothstep(0, 0.55, u)` and
  `newTurn = smoothstep(0.45, 1, u)`. The old face goes from 0° to +90°, the new
  face from -90° to 0°, so the HUD turns 180° in total.
- Faces: old scale `1 → 1.24`, old opacity
  `1 - smoothstep(0.12, 0.60, u)`; new scale `1.24 → 1`, new opacity
  `smoothstep(0.52, 0.95, u)`. The old face is still faintly present at 350 ms,
  not collapsed to an edge.
- Band: when `|u - 0.5| < 0.16`, five horizontal lines in the new mode's accent
  colour cross the eye line at y = 57/60/63/66/69, with the core at 210/255.
- Scratch frame: one 240 × 135 RGB565 frame (64.8 KB). Render old into
  `g_canvas_buf`, copy it to `g_spin_buf`, turn it into `g_canvas_buf`; render
  new into `g_spin_buf`, then turn it over the old frame with per-channel max.
  S3 allocates PSRAM, ESP32/C3 one heap block on the first switch, host tests a
  static frame. If allocation fails, the renderer uses `Canvas::fade()` on one
  face at a time (no rotation).
- `Canvas::spin_from()` does inverse nearest-neighbour sampling around (120, 67)
  and fades per channel; no per-frame allocation. The backlight is never
  written. The banner starts at 420 ms, while the new face is visible.
- Lab: `drawSpinLayer()` with one scratch canvas mirrors the same angles,
  scales, fades and five-line band in `frame()`; `setMode()` keeps the restart
  and busy gates.

**Tests:** `mode_switch_native.cpp` checks `spin_from()` bounds, fade and max
blending directly; at +100 ms the old cyan face is bright; at +350 ms the core
band is at least 180 px wide and the frame is not black; at +400 ms, +500 ms
and +660 ms the red face is present; at +720 ms the new mode is steady. It also
pins the unchanged backlight and the boot/OTA gates. `modeswitch.test.mjs`
compiles and runs it. The 56 mode-frame hashes cover the overlay-free steady
geometry and do not include transition frames.

### WP3 – Radar: honest channel wheel + spectrum waterfall

**Problem:** blip angle = `(channel * 47 + i * 73) % 360` (`hud_ui.cpp`
~L1161), which looks like direction finding (rule 3). The no-RF fallback
animates fake sine bars (~L1195).
- **Channel wheel:** 12 sectors, channel `n` (1–12) centred at
  `-90° + (n - 1) · 30°` (channel 1 at the top, clockwise). Draw 12 short 3 px
  divider ticks on the outer ring and label channels 1, 6 and 11 in 3 × 5 text
  just outside the ring (check the room at the top). Blip radius keeps the
  existing RSSI mapping. Several APs on one channel spread by
  `(k - (n_on_ch - 1) / 2) · 7°`.
- The sweep stays as a decorative scan cursor; blips light up "hot" when it
  passes, as now.
- **Waterfall:** add `uint16_t scan_seq` to `RfSnapshot`, incremented by
  `rf_scanner.cpp` per completed scan. The HUD keeps a 10 × 12 `uint8_t` history
  and pushes a row only when `scan_seq` changes. Draw it at x 4..63 (12 columns ×
  5 px), y 84..123 (10 rows × 4 px), newest at the top. Colour by energy 0..14:
  `c_blue_d` → `c_cyan_d` → `c_cyan` → white, and `c_red` above 10. Label
  `CH 1-12` at (4, 126).
- **No data:** remove the sine bars. Draw flat 1 px bars plus `NO SCAN`, centred
  over the bar area. Keep the `SCAN SIM` label when `in.rf == nullptr`.
- Lab: mirror the layout. The Lab may keep its mock SSIDs (preview data), but
  they must use the same channel-wheel placement.

**Tests:** a blip for channel 6 lands in the 6th sector; same-channel blips do
not overlap; the waterfall pushes only on a `scan_seq` change; no frame without
RF data contains animated bars (two frames 500 ms apart are identical in the bar area).

### WP4 – Optical alignment calibration

**Goal:** compensate beam-splitter angle and eye position.
- Settings: `int8_t center_dx` (−20..+20), `int8_t center_dy` (−12..+12),
  persisted (NVS `hudcdx`, `hudcdy`, JSON `centerDx`, `centerDy`). Add a runtime-only
  `bool calib_grid` (JSON `calibGrid`, not persisted).
- Implementation: render the frame exactly as now, then call a new
  `Canvas::shift(dx, dy)` that moves the buffer with `memmove` per row and
  clears the uncovered edges to black. Modes stay untouched, and all parity
  tests (offset 0) stay valid.
- `render_calibration_grid(c)` replaces the HUD while `calib_grid` is on. It
  draws a 1 px border, centre crosshair, circles at r = 20/40/60, edge ticks every
  10 px (longer every 50 px) and a `CAL DX +3 DY -2` readout. It is shifted like the HUD.

> Note: `centerDx`, `centerDy` and `calibGrid` are optional fields in `POST /api/hud`,
> so an older client stays valid. The grid is drawn and then shifted by the same
> correction. `labparity.test.mjs` allows the headless Lab hook 30 s now that the
> suite runs 21 parallel compile+Chrome tests (it still fails on any pixel difference).
- Web app, HUD tab: section "Optik-Kalibrierung / Optical alignment" with two
  sliders and a "Testbild / Test pattern" toggle. Follow the full settings pipeline
  above; `signed_number()` is needed.
- Lab: two sliders plus key `C` for the grid.

**Tests:** owner-header test (range, decode, JSON); `shift(+5, 0)` moves a known
pixel by 5 and blacks out columns 0–4; offset 0 leaves the frame byte-identical.

---

## Phase 2 – Enabler refactor

### WP5 – Shared "mode frame" rig (pure refactor, zero pixel change)

Every `render_*` repeats the parallax layer math (`l0x … l3y`, `p_damp`), the
flank-bar pair and the header/footer text positions.
- **Before** refactoring, add `test/mode_frames_native.cpp`. It renders all 8
  modes at steady `now_ms = 12000`, boot `p = 0.3/0.6/0.9` and open `p = 0.4`,
  and prints an FNV-1a hash per frame. Store these hashes as the golden
  baseline. Later packages may regenerate them **only on purpose**, and the
  commit must say so.
- Introduce `struct ModeFrame { float p_damp; int l0x, l1x, l1y, l2x, l2y, l3x, l3y; }`
  with `make_mode_frame(p, fx, k0 = 0.25f, k1 = 0.65f, k3 = 1.35f)` (multipliers per mode
  where they differ), `draw_flank_pair(c, fx, l_pct, r_pct, palette)` and named text
  slots (`Slot::TL1 (4,3)`, `TL2 (4,11)`, `TR1 (236,3)`, `TR2 (236,11)`, `BR (236,126)`).
- Do the same refactor in the Lab (`makeModeFrame`, `drawFlankPair`).
- Acceptance: all golden hashes are unchanged and `labparity` is green.

> Note: the baseline is 56 hashes (8 modes × steady, prox150, boot 0.3/0.6/0.9,
> open 0.4, plus a zero-parallax `steady0` frame at t = 12 s) in
> `test/golden/mode_frames.txt`; the 48 pre-existing hashes were unchanged by the
> refactor and the 8 `steady0` frames were added with it. A final check renders
> Mark 46 with `center_dx = +7` and compares it to the unshifted frame moved 7 px.
> `ModeFrame`, `FlankPalette` and the five named slots cover the renderers that
> used that math (Mark 46, Mark II, Combat and the Flight compass layer); the
> modes with bespoke geometry (Radar centre, Stealth, Mark III gauge) keep their
> local math. The Lab got `makeModeFrame`, `drawFlankPair`, `SLOT` and a
> `__labSteadyFrame` hook. The steady firmware-vs-Lab contract is now exact in
> `labparity.test.mjs`: all 8 `steady0` frames must equal the firmware hashes,
> and the test fails on any drift. The damage path stays bit-exact (24/24).
>
> **Parity closure (done):** the divergence was real, not an exemption. The
> firmware and Lab now agree pixel-for-pixel on all eight steady frames. The
> firmware side was wrong in two places: `hud_ui::init()` retained the mode
> banner and the Mark III spin, so a fresh steady frame carried transition state.
> Both are cleared now. The Lab side was wrong in its steady fixture and its
> raster paths: it inherited the damage stream, used the page's
> RF mocks instead of the firmware's null scan, and drew crisp firmware lines
> (Mark 46 arrows/crosshair, Radar crosshair/sweep/dividers,
> Mark II ticks, Mark III gauge/ticks, Suit Core wireframe/scope/sparkline)
> through the AA path. It also used the wrong arc step counts, an extra reticle
> halo, a one-pixel hex core width, and a different Suit Core reference-dot
> opacity. With those fixed, `labparity` compares all eight steady hashes with
> no allow-list; `mark46 steady0` and `mark3 steady0` changed only because the
> firmware init resets now make a fresh frame match the fixture.

---

## Phase 3 – Render engine quality

> Engine packages change raster output. The firmware-vs-Lab tests compare the two
> renderers live, so **both** must implement the same integer math. Prefer
> fixed-point integer arithmetic over floats for exact JS parity. If you need floats,
> use `Math.fround` in JS, as the existing parity code does.

### WP6 – Anti-aliased strokes

> Shipped. `draw_line_aa` is 8.8 fixed point with max-blend per channel; the
> halo is one 3-px span; text, h/v lines and the damage tools stay crisp. The
> Flight pitch rungs and centre reticle use `draw_line_smooth()`, so the number
> and order of `next_dmg_elem()` calls stay the same. `test/aa_native.cpp`
> checks that path directly: intermediate coverage with AA on, byte-identical
> crisp fallback with AA off, the 3-px halo bounds, and the reticle/rung damage
> order. The Lab runs the same Wu
> algorithm in its shared `strokePath` (main view and offscreen), but it blends
> expanded 8-bit channels, so a partial-coverage pixel can differ by one 565
> level. Baseline regenerated from the real render path: 31 hashes moved because
> those frames contain AA strokes, 8 more (all `steady0`) because they now
> render from a fresh UI state at t = 8 s instead of a backwards time jump; the
> other 17 contain no AA strokes (Stealth draws only fills/hlines/text, the Suit
> Core steady wireframe uses crisp `draw_line`, `open40` is empty). Steady-frame
> parity with the Lab is now a pixel contract, not a status: `labparity` requires
> all 8 `steady0` hashes to match exactly. ESP32-S3 FPS was not measured — no
> board was attached.
> The WP5 dead code is gone: `Slot`/`draw_slot`/`slot_align`, the Lab `SLOT`
> table, `kJsonKeyGrid` and the four unused `p_damp` aliases.

- Add `draw_line_aa(x0, y0, x1, y1, color, width)` to `hud_canvas.hpp`, using the
  Xiaolin Wu algorithm in 8.8 fixed point. Coverage is applied per RGB565
  channel as `dst = max(dst, color · cov)`; black is transparent on the
  combiner, so max-blend is correct. `width = 2` draws two parallel offset AA spans.
- Use it in `draw_line_glow`, `draw_arc`, `draw_hex`, `draw_corner_brackets` and
  rotated horizon/ladder lines when `aa_lines` is on. Keep `draw_hline`/`draw_vline`
  and text crisp.
- Halo with AA on: one 3 px wide AA line in the halo colour under the core,
  replacing the four ±1 px offset copies.
- **Damage determinism:** keep the exact number and order of `next_dmg_elem()`
  calls per primitive, or the damage frames change.
- Setting `bool aa_lines = true` (NVS `hudaa`, JSON `aaLines`), so it can be
  compared and disabled on hardware.
- Lab: mirror it in the RGB565 offscreen path **and** in the main view.
  Find out how the main Lab canvas rasterises today (`strokePath`, Canvas2D?) and
  make it use the same software rasteriser, so what you see matches the panel.
- Measure the FPS before and after on ESP32-S3.

### WP7 – 5 × 7 numeric font for primary readouts

- `glyph_5x7()` for `0-9 + - . : % * > < M G C` and space; 6 px advance.
  Add `draw_text(..., Font::Big5x7)` or a separate `draw_text_big`.
- Use it for: Mark 46 distance, Combat `RNG`, Flight G/TOF, Mark III gauge
  values and the Stealth clock. Re-check every layout for overlaps.
- Lab: `drawPixelText(..., font)` with a **byte-identical** glyph table. Add a
  test that parses both tables (C++ and Lab) and compares them, like the
  existing source-plate string test.

### WP8 – Stabilised, rolling numbers

> Shipped in `hud_readout.hpp`: ToF uses an 80 ms EMA with an 8 mm jump /
> 250 ms window, G is quantised to 0.05 g and heading to 1°. The 5x7 values
> roll changed digits over 90 ms (right-aligned across a width change); ToF
> tints cyan/amber for 400 ms. G strings come from integer centi-g so the
> firmware and Lab agree at half steps. The Lab mirrors the rules and
> `test/readout_native.cpp` + the labparity fixture pin both sides to the same
> sequence, including the formatted strings. 15 boot hashes moved, 41 stayed.

- `struct Readout { float shown; int disp; int prev_disp; uint32_t change_ms; }`.
- ToF: time-based EMA `α = 1 − exp(−dt / 0.08 s)`, and update the displayed
  integer only when `|raw − disp| ≥ 8 mm` or ≥ 250 ms have passed. G-load:
  0.05 g step. Heading: 1° step.
- Digit roll: when `disp` changes, each changed digit slides over 90 ms (old one
  up and out, new one up from below), clipped to its glyph cell with `set_clip`.
- Trend tint for 400 ms after a change: cyan when the value grows, amber when
  it shrinks (ToF only).
- Deterministic from `now_ms` and inputs, so the Lab can mirror it exactly.

### WP9 – Phosphor persistence (descoped)

> Removed on user request. The trail buffer, `hud_persistence.hpp`, the
> `trails` setting, the NVS/JSON fields and the persistence tests are gone.
> Each frame starts from black, so no greenish filled area stays behind when
> the centre HUD is hidden.
---

## Phase 4 – Real-sensor visual features

### WP10 – Flight mode symbology (descoped)

> Removed on user request. The bank scale, slip/skid ball and head-rate vector
> are gone, and `hud_flight_sym.hpp` is deleted. The Flight centre is back to
> its pre-WP10 form: pitch ladder, reticle, compass and readouts. The seven
> Flight golden hashes moved; the other 49 stayed.
### WP11 – Mark 46 status hexes bound to real subsystems

> Shipped in `hud_status.hpp`: one pure table classifies `I` IMU (`imu_available`),
> `T` ToF (`distance_in_range`, shared proximity latch), `A` AP (`wifi_clients`),
> `E` Eyes (`eye_on`) and `C` Clock (`clock_valid`) as OK, degraded or fault,
> with the per-state tone policy, the five hex positions, the 6 px radius and the
> boot reveal timing. The letters replace the 2 x 2 centre dots; a fault IMU is
> red and the footer still says `SIM`, an out-of-range ToF is amber and a
> proximity target is red, zero AP clients are dim blue, Eyes off is dim cyan and
> an unsynced clock keeps a dim amber outline while its C blinks at 1 Hz
> (500 ms on/off). The Design Lab mirrors the same table in
> `STATUS_SYM`/`classifyStatus`; `status_native.cpp` pins every
> classification, tone, blink phase and reveal value, `status_render_native.cpp`
> samples the five glyphs and proves wrong or missing states change pixels, and
> `labparity` compares both fixtures. All seven Mark46 goldens moved; the other
> 49 stayed. FPS was not measured (no S3 board attached).

Replace the decorative hex cluster in the Mark 46 renderer (hex 3 was always red before WP11):

| Hex | Letter | OK (cyan) | Degraded (amber) | Fault (red) |
|---|---|---|---|---|
| 0 | `I` IMU | `imu_available` | – | not available (`SIM`) |
| 1 | `T` ToF | in range | out of range | proximity active |
| 2 | `A` AP | `wifi_clients > 0` | 0 clients (dim blue) | – |
| 3 | `E` Eyes | `eye_on` | off (dim) | – |
| 4 | `C` Clock | `clock_valid` | not synced (1 Hz blink) | – |

The letter replaces the 2 × 2 centre dot. Keep the boot reveal timing unchanged.

### WP12 – Alert stack with Master Caution

> Shipped in `hud_alert.hpp`: one pure table owns the four-slot queue, the
> priority-aware capacity rule that never evicts a latched warning, the
> edge-triggered IMU/temperature/FPS/PSRAM/Wi-Fi monitors with hysteresis,
> latched Warnings, the ack rule (remove only the visible warning, keep hidden
> `+N` warnings and timed Info/Caution), Master Caution selection, and the
> 8 px -> 224 px ease-out growth, 18 ms typing and 2 Hz warning border timing.
> `hud_ui` renders the y 106–124 box from that table; the web API, web-app
> button and Design Lab use the same action and fixture. The render pin proves
> missing/extra/reordered alerts change pixels and that the box is neither
> empty nor clipped at its growth/typing endpoints; `alert_native.cpp` pins
> queue capacity, edge vs steady frames, latch/ack and Master Caution; the
> ack path is covered by the preview action test plus the native ack rules.
> All 56 mode golden hashes are unchanged (no alert is queued in those frames).

- `enum class AlertLevel : uint8_t { Info, Caution, Warning };` queue of 4 entries
  `{ char text[40]; AlertLevel level; uint32_t start_ms, until_ms; bool latched; }`.
  `push_alert(msg)` stays as Info. Add `push_alert_level(msg, level)` and `ack_alerts()`.
- Built-in monitors in `hud_ui` (edge-triggered, with hysteresis), all from `HudInput`:
  - IMU lost (`imu_available` true → false): **Warning**, latched until acknowledged.
  - IMU temperature > 50 °C (clear < 47 °C): **Caution**.
  - `fps < 20` for > 2 s: **Caution**.
  - `free_psram_kb > 0 && < 512`: **Caution**.
  - Wi-Fi client connected / disconnected: **Info**.
- Visuals: one box in the existing slot (y 106–124). It shows the highest-priority
  alert, plus `+N` if more are queued. Headers are `J.A.R.V.I.S. // MSG` (cyan),
  `CAUTION` (amber) and `WARNING` (red). On entry the box grows from 8 px to full
  width over 120 ms (`ease_out_cubic`), then the text types at 18 ms per character.
  Warning also flashes a 1 px red screen border at 2 Hz for 3 s, or until
  acknowledged if latched.
- Ack: `/api/hud/action` with `action=ack` (`web_control.cpp` `hudAction` and
  `web_preview.py`), a web-app button, and the nod gesture (WP13).
- Lab: buttons that trigger an Info, a Caution and a Warning test alert.

### WP13 – Head-gesture recognition with visual feedback

> Shipped in `hud_gesture.hpp`: one pure detector fed only by `yaw_dps`,
> `pitch_dps`, `roll_deg` and `dt`. A nod is one pitch crossing of each sign
> (two crossings total), not four; the 900 ms window is measured between those
> crossings and a single fast turn is rejected. Shake is the symmetric rule.
> Tilt requires the 1.2 s hold and re-arms only below 20°; the 1.5 s cooldown
> keeps the rate edges and tilt release alive, so a second legitimate gesture
> needs no extra return to centre. The opt-in `gestures` setting (NVS `hudges`,
> JSON `gestures`) defaults off and is carried through the web app and the Lab.
> Nod acknowledges through `hud_alert::ack`, shake dismisses the visible
> Info/Caution (or uses the latch-safe warning ack), and tilt calls the new
> persisted `web_control::step_hud_mode(dir)`. The reticle arc/ring and all
> labels are drawn in `render_overlays`; the Lab mirrors the same state machine
> and exposes `__labGestureFixture`. `gesture_native.cpp`,
> `gesture_render_native.cpp`, `gesture.test.mjs` and `labparity` pin the traces,
> cooldown, off state, setting round-trip, arc/ring pixels and firmware/Lab rule.
> All 56 mode golden hashes are unchanged because these frames use the default
> (off) setting and no gesture; every single-frame capture starts from a clean
> canvas. FPS was not measured (no S3 board attached).

- New pure-C++ header `src/mask/hud/hud_gesture.hpp`, unit-testable, fed with
  `yaw_dps`, `pitch_dps`, `roll_deg` and `dt`:
  - **Nod** = pitch rate crosses +60 °/s and −60 °/s (either order) twice within
    900 ms while |yaw| < 40 °/s → acknowledge alerts.
  - **Shake** = the same on yaw while |pitch| < 40 °/s → dismiss the current alert.
  - **Tilt-hold** = |roll| > 25° for 1.2 s with rates < 20 °/s → next mode (right)
    or previous mode (left).
  - 1.5 s cooldown after each gesture.
- Setting `bool gestures = false` (opt-in; NVS `hudges`, JSON `gestures`).
- Visuals: while a gesture is partly recognised (progress `p`), draw an arc around
  the reticle at r = 26 from −90° over `2π·p`. Cyan = nod (`ACK`), amber = shake
  (`DISMISS`), white = tilt (`MODE >` / `< MODE`). On completion, a ring expands
  from r 26 to 34 and fades over 150 ms.
- Mode change: `hud_ui` exposes `bool take_gesture_mode_request(int8_t &dir)`;
  `main.cpp` applies it through the same `web_control` path that persists settings,
  so NVS, the web app and eye sync stay consistent.
- Tests: synthetic traces. A nod and a shake are detected. A slow look-around,
  walking-like noise and a single fast turn are **not** detected.

### WP14 – Suit Core: richer system telemetry

- Add to `HudInput` only what can really be measured. Candidates:
  `uint16_t free_heap_kb` (internal heap), `uint16_t frame_ms` (time of
  `hud_ui::update` + LVGL flush, measured in `main.cpp`), and `int8_t wifi_tx_dbm`.
  Do not add CPU load unless FreeRTOS run-time stats are actually enabled.
  Show `N/A` for anything unavailable in the emulator.
- Add a frame-time sparkline (44 samples, 0–40 ms scale with a 33 ms / 30 FPS
  reference line) in the right column between the oscilloscope box (ends at
  y ≈ 68) and the text block. Re-flow the text lines with 1 px spacing and check
  the layout in the simulator.
- **Implementation (WP14, done):** `hud_telemetry.hpp` owns the 44-sample ring,
  the 0–40 ms pixel map and the 33 ms reference. `free_heap_kb` is
  `ESP.getFreeHeap() / 1024` (internal heap). `wifi_tx_dbm` is the active
  maximum TX power from `esp_wifi_get_max_tx_power()` divided by 4 (IDF reports
  0.25 dBm steps); it is a real radio setting, not a per-packet power reading.
  `frame_ms` is measured in `main.cpp` from immediately before
  `hud_ui::update` until after `lv_refr_now()` has synchronously run every
  display flush chunk (`tft.pushImage` / SDL push). It does not wait for the
  16 ms LVGL refresh timer, which could flush after the measurement. The first
  frame has no previous measurement and is invalid; `frame_time_valid`, `free_heap_valid`
  and `wifi_tx_valid` keep `0` (a legal heap/TX/frame value) out of `N/A`.
- **Layout:** the plan scopes one 240 × 135 layout, not several panel layouts.
  That layout is pinned: oscilloscope y 24–68, sparkline y 69–75 (44 samples at
  2 px pitch), five 3 × 5 text rows y 76/82/88/94/100 (5 px glyph + 1 px gap)
  ending at y 104, two pixels above the y 106 alert box. The rows are
  `HEAP/PSRAM`, `FRAME/TXMAX`, `RATE/IMU`, `PWM`, `AP` (`TXMAX` is the
  configured ceiling, not per-packet activity).
- **Status path:** `/api/state.hud` adds `freeHeapKb`, `freeHeapValid`,
  `frameMs`, `frameTimeValid`, `wifiTxDbm` and `wifiTxValid`; the preview mirrors
  them. The Lab measures its own browser frame times into the same 44-sample
  window and displays the same rows.
- **Tests:** `test/telemetry_native.cpp` pins absent/zero samples, spikes, ring
  wrap, a steady window, the reflow geometry, the reference line, all five
  drawn text rows, top/bottom sparkline pixels and unchanged non-Suit-Core
  frames. `test/web/telemetry.test.mjs` pins the status wiring and runs that
  native test. All seven Suit Core goldens moved (six scene frames plus steady0);
  the other 49 are identical. No S3 board was attached: heap, TX and the real
  panel flush are compiled, not hardware-exercised; the emulator does measure
  its own frame time and draws the same sparkline.

### WP15 – Motion-adaptive declutter (descoped)

> Removed on user request. The `declutter` setting and `hud_declutter.hpp` are
> gone. The outer HUD no longer fades when the head turns; boot, fly-out and
> steady frames keep their authored opacity.

### WP16 – Halo breathing (reduced)

> The idle glint and its 2 px diagonal band were removed on user request.
> `hud_alive.hpp` owns only the 0.4 Hz halo breathing:
> `0.85 + 0.15·sin(2π·0.4 Hz·t)`. It runs only on a settled steady frame.
> `test/alive_native.cpp` and `test/web/alive.test.mjs` pin the 0.70–1.00
> bounds, quarter-wave samples, 2.5 s period, real halo canvas scaling and a
> steady-frame breathing check with unchanged core pixels; `labparity`
> compares the Lab formula with the firmware values.

---

## Phase 5 – Legibility profiles

### WP17 – Day / Night / Auto profiles

- `enum class LegibilityProfile : uint8_t { Standard, Day, Night, AutoClock };`
  (NVS `hudprof`, JSON `profile`).
- **Day:** a final post-pass LUT lifts every lit pixel whose brightest channel is
  below ~40 % to at least ~55 %. It also uses `width = 2` AA strokes (needs WP6),
  turns halos off, and sets the effective backlight to `max(setting, 230)`.
- **Night:** backlight cap 110 and halos × 0.6. No palette remap, so each mode
  keeps its identity (Stealth is already amber).
- **AutoClock:** Day from 08:00 to 18:00 when `clock_valid`, otherwise Standard.
- Apply it in `effective_backlight()` and as one post-pass. No per-mode code.
- An ambient light sensor would be **new hardware**. Do not implement it; only
  note it in `docs/hud-roadmap.md` as a hardware-dependent follow-up.
- **Implementation (WP17, done):** `hud_profile.hpp` owns the enum, AutoClock
  resolution, Day LUT/width/halo policy and the 230/110 backlight bounds. The
  bounds apply to the final effective backlight, including the boot boost and
  battle-damage scaling; only the intentional faceplate fade may go below the
  Day floor. The Canvas applies width 2, suppresses halos and lifts dim lit
  pixels in one final pass. Night
  scales halos by 0.6 without a palette remap.
  The setting
  is `profile` (NVS `hudprof`, JSON `profile`, default Standard) and round-trips
  through the web app, preview and Design Lab. All 56 golden hashes stayed
  identical because the shipped default is Standard.

---

## Progress

| WP | Title | Status |
|---|---|---|
| 1 | Proximity warning < 300 mm + sparkline | [x] |
| 2 | Animated mode transition | [x] |
| 3 | Radar channel wheel + waterfall | [x] |
| 4 | Optical alignment calibration | [x] |
| 5 | Mode frame rig (refactor) | [x] |
| 6 | Anti-aliased strokes | [x] |
| 7 | 5 × 7 numeric font | [x] |
| 8 | Stabilised rolling numbers | [x] |
| 9 | Phosphor persistence | descoped |
| 10 | Flight symbology | descoped (reverted) |
| 11 | Mark 46 status hexes | [x] |
| 12 | Alert stack / Master Caution | [x] |
| 13 | Head gestures | [x] |
| 14 | Suit Core system telemetry | [x] |
| 15 | Motion-adaptive declutter | descoped |
| 16 | Idle alive cues | reduced (halo only) |
| 17 | Legibility profiles | [x] |

If a package turns out to be impossible as specified (missing sensor, FPS budget
broken, parity not achievable), stop, record the reason under the package as a
`> Blocked:` note, and continue with the next independent package.
