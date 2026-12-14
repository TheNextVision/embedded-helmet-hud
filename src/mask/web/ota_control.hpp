#pragma once
#if defined(ARDUINO) && defined(MASK_BOARD_ESP32S3)
#include <Arduino.h>
class WebServer;
namespace ota_control {
// All methods/callbacks are owned by the existing web task on core 0.
bool enable(const String& password);
bool disable();
bool busy();
uint8_t progress_pct();
String describe();
void tick(WebServer& server);
}
#endif
