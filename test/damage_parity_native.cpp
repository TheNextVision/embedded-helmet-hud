/**
 * Dump the complete battle-damage chain for all 8 modes x 3 models as raw
 * RGB565: mode art, signal overlays, model post pass and source plate.
 *
 * This uses the explicit hud_ui::render_damage_post_frame() entry point, so no
 * global HUD settings are mutated. test/web/labparity.test.mjs compares these
 * frames with the Design Lab's post-pass frames.
 */
#include "hud/hud_canvas.hpp"
#include "hud/hud_damage.hpp"
#include "hud/hud_types.hpp"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <string>

namespace {

void write_frame(const char *dir, int mode, int style, const lv_color_t *buf)
{
    char path[512];
    std::snprintf(path, sizeof(path), "%s/%d-%d.bin", dir, mode, style);
    std::FILE *f = std::fopen(path, "wb");
    assert(f != nullptr);
    for (int i = 0; i < hud_canvas::kW * hud_canvas::kH; ++i) {
        const uint8_t bytes[2] = {
            static_cast<uint8_t>(buf[i].full & 0xFFU),
            static_cast<uint8_t>((buf[i].full >> 8) & 0xFFU),
        };
        assert(std::fwrite(bytes, 1, 2, f) == 2);
    }
    assert(std::fclose(f) == 0);
}

} // namespace

int main(int argc, char **argv)
{
    assert(argc == 2);
    hud_ui::HudInput in{};
    in.now_ms = 12000U;
    in.temp_c = 28.5f;
    in.distance_mm = 850;
    in.distance_in_range = true;
    in.g_force = 1.2f;
    in.heading_deg = 37.0f;
    in.pitch_deg = 4.0f;
    in.roll_deg = -6.0f;
    in.imu_available = true;
    in.clock_valid = true;
    in.clock_hour = 12;
    in.clock_min = 34;
    in.eye_on = true;

    lv_color_t buf[hud_canvas::kW * hud_canvas::kH];
    for (int mode = 0; mode < 9; ++mode) {
        for (int style = 0; style < 3; ++style) {
            hud_canvas::Canvas canvas(buf);
            canvas.clear_clip();
            canvas.clear(lv_color_black());
            hud_ui::render_damage_post_frame(
                canvas, in, 1.0f, true,
                static_cast<hud_ui::HudMode>(mode),
                static_cast<hud_ui::DamageStyle>(style));
            write_frame(argv[1], mode, style, buf);
        }
    }
    std::puts("damage post parity frames: 27 written");
    return 0;
}
