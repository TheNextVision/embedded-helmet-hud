# Documentation

[Project overview and quick start](../README.md)

| I want to… | Read |
| --- | --- |
| Understand the controllers, modules and boot sequence | [Architecture](architecture.md) |
| Wire/program the selected bare S3-N16R8 mask module | [S3 module wiring](s3-module-wiring.md) |
| Open the interactive Altium-style wiring schematic | [Interactive wiring workbench](mask-wiring-diagram.html) ([PNG](../assets/wiring/esp32s3-mask-complete-wiring.png)) |
| Follow the sorted step-by-step mask soldering list | [Sorted connection list (`R1–R19`, `C1–C3`)](mask-verbindungsliste.md) |
| Wire the display or check board-specific pins | [Hardware](hardware.md) |
| See the illustrated C3 example with display, eyes, UART and IMU | [C3 wiring example](c3-wiring-example.md) |
| Wire and control the eye LEDs | [Eye lighting](eyes.md) |
| Use/build the mobile offline webapp and Wi-Fi OTA on the S3 | [Web control](web-control.md) |
| Change the HUD or feed it sensor values | [HUD](hud.md) |
| Build and run the HUD on a PC | [Simulator](emulator.md) |
| Work on communication between controllers | [UART protocol draft](uart-protocol.md) |
| See planned work | [Roadmap](roadmap.md) |
| Find historical display setups | [Archive](archive/README.md) |

Hardware tables distinguish the new N16R8 module wiring from the original display
setup verified on a previous ESP32-S3 harness. The UART link and main controller are planned; their documentation is
not a claim that the firmware already implements them.

Version history lives in [CHANGELOG.md](../CHANGELOG.md).
