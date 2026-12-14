/**
 * @file hud_damage.hpp
 * Explicit battle-damage frame entry point for host parity tests.
 *
 * The production renderer still uses HudSettings, but tests must be able to
 * draw every mode/style combination without mutating global settings.
 */
#pragma once

#include "hud_canvas.hpp"
#include "hud_types.hpp"

namespace hud_ui {

/** Draw only the battle-damage overlay (art plus source plate) for one
 *  mode/style into a cleared canvas. */
void render_damage_frame(hud_canvas::Canvas &canvas, const HudInput &in,
                         float scale, HudMode mode, DamageStyle style);

/** Draw the complete damage chain (mode art, signal overlays, model post pass,
 *  source plate) for one mode/style into a cleared canvas. */
void render_damage_post_frame(hud_canvas::Canvas &canvas, const HudInput &in,
                              float scale, bool heavy, HudMode mode, DamageStyle style);

} // namespace hud_ui
