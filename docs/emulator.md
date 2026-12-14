# PC simulator (SDL2)

The simulator renders **the same** UI code as the hardware (`src/mask/hud/`) in an SDL2
window. That makes it possible to change and inspect the HUD in seconds without
flashing – and without the helmet being within reach.

## Prerequisites (Windows)

The simulator is currently configured for **Windows only**.

* PlatformIO (CLI or VS Code)
* [MSYS2](https://www.msys2.org/) with the MinGW64 compiler and SDL2. Install them
  in the MSYS2 shell:

  ```sh
  pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-SDL2
  ```

`scripts/native_simulator.py` uses `C:/msys64/mingw64` for the compiler, SDL2
headers, libraries and GUI linker flags. For another installation location, set
`MSYS2_MINGW_PREFIX` before building and launching. In PowerShell:

```powershell
$env:MSYS2_MINGW_PREFIX = "D:/msys64/mingw64"
```

After changing the toolchain prefix, clean with `pio run -e mask_emulator -t clean`.

## Build and run

```bash
pio run -e mask_emulator
```

```bat
run_sim.bat
```

`run_sim.bat` prepends the configured MinGW64 `bin` directory to `PATH` for its
own process and reports a missing executable with the build command. The script
`scripts/native_simulator.py` has already copied the required runtime DLLs (`SDL2.dll`,
`libstdc++-6.dll`, `libgcc_s_seh-1.dll`, `libwinpthread-1.dll`) next to `program.exe`
during the build.

The window shows the panel at 2× (`SDL_ZOOM=2`), i.e. 480 × 270 px.

## What the simulator shows

* Exactly the same UI, colours and LVGL widgets as on the hardware.
* Mock sensor data from `src/mask/main.cpp`: a fast distance sweep (500…2000 mm), random
  system load and a sinusoidal gyro trace that makes the reticle parallax visible – all
  at a 50 ms interval.
* Mouse and keyboard are registered as LVGL input devices (currently unused, but ready
  for interactive screens).

## Limits

* No real peripherals: sensors, LEDs and UART are mocked or absent.
* The SDL panel is read through `lv_color_to32` (bit fields), so it is byte-order
  independent. Hardware colour faults (byte swap, BGR) therefore do **not** show up in
  the simulator – those require looking at the real panel.
* The optics (mirroring, lens distortion) are not simulated.
* CI builds the three ESP32 firmware environments. Build and check the simulator
  locally on Windows when changing the HUD or simulator setup.

## Troubleshooting

| Symptom | Cause / fix |
| --- | --- |
| `SDL2.dll was not found` | Runtime DLLs missing beside `program.exe` – use `run_sim.bat` or put `C:\msys64\mingw64\bin` on `PATH` |
| `timespec_get` undeclared | the wrong compiler (e.g. Strawberry Perl) was used. `scripts/native_simulator.py` prepends MSYS2; check the MSYS2 installation |
| linker error `WinMain` | `-mwindows` is missing; MSYS2's `libSDL2main.a` only provides `WinMain` |
| `lv_conf.h` not found | `-Iinclude` is missing from the build flags |
| window empty / closes immediately | open a console and run `program.exe` directly to see the error message |
