// Generated from web/eyes.json by scripts/pack_web.py.
#pragma once
#include <cstdint>
namespace eyes {
struct StartupFrame { uint32_t atMs; float level; };
constexpr uint32_t kStartupDurationMs = 780;
constexpr StartupFrame kStartupFrames[] = {
    {0, 0.00000000f},
    {70, 1.00000000f},
    {130, 0.08000000f},
    {210, 0.92000000f},
    {290, 0.04000000f},
    {380, 1.00000000f},
    {780, 1.00000000f},
};
constexpr uint32_t kOtaPeriodMs = 2800;
constexpr float kOtaMinimum = 0.12000000f;
constexpr uint8_t kOtaBrightness = 180;
constexpr uint8_t kOtaColor[] = {0,255,0,0};
}
