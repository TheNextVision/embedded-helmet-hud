# Third-party components

This project uses the following third-party components. The license of each component
applies.

| Component | Integration | License | Source |
| --- | --- | --- | --- |
| TFT_eSPI 2.5.43 | PlatformIO (`lib_deps`) | FreeBSD | <https://github.com/Bodmer/TFT_eSPI> |
| LVGL 8.x | PlatformIO (`lib_deps`) | MIT | <https://github.com/lvgl/lvgl> |
| lv_drivers 8.3.0 (SDL driver only, `lib/lv_sdl`) | local, trimmed | MIT | <https://github.com/lvgl/lv_drivers> |
| atomic14 ESP32-S3 pinout and project adaptation | documentation graphic (`assets/wiring/`) | CC BY-SA 4.0 | <https://github.com/atomic14/esp32-s3-pinouts> |
| SDL2 | system package (simulator) | zlib | <https://www.libsdl.org/> |

Notes:

* TFT_eSPI is used unmodified from the registry; the project-specific configuration lives
  outside the library in `include/mask/boards/tft_setup_*.h`.
* `docs/archive/tft-config/` preserves older setup files for reference only; they are
  excluded from the build.
* The mobile webapp has no third-party JavaScript runtime. ArduinoOTA comes from
  the pinned Arduino-ESP32 framework. Its workflow follows the user's
  [Lightsaber](https://github.com/TheNextVision/motion-reactive-led-saber) and
  [Speedometer](https://github.com/TheNextVision/gps-speedometer) projects.

The physical S3 module pinout is an adaptation of atomic14's diagram. It retains
CC BY-SA 4.0; the repository license does not replace that license. Original
PDF, full license and modification notes are retained in
[assets/wiring/SOURCES.md](assets/wiring/SOURCES.md).
