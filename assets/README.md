# Assets

`graphics/Testbild_1.h` is a retained display test image encoded as a C header.
It is not included in the firmware or simulator builds. Keep diagnostic images here;
application code and board configuration belong in `src/` and `include/`.

`wiring/esp32c3-mask-wiring.png` illustrates the user-supplied C3 board pinout.
See [the C3 wiring example](../docs/c3-wiring-example.md) for the pin table, power
constraints, boot-pin considerations and firmware status. Its generation prompts
are preserved in `wiring/esp32c3-mask-wiring.prompt.txt`.

`wiring/esp32s3-n16r8-mask-wiring.png` is the selected S3 module wiring overview.
See [the S3 module guide](../docs/s3-module-wiring.md) for exact pads, bench power,
USB connector numbering and firmware status. Prompts are stored alongside the PNG.

`wiring/esp32s3-n16r8-module-pinout.png` shows the physical module pad arrangement
with project assignments. It adapts atomic14's pinout under CC BY-SA 4.0. See
[wiring/SOURCES.md](wiring/SOURCES.md) for the original vector PDF, attribution
and license. The logical wiring overview above remains a companion diagram.
