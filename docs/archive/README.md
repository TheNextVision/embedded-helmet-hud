# Archive

Historical reference files, excluded from all builds.

## TFT configurations

`tft-config/` preserves the original TFT_eSPI setup selector and the ESP32 / ESP32-S3
setup files. They were previously stored in `lib/TFT_config/`. Their selector refers
to the original library layout and is not intended for use in this project.

Use [`include/mask/boards/`](../../include/mask/boards/) for all active display
configuration. See [hardware.md](../hardware.md) for wiring and colour handling.

`tft-config/tft_setup_esp32s3-pre-n16r8.h` preserves the prior S3 display harness
(GPIO35/36/37/38/39). It must not be used with N16R8, whose GPIO35/36/37 belong to
Octal PSRAM. The active module wiring is in [s3-module-wiring.md](../s3-module-wiring.md).
