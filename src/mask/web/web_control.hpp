#pragma once
#include <cstddef>
#include <cstdint>
#include "hud/hud_types.hpp"

namespace web_control {

void begin();
// Owns eyes::update on the S3. Serializes hardware writes with web commands.
void update(uint32_t now);

hud_ui::HudSettings hud_settings();
void cycle_hud_mode();
/** Advance (+1) or rewind (-1) the HUD mode, persisting NVS and eye sync. */
void step_hud_mode(int8_t dir);
void consume_hud_events(bool &boot_req, bool &glitch_req, bool &lock_req,
                        bool &ack_req, char *alert_buf, size_t alert_len);
bool consume_open_fx();
bool manual_open();
void level_offsets(float &pitch_deg, float &roll_deg);
void save_level_offsets(float pitch_deg, float roll_deg);
void consume_level_events(bool &level_req, bool &reset_req);
bool get_clock(uint32_t now_ms, uint8_t &h, uint8_t &m, uint8_t &s);
void publish_telemetry(const hud_ui::HudInput &in);
uint8_t connected_clients();
bool ota_status(uint8_t &progress_out);
void get_rf_snapshot(hud_ui::RfSnapshot &out);

} // namespace web_control
