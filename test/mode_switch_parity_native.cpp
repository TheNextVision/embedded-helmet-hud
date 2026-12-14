/**
 * Dump the firmware switch layer across the 1350 ms real-HUD depth choreography
 * for the browser parity test. The tool is test-only and compiles with -DHUD_TEST_HOOKS.
 */
#include "hud/hud_canvas.hpp"
#include "hud/hud_types.hpp"
#include "hud/hud_ui.hpp"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>

int main(int argc, char **argv)
{
    assert(argc == 2);
    static uint16_t frame[hud_canvas::kW * hud_canvas::kH];
    const uint32_t times[] = {0, 175, 360, 485, 740, 1055, 1350};
    for (uint32_t elapsed : times) {
        std::memset(frame, 0, sizeof(frame));
        hud_ui::render_switch_probe(hud_ui::HudMode::Mark46, hud_ui::HudMode::Combat,
                                    elapsed, frame);
        int lit = 0;
        for (int i = 0; i < hud_canvas::kW * hud_canvas::kH; ++i) {
            if (frame[i] != 0) ++lit;
        }
        assert(lit > 100);
        char path[512];
        std::snprintf(path, sizeof(path), "%s/%u.bin", argv[1],
                      static_cast<unsigned>(elapsed));
        FILE *out = std::fopen(path, "wb");
        assert(out != nullptr);
        const size_t wrote = std::fwrite(frame, sizeof(uint16_t),
                                         hud_canvas::kW * hud_canvas::kH, out);
        std::fclose(out);
        assert(wrote == hud_canvas::kW * hud_canvas::kH);
    }
    std::puts("7 switch frames written");
    return 0;
}
