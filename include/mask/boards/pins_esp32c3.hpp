/**
 * @file pins_esp32c3.hpp
 * Eye-lighting capability for the ESP32-C3 mask controller.
 *
 * The eye backend needs four shared R/G/B/W channels, within the C3's six
 * LEDC channels. Eye outputs remain disabled until the actual board's display,
 * eye, UART and debug pin assignment is selected and documented.
 *
 * DevKitM-1 exposes GPIO0-10 and GPIO18-21. Its USB-UART bridge uses 20/21;
 * native USB uses 18/19 only when selected. GPIO2/8/9 are strapping pins,
 * GPIO8 also drives the RGB LED and GPIO9 is connected to the BOOT button.
 * See docs/hardware.md for the verified resource limits and board references.
 */
#pragma once

#if MASK_ENABLE_EYES
#error "ESP32-C3: eye pins are not assigned yet — build with -D MASK_ENABLE_EYES=0"
#endif
