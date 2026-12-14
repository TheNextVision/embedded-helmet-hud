#include "hal/imu_filter.hpp"
#include <cassert>
#include <cmath>
#include <cstdint>

namespace {

int16_t to_raw(float dps)
{
    return static_cast<int16_t>(std::lround(dps * imu_filter::GyroProcessor::kLsbPerDps));
}

bool near(float a, float b, float eps = 0.05f)
{
    return std::fabs(a - b) <= eps;
}

} // namespace

int main()
{
    const imu_filter::AxisMap map{1, 0, 1.0f, 1.0f}; // yaw=Y, pitch=X

    // 1. Startup bias subtraction (matching the user's real MPU-6500 resting drift)
    {
        imu_filter::GyroProcessor proc;
        proc.set_bias(2.65f, 7.39f, -0.01f);
        const auto rest = proc.process_raw(to_raw(2.65f), to_raw(7.39f), to_raw(-0.01f), map);
        assert(rest.yaw_dps == 0.0f);
        assert(rest.pitch_dps == 0.0f);
    }

    // 2. Soft deadzone: < 1.2 deg/s is zeroed; larger motion subtracts deadzone smoothly
    {
        imu_filter::GyroProcessor proc;
        proc.set_bias(0.0f, 0.0f, 0.0f);
        const auto jitter = proc.process_raw(to_raw(1.0f), to_raw(-1.1f), 0, map);
        assert(jitter.yaw_dps == 0.0f);
        assert(jitter.pitch_dps == 0.0f);

        const auto turn = proc.process_raw(to_raw(-11.2f), to_raw(21.2f), 0, map);
        assert(near(turn.yaw_dps, 20.0f));
        assert(near(turn.pitch_dps, -10.0f));
    }

    // 3. Axis mapping and inverted signs
    {
        imu_filter::GyroProcessor proc;
        const imu_filter::AxisMap flipped{2, 1, -1.0f, -1.0f}; // yaw=-Z, pitch=-Y
        const auto out = proc.process_raw(0, to_raw(11.2f), to_raw(-31.2f), flipped);
        assert(near(out.yaw_dps, 30.0f));
        assert(near(out.pitch_dps, -10.0f));
    }

    // 4. Adaptive bias tracks slow drift (< 3 deg/s) and ignores fast head turns
    {
        imu_filter::GyroProcessor proc;
        proc.set_bias(0.0f, 0.0f, 0.0f);
        for (int i = 0; i < 400; ++i) {
            (void)proc.process_raw(to_raw(1.5f), to_raw(-2.0f), to_raw(0.5f), map);
        }
        float bx = 0.0f, by = 0.0f, bz = 0.0f;
        proc.bias(bx, by, bz);
        assert(bx > 1.2f && by < -1.6f && bz > 0.4f);

        const float before_x = bx;
        const auto fast = proc.process_raw(to_raw(45.0f), to_raw(-50.0f), 0, map);
        proc.bias(bx, by, bz);
        assert(bx == before_x);
        assert(fast.yaw_dps < -40.0f && fast.pitch_dps > 40.0f);
    }

    return 0;
}
