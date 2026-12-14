/**
 * @file rf_scanner.hpp
 * Non-blocking 2.4 GHz Wi-Fi scanner on ESP32-S3 for the HUD RF Signal Monitor.
 */
#pragma once

#include "hud/hud_types.hpp"

namespace rf_scanner {

void init();
void tick(bool active, bool ota_busy);
void snapshot(hud_ui::RfSnapshot &out);

} // namespace rf_scanner
