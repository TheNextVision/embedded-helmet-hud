/**
 * WP11: pins the Mark 46 I/T/A/E/C status rules shared by firmware and Lab.
 *
 * Every OK/degraded/fault classification comes from known inputs, so a wrong
 * threshold or a swapped channel fails here instead of only moving a golden
 * hash. The JSON geometry/tones/reveal block is compared with the Design Lab
 * fixture in labparity.test.mjs.
 */
#include "hud/hud_status.hpp"

#include <cassert>
#include <cmath>
#include <cstdio>

namespace {

using namespace hud_status;

const char *state_name(State s)
{
    switch (s) {
        case State::Ok: return "ok";
        case State::Degraded: return "degraded";
        case State::Fault: return "fault";
        default: return "?";
    }
}

const char *tone_name(Tone t)
{
    switch (t) {
        case Tone::Cyan: return "cyan";
        case Tone::Amber: return "amber";
        case Tone::Red: return "red";
        case Tone::DimBlue: return "dimblue";
        case Tone::DimCyan: return "dimcyan";
        default: return "?";
    }
}

void print3(double v)
{
    std::printf("%.3f", std::round(v * 1000.0) / 1000.0);
}

struct Case {
    bool imu;
    bool tof;
    bool prox;
    unsigned clients;
    bool eyes;
    bool clock;
};

Case cases[4] = {
    {true, true, false, 1, true, true},
    {false, true, false, 0, false, false},
    {true, false, false, 0, false, false},
    {true, true, true, 0, false, false},
};

State case_states[4][5];
Tone case_tones[4][5];

const Channel kChannels[5] = {
    Channel::Imu, Channel::Tof, Channel::Ap, Channel::Eyes, Channel::Clock};

} // namespace

int main()
{
    // The table covers every state each channel can produce:
    //   IMU  OK / fault, no degraded.
    //   ToF  OK / degraded out of range / fault while proximity is active.
    //   AP   OK with clients / degraded at zero.
    //   Eyes OK on / degraded off.
    //   Clock OK synced / degraded unsynced (blinking in the renderer).
    for (int i = 0; i < 4; ++i) {
        const Case &c = cases[i];
        const Snapshot s = classify(c.imu, c.tof, c.prox, static_cast<uint8_t>(c.clients),
                                    c.eyes, c.clock);
        case_states[i][0] = s.imu;
        case_states[i][1] = s.tof;
        case_states[i][2] = s.ap;
        case_states[i][3] = s.eyes;
        case_states[i][4] = s.clock;
        for (int ch = 0; ch < 5; ++ch) {
            case_tones[i][ch] = tone(kChannels[ch], case_states[i][ch]);
        }
    }

    assert(case_states[0][0] == State::Ok);
    assert(case_states[0][1] == State::Ok);
    assert(case_states[0][2] == State::Ok);
    assert(case_states[0][3] == State::Ok);
    assert(case_states[0][4] == State::Ok);

    assert(case_states[1][0] == State::Fault);
    assert(case_states[1][1] == State::Ok);
    assert(case_states[1][2] == State::Degraded);
    assert(case_states[1][3] == State::Degraded);
    assert(case_states[1][4] == State::Degraded);
    assert(case_tones[1][0] == Tone::Red);
    assert(case_tones[1][1] == Tone::Cyan);
    assert(case_tones[1][2] == Tone::DimBlue);
    assert(case_tones[1][3] == Tone::DimCyan);
    assert(case_tones[1][4] == Tone::Amber);

    assert(case_states[2][0] == State::Ok);
    assert(case_states[2][1] == State::Degraded);
    assert(case_tones[2][1] == Tone::Amber);

    // Proximity wins over range: a near target is a fault, never OK.
    assert(case_states[3][1] == State::Fault);
    assert(case_tones[3][1] == Tone::Red);

    // Clock blink is a 1 Hz square wave: visible at 0..499, 1000..1499, ...
    assert(clock_visible(0));
    assert(clock_visible(499));
    assert(!clock_visible(500));
    assert(!clock_visible(999));
    assert(clock_visible(1000));
    assert(clock_visible(12000));
    assert(!clock_visible(12500));

    // Boot reveal starts at 0.54, reaches half at 0.62 and is full at 0.90 for
    // hex 0; later hexes start 45 ms apart.
    assert(reveal(0, 0.54f) == 0.0f);
    assert(std::fabs(reveal(0, 0.62f) - 0.5f) < 1e-5f);
    assert(reveal(0, 0.90f) == 1.0f);
    assert(reveal(1, 0.54f) == 0.0f);
    assert(std::fabs(reveal(1, 0.665f) - 0.5f) < 1e-3f);

    // Geometry is the scope of record: five positions, 6 px radius, 18/14 px
    // slide, 500 ms blink half-period, letters I/T/A/E/C.
    assert(kHexCount == 5);
    assert(kHexX[0] == 34 && kHexX[1] == 49 && kHexX[2] == 30 &&
           kHexX[3] == 45 && kHexX[4] == 60);
    assert(kHexY[0] == 108 && kHexY[1] == 108 && kHexY[2] == 122 &&
           kHexY[3] == 122 && kHexY[4] == 122);
    assert(kHexRadiusPx == 6.0f);
    assert(kLetterOffsetY == -2);
    assert(kRevealSlideXPx == 18.0f);
    assert(kRevealSlideYPx == 14.0f);
    assert(kClockBlinkHalfMs == 500);
    assert(kProxEnterMm == 300);
    assert(kProxExitMm == 320);
    assert(kLetters[0] == 'I' && kLetters[1] == 'T' && kLetters[2] == 'A' &&
           kLetters[3] == 'E' && kLetters[4] == 'C');

    // JSON fixture for the Design Lab comparison.
    std::printf("{\"geometry\":{\"x\":[");
    for (int i = 0; i < kHexCount; ++i) {
        if (i) std::printf(",");
        std::printf("%d", kHexX[i]);
    }
    std::printf("],\"y\":[");
    for (int i = 0; i < kHexCount; ++i) {
        if (i) std::printf(",");
        std::printf("%d", kHexY[i]);
    }
    std::printf("],\"radius\":");
    print3(kHexRadiusPx);
    std::printf(",\"letterOffsetY\":%d,\"revealStart\":", kLetterOffsetY);
    print3(kRevealStart);
    std::printf(",\"revealStep\":");
    print3(kRevealStep);
    std::printf(",\"revealSpan\":");
    print3(kRevealSpan);
    std::printf(",\"slideX\":");
    print3(kRevealSlideXPx);
    std::printf(",\"slideY\":");
    print3(kRevealSlideYPx);
    std::printf(",\"blinkMs\":%u,\"proxEnter\":%d,\"proxExit\":%d},\"letters\":[",
                static_cast<unsigned>(kClockBlinkHalfMs), kProxEnterMm, kProxExitMm);
    for (int i = 0; i < kHexCount; ++i) {
        if (i) std::printf(",");
        std::printf("\"%c\"", kLetters[i]);
    }
    std::printf("],\"toneColors\":[%u,%u,%u,%u,%u],\"table\":[",
                static_cast<unsigned>(kToneRgb[0]), static_cast<unsigned>(kToneRgb[1]),
                static_cast<unsigned>(kToneRgb[2]), static_cast<unsigned>(kToneRgb[3]),
                static_cast<unsigned>(kToneRgb[4]));
    for (int i = 0; i < 4; ++i) {
        if (i) std::printf(",");
        std::printf("{\"inputs\":{\"imu\":%s,\"tof\":%s,\"prox\":%s,"
                    "\"clients\":%u,\"eyes\":%s,\"clock\":%s},\"states\":[",
                    cases[i].imu ? "true" : "false",
                    cases[i].tof ? "true" : "false",
                    cases[i].prox ? "true" : "false",
                    cases[i].clients,
                    cases[i].eyes ? "true" : "false",
                    cases[i].clock ? "true" : "false");
        for (int ch = 0; ch < 5; ++ch) {
            if (ch) std::printf(",");
            std::printf("\"%s\"", state_name(case_states[i][ch]));
        }
        std::printf("],\"tones\":[");
        for (int ch = 0; ch < 5; ++ch) {
            if (ch) std::printf(",");
            std::printf("\"%s\"", tone_name(case_tones[i][ch]));
        }
        std::printf("]}");
    }
    std::printf("],\"clockVisible\":[%s,%s],\"reveal\":[",
                clock_visible(12000) ? "true" : "false",
                clock_visible(12500) ? "true" : "false");
    print3(reveal(0, 0.54f));
    std::printf(",");
    print3(reveal(0, 0.62f));
    std::printf(",");
    print3(reveal(0, 0.90f));
    std::printf("]}\n");

    std::puts("status: I/T/A/E/C classifications, tones, blink and reveal OK");
    return 0;
}
