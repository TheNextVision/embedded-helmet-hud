# Wiring illustration sources

## Physical ESP32-S3 module pinout

- Original creator: [atomic14](https://github.com/atomic14).
- Original project: [esp32-s3-pinouts](https://github.com/atomic14/esp32-s3-pinouts).
- Downloaded source: [esp32-s3.pdf](https://raw.githubusercontent.com/atomic14/esp32-s3-pinouts/main/esp32-s3.pdf).
- Retrieval date: 2026-11-08.
- Local unmodified source: [reference/atomic14-esp32-s3.pdf](reference/atomic14-esp32-s3.pdf).
- Source PDF SHA-256: `8ddb8a073a4c03ceca264f79596d787a03b0591aa0092185acfe17c463e16661`.
- License: [Creative Commons Attribution-ShareAlike 4.0 International](https://creativecommons.org/licenses/by-sa/4.0/).
- Full upstream license: [reference/LICENSE-CC-BY-SA-4.0.txt](reference/LICENSE-CC-BY-SA-4.0.txt),
  copied from the original project's LICENSE file.
- Adapted image: [esp32s3-n16r8-module-pinout.png](esp32s3-n16r8-module-pinout.png).
- Annotation prompt: [esp32s3-n16r8-module-pinout.prompt.txt](esp32s3-n16r8-module-pinout.prompt.txt).

The adapted physical pinout is also distributed under **CC BY-SA 4.0**. This
license applies to that adapted graphic, not to the firmware or independently
created illustrations.

Modifications: relabelled the module as WROOM-1-N16R8, replaced generic peripheral
function tags with the helmet's GPIO assignments, distinguished module pad numbers
from GPIO numbers, highlighted boot and internally occupied Octal-PSRAM pins,
and added project-specific supply, USB, display and eye-control notes. The
annotation was made using the built-in Imagegen tool. Physical pad order was
checked against Espressif's official WROOM-1/1U module datasheet.

The earlier `esp32s3-n16r8-mask-wiring.png` is a separate logical connection overview;
it does not show physical pad placement. Its prompts remain next to that image.

## Complete solder-ready mask wiring schematic (original project asset)

- Altium/EDA vector schematic: [esp32s3-mask-complete-wiring.svg](esp32s3-mask-complete-wiring.svg) ([PNG](esp32s3-mask-complete-wiring.png))
- Physical module (Pads 1–40) vector view: [esp32s3-mask-physical-wiring.svg](esp32s3-mask-physical-wiring.svg) ([PNG](esp32s3-mask-physical-wiring.png))
- Interactive dual-view browser workbench: [../../docs/mask-wiring-diagram.html](../../docs/mask-wiring-diagram.html)
- Sorted soldering connection list: [../../docs/mask-verbindungsliste.md](../../docs/mask-verbindungsliste.md)
- Generator script: [../../scripts/generate_mask_wiring_svg.py](../../scripts/generate_mask_wiring_svg.py)
- License: **MIT** (authored directly for this repository; does not copy `atomic14/esp32-s3-pinouts` artwork).
