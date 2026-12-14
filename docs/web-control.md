# Mobile Helmet Web App

![Mobile UI on simulated ESP](screenshots/web-control-mobile.jpg)

The web app is designed for smartphones in the dark glowing-blue style of the
lightsaber project. The custom helmet is displayed using pre-rendered images.
Neither WebGL, nor a 3D model, nor external libraries are loaded.
All files are served directly from the ESP; no internet access is required.

## Connection

After a later, explicitly authorized initial installation of firmware **and**
LittleFS image:

1. Connect to the access point defined in `include/secrets.h` (see `docs/configuration.md`).
2. Stay connected to the Wi-Fi even if the phone reports "No Internet".
3. Open **http://192.168.4.1/**; alternatively via mDNS `http://ironman.local/`.

Wildcard DNS and captive-portal redirects are intentionally disabled so iOS stays
reliably on the helmet Wi-Fi and you can open `http://192.168.4.1/` directly in
Safari and add it to the Home Screen. The web app is a mobile browser interface;
it requires no installation. `MASK_AP_SSID` and `MASK_AP_PASSWORD` can be
overridden locally as build defines. Access to the device Wi-Fi grants control.

## Eyes and Faceplate Preview

- Turn eyes on/off, three subtle presets **White / Ice Blue / Red**, master
  brightness, and a separate white channel. No rainbow palette or arbitrary color
  picker.
- Optional **780 ms startup sequence with only two slower flickers**, followed by
  steady continuous light.
  Only an OFF-to-ON transition starts the sequence. Repeated ON commands,
  color/brightness adjustments, and reconnecting do not replay it.
- During an actual **OTA transfer**, the eyes automatically pulse slowly green
  (2.8 s period). Simply enabling OTA does not trigger this. The temporary
  indicator works even when the eyes were previously turned off and uses its
  own bounded brightness. User settings are preserved: after an error they are
  restored; after success green stays active until reboot. This waveform also
  lives in `web/eyes.json`.
- Breathing, pulse, and other continuous effects have been removed. The eyes
  start OFF at boot.
- Existing hardware remains unchanged: both eyes share four LEDC channels,
  5 kHz / 8-bit, gamma 2.0, S3 **R=4, G=5, B=6, W=7**, active-high outputs for
  the documented transistor stages. The assignment remains documented as
  provisional and must be verified on the wiring harness.
- Faceplate open/close is a **local image preview** across seven render stages.
  Servo, end-stops, and main controller firmware will follow later.
  `/api/faceplate` therefore returns 501 and the real position remains `unknown`.
- Status cards display eye state and connection status, not fabricated battery,
  sensor, or RSSI readings. The bars are a connection icon.

The display follows the PWM targets output by the ESP. There is no electrical
LED feedback or position sensing yet. Visible light color and intensity are an
approximation, not an LED/screen calibration.

## Shared State

`web/eyes.json` describes the time-limited startup sequence. The packer generates
`src/mask/eyes/eyes_sequence_generated.hpp`; firmware and browser use the same
stages, gamma correction, and rounding. Elapsed time since power-on is tracked
with a rollover-safe `uint32_t` interval.

`GET /api/state` returns protocol version 2, boot ID, revision, ESP uptime,
`eyes` (`on`, `startupFlicker`, `brightness`, `color`, `startupElapsedMs`),
faceplate availability, and OTA status. The `hud` object also carries the
measured Suit Core telemetry: `freeHeapKb`/`freeHeapValid` (internal heap),
`frameMs`/`frameTimeValid` (latest completed `hud_ui::update` plus forced LVGL flush) and
`wifiTxDbm`/`wifiTxValid` (active Wi-Fi maximum TX power). A value of `0` is
legal, so clients must check the validity flag before rendering it; invalid
values are shown as `N/A` on the HUD. The browser polls sequentially roughly
every 200 ms and extrapolates the startup phase using a monotonic clock plus
half the round-trip time. The direct command response returns the initial state
immediately. Network latency and browser frame rate prevent guaranteed
millisecond synchronization.

`POST /api/eyes` expects URL-encoded `boot`, `revision`, `on`,
`startupFlicker`, `brightness`, `r`, `g`, `b`, `w`. Booleans are 0/1, channel
values are integers 0–255. Stale states receive HTTP 409, invalid values 400,
and commands during an OTA transfer 423. Foreign browser origins are rejected;
there is no CORS allowance. Commands use explicit target states.

Without a valid state for 1.5 s, the eye controls are locked and the last view
is frozen. No offline commands are queued or replayed later. Upon reconnection,
the current ESP state is adopted. Values persist during runtime; after a reboot
the boot defaults apply (OFF, flicker enabled, RGBW 0/120/255/160, brightness 200).

## HUD Tab & Live Controls

The **HUD** tab in the mobile web app controls the mask display live over `POST /api/hud` and `POST /api/hud/action` (settings are stored in NVS under namespace `"imhud"`):

- Switch between all **8 HUD interfaces** (`Mark 46 Pro`, `Combat / Red Tactical`, `Flight / Horizon`, `RF Signal Radar`, `3D Suit Core`, `Stealth / Night-Ops`, `Mark II Test-Flight`, `Mark III Classic`), with optional automatic **eye-preset sync** per mode.
- Adjust **GPIO21 Backlight PWM** (`25–255`), **3-step glow**, **impact glitch**, and **faceplate-open auto-standby**.
- Choose one of **3 battle-damage models** (`Optik-Ausfall`, `Thermischer Schaden`, `Signalverlust`; `damageStyle` 0–2, NVS `dmgsty`). The selected model is stored with the HUD state and mapped onto all 8 modes. `POST /api/hud` accepts an optional `damageStyle` field; values outside 0–2 are rejected with HTTP 400.
- Choose one of **4 boot animations** (`Mark VII Assembly`, `J.A.R.V.I.S. Wake`, `Power Surge`, `Nano Weave`); the choice is stored in NVS (`bootsty`) and applies to every HUD mode.
- Tune `maxOffsetX`, `maxOffsetY`, `returnMs`, and `damping` live without re-flashing.
- Correct the optical centre with `centerDx` (−20…+20 px) and `centerDy` (−12…+12 px, NVS `hudcdx` / `hudcdy`). The finished frame is shifted by whole pixels and the uncovered edge is black, so the HUD geometry never changes. `calibGrid=1` replaces the HUD with the 10 px alignment grid (runtime only, never stored). Both centre fields are optional in `POST /api/hud`; out-of-range or non-numeric values return HTTP 400.
- Anti-aliased strokes are on by default. `aaLines=0` turns them off (NVS `hudaa`); the field is optional in `POST /api/hud` and any value other than 0 or 1 returns HTTP 400.
- Head gestures are opt-in and off by default (`gestures=1`, NVS `hudges`; JSON `gestures`). A nod acknowledges the visible latched warning, a shake dismisses the visible Info/Caution, and a 1.2 s head tilt changes to the next (right) or previous (left) HUD mode through the same persisted path as the web/serial mode controls, including eye sync (suppressed while booting, during OTA transfer, or while the faceplate is open). The field is optional in `POST /api/hud` and any value other than 0 or 1 returns HTTP 400.
- Legibility profile is `0` Standard, `1` Day, `2` Night or `3` AutoClock (`profile`, NVS `hudprof`; JSON `profile`, default `0`). Day uses a final lift LUT, 2 px AA cores, no halos and a backlight floor of 230; Night caps the backlight at 110 and scales halos by 0.6; AutoClock is Day 08:00–18:00 only with a valid clock. The field is optional in `POST /api/hud` and any value outside 0–3 returns HTTP 400.
- Trigger **Boot Cascade**, **Impact Glitch**, **ToF Range-Lock**, or push custom ASCII **J.A.R.V.I.S. alerts** (`1–28` chars). **Acknowledge** sends `action=ack` and removes the visible latched warning; hidden `+N` warnings stay latched for another ack, and timed Info/Caution alerts stay until their 3.5 s timeout; the browser also syncs local wall-clock time automatically upon connection.

## Wi-Fi OTA Like Lightsaber and Speedometer

The workflow matches the two existing projects:
[Lightsaber OTA](https://github.com/TheNextVision/motion-reactive-led-saber/blob/main/docs/ota.md),
[Speedometer OTA](https://github.com/TheNextVision/gps-speedometer/blob/main/OTA.md).

1. Connect phone and computer to the helmet Wi-Fi.
2. Open **System → Wi-Fi OTA**. Enter a session password
   (8–64 visible ASCII characters without spaces). There is no built-in default.
3. **Enable OTA for 5 minutes**. The window can be disabled earlier.
4. Only run manually when an update is actually intended:

   ```powershell
   pio run -e mask_esp32s3_ota -t upload
   ```

   The OTA environment uses `espota`, `192.168.4.1` and port 3232. The upload
   password is read from `THENEXTVISION_OTA_PASSWORD`; never commit credentials.

The app never uploads a firmware file. ArduinoOTA is off after boot, has a
five-minute unlock window, and lets an in-progress transfer finish. The password
is only used for the session, never persisted, and never output in status or
logs. The app clears the custom password field after submission. Progress and
errors appear in the app.

Only app firmware is allowed: ArduinoOTA filesystem transfers are aborted in the
start callback before the first write block. The existing partitioning with two
app slots is preserved. A missing second slot prevents activation. During
transfer, eye commands, further OTA control commands, and file fetches are
locked; status requests continue to be served in the progress callback. After
successful verification, locks remain active until the 1.5 s delayed reboot.
Errors do not activate incomplete firmware and allow retrying.

Only use firmware from this helmet project with a matching flash layout. A valid
ESP32 image is not automatically verified as belonging specifically to the helmet.
OTA does not modify the web images or LittleFS files; that still requires a
separate, explicitly intended filesystem upload. Maintain stable power supply and
Wi-Fi range. The firewall must allow the ESP callback connection back to the
computer. Password authentication does not encrypt the transfer.

## Images, Storage, and Execution

Image source: `AI_eigenerHelm-45_Satiniert_Bereinigt.blend` in the configured
Blender directory. `scripts/render_mobile_helmet.py` renders only `Helmet`,
`FacePlate`, `BackPlate`, `Ear left`, `Ear right`, `Eyes` against a transparent
background. The original Blender files are never saved or modified. The scene
receives camera/lighting and a red-gold PBR color grade tuned for small screens
only in memory; original normal maps remain intact.

Seven positions each contain a 600×720 WebP with dark eyes and a separate eye
mask. The image sequence cross-fades across stages over roughly 900 ms when
opening/closing. The faceplate first detaches slightly forward, then travels
mostly upward and slides back slightly tilted over the forehead. This replaces
the earlier simple pivot around a fixed brow hinge. Eye color and PWM intensity
are composited on top; even when open, the eyes track the faceplate. The
compound motion is inspired by an
[animatronic linkage build log](https://www.instructables.com/Animatronic-Iron-Man-Mk-III-suit/).
It is a visual approximation and not a servo calibration of the physical helmet.

All web files combined take **455,615 bytes (~445 KiB gzipped)** across 49 assets in LittleFS (exact figures:
`web-manifest.json`). The budget cap is 1 MiB. The existing `spiffs` partition
of `0x360000` bytes (3.375 MiB) is used as LittleFS. Files are streamed from
flash; image decoding happens on the phone.

HTTP and ArduinoOTA run on the network task on Core 0. A mutex serializes eye
commands and PWM updates with the main loop. File downloads do not hold this
mutex; HUD rendering and non-blocking eye control keep running in the main loop.

## Building and Local Verification — Without Flashing

No npm or 3D runtime dependencies. Pre-rendered images, gzip files, and the
generated header are checked in. After web or sequence changes:

```powershell
python scripts/pack_web.py
npm test
pio run -e mask_esp32s3
pio run -e mask_esp32s3 -t buildfs
python scripts/web_preview.py
```

The preview listens on `127.0.0.1:8765` by default. Set `WEB_PREVIEW_PORT` to use
another port; the test suite does this to avoid collisions with a running copy.

`npm test` requires Node, Python and `g++`; it installs nothing. The packer requires only
Python. A pre-build check prevents mismatched source/gzip files or diverging
firmware sequences. The preview at `http://127.0.0.1:8765/` explicitly shows
"LOCAL SIMULATOR" / "LOKALER SIMULATOR". It controls no hardware and offers no
OTA file transfer. Re-rendering requires Blender and Pillow for WebP conversion:

```powershell
& '<path/to/blender.exe>' --factory-startup --background '<path/to/helmet.blend>' --python scripts/render_mobile_helmet.py
python scripts/convert_mobile_renders.py
python scripts/pack_web.py
```

## Verification and Open Hardware Tests

- S3 firmware and existing PC simulator compiled cleanly.
- LittleFS image built cleanly; no USB/OTA upload was executed.
- Twenty-seven automated test suites (38 test cases) verify asset
  budget/integrity, local-only imports, image sequence, startup sequence, gamma,
  state, mobile EN/German i18n completeness, password rules, the preview
  action, the real C++ modules, and a live firmware-vs-Design-Lab complete
  damage-chain (24/24) and steady-frame (8/8) comparison. The parity test runs the real Lab in headless Chrome; set
  `CHROME_PATH` when Chrome is not installed in a standard location. The PWM
  test compares 18 timing cases including `millis()` rollover exactly against
  browser math and verifies that repeated ON does not restart.
  Five more cases compare the green OTA pulse against the browser curve; the
  test also verifies restoring a previously OFF state.
- The real OTA controller runs in a host test with simulated Arduino/network
  adapters: enable, expiry, rollover, missing slot, password, progress, transfer
  lock, network errors, filesystem rejection, and delayed reboot.
- The preview server is started for real in a test: a valid `bootstyle`
  request is stored, reflected in the returned and freshly fetched state, and
  bumps the revision; out-of-range, missing, extra and non-numeric arguments
  return HTTP 400. A second real-server test round-trips both valid
  `damageStyle` bounds and the middle value through `POST /api/hud`, verifies
  that omitting the field keeps the stored model, and rejects `3`, `-1` and `x`
  with HTTP 400. WP17 adds `profile`
  (`0`–`3`) to the same parser and preview, and its native test pins the LUT,
  AutoClock boundaries, backlight floor/cap and NVS `hudprof` field.
- A native host test compiles the real `hud_ui.cpp` against a canvas stub and
  renders all 8 modes × 3 damage models. It checks that every mode has three
  distinct drawings, that damage-off differs from every model, and that all 24
  frames are unique. A second native test locks the `dmgsty` NVS key, 0–2 range
  and `damageStyle` snapshot field.
- Mobile browser check against simulated ESP: eyes on/off, color/brightness
  selection, flicker toggle, image preview, system navigation, OTA
  enable/disable, as well as disconnect and reconnect.

Still to verify on real hardware: AP/portal on phones, actual wiring, LED
polarity/currents, visible startup flicker and timing, power rail under Wi-Fi
load, runtime heap and task stability, multiple clients, real OTA
authentication, firewall/callback connection, abort/retry, and boot after
update. These tests require a separately authorized installation. Servo and
kinematics remain a later stage.
