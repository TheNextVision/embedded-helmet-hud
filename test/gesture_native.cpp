/**
 * WP13: pins the opt-in nod/shake/tilt-hold detector to synthetic traces.
 * The JSON block at the end is compared with __labGestureFixture in
 * labparity.test.mjs, so the firmware and the Design Lab cannot drift.
 *
 * Each assertion fails when the behaviour it pins is removed: no nod/shake
 * completion, a single fast turn accepted, slow look-around or walking noise
 * accepted, tilt firing without the full hold, a missing cooldown, a duplicate
 * tilt while the head is still rolled, or any activity with gestures off.
 */
#include "hud/hud_alert.hpp"
#include "hud/hud_gesture.hpp"
#include "web/hud_gestures.hpp"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

using hud_gesture::Action;
using hud_gesture::State;
using hud_gesture::Output;

struct Sample {
    float yaw;
    float pitch;
    float roll;
    int count;
};

struct TraceResult {
    std::vector<Action> actions;
    bool has_partial;
    Action partial_visual;
    int partial_percent;
    bool has_ring;
    int ring_percent;
};

TraceResult run(const std::vector<Sample> &seq, bool enabled = true)
{
    State s;
    hud_gesture::reset(s);
    TraceResult result{};
    result.has_partial = false;
    result.partial_visual = Action::None;
    result.partial_percent = 0;
    result.has_ring = false;
    result.ring_percent = 0;
    for (const Sample &sample : seq) {
        for (int i = 0; i < sample.count; ++i) {
            const Output out = hud_gesture::step(s, sample.yaw, sample.pitch,
                                                 sample.roll, 0.025f, enabled);
            if (out.action != Action::None) result.actions.push_back(out.action);
            if (!result.has_partial && out.visual != Action::None && out.ring < 0.0f) {
                result.has_partial = true;
                result.partial_visual = out.visual;
                result.partial_percent = static_cast<int>(std::lround(out.progress * 100.0f));
            }
            if (!result.has_ring && out.ring > 0.0f) {
                result.has_ring = true;
                result.ring_percent = static_cast<int>(std::lround(out.ring * 100.0f));
            }
        }
    }
    return result;
}

int count_action(const TraceResult &r, Action a)
{
    int n = 0;
    for (Action action : r.actions) if (action == a) ++n;
    return n;
}

void print_actions(const TraceResult &r)
{
    std::printf("[");
    for (size_t i = 0; i < r.actions.size(); ++i) {
        if (i) std::printf(",");
        std::printf("\"%s\"", hud_gesture::action_name(r.actions[i]));
    }
    std::printf("]");
}

void print_trace(const char *name, const TraceResult &r)
{
    std::printf("\"%s\":{\"actions\":", name);
    print_actions(r);
    std::printf(",\"partial\":");
    if (r.has_partial) {
        std::printf("{\"visual\":\"%s\",\"progress\":%.2f}",
                    hud_gesture::action_name(r.partial_visual),
                    static_cast<double>(r.partial_percent) / 100.0);
    } else {
        std::printf("null");
    }
    std::printf(",\"ring\":");
    if (r.has_ring) {
        std::printf("%.2f", static_cast<double>(r.ring_percent) / 100.0);
    } else {
        std::printf("null");
    }
    std::printf("}");
}

void test_nod_and_shake()
{
    const TraceResult nod = run({{0, 0, 0, 4}, {0, 70, 0, 4}, {0, -70, 0, 4}, {0, 0, 0, 10}});
    assert(nod.actions.size() == 1);
    assert(nod.actions[0] == Action::Nod);
    assert(nod.has_ring);

    const TraceResult nod_reverse = run({{0, 0, 0, 4}, {0, -70, 0, 4}, {0, 70, 0, 4}, {0, 0, 0, 10}});
    assert(nod_reverse.actions.size() == 1 && nod_reverse.actions[0] == Action::Nod);

    const TraceResult shake = run({{0, 0, 0, 4}, {70, 0, 0, 4}, {-70, 0, 0, 4}, {0, 0, 0, 10}});
    assert(shake.actions.size() == 1);
    assert(shake.actions[0] == Action::Shake);
}

void test_rejections()
{
    // A slow look-around never reaches the rate window.
    assert(run({{30, 0, 0, 60}, {0, 0, 0, 10}}).actions.empty());
    // Walking-like alternating rates stay below the ±60 °/s crossings.
    assert(run({{25, 0, 0, 10}, {-28, 0, 0, 10}, {30, 0, 0, 10}, {-34, 0, 0, 10},
                {40, 0, 0, 10}, {-42, 0, 0, 10}, {18, 22, 0, 10}, {-20, -24, 0, 10}})
               .actions.empty());
    // One fast turn is only one sign; it is not a shake (nor a nod).
    assert(run({{0, 0, 0, 4}, {80, 0, 0, 8}, {0, 0, 0, 10}}).actions.empty());
    // A nod while the yaw gate is open is rejected, and so is a shake while
    // the pitch gate is open.
    assert(run({{45, 70, 0, 4}, {45, -70, 0, 4}, {0, 0, 0, 10}}).actions.empty());
    assert(run({{70, 45, 0, 4}, {-70, 45, 0, 4}, {0, 0, 0, 10}}).actions.empty());
}

void test_tilt_hold()
{
    const TraceResult tilt = run({{0, 0, 0, 4}, {0, 0, 30, 50}, {0, 0, 0, 10}});
    assert(tilt.actions.size() == 1);
    assert(tilt.actions[0] == Action::TiltRight);
    const TraceResult tiltLeft = run({{0, 0, 0, 4}, {0, 0, -30, 50}, {0, 0, 0, 10}});
    assert(tiltLeft.actions.size() == 1);
    assert(tiltLeft.actions[0] == Action::TiltLeft);

    // Short roll and a rolled head while still moving are not a hold.
    assert(run({{0, 0, 0, 4}, {0, 0, 30, 20}, {0, 0, 0, 10}}).actions.empty());
    assert(run({{0, 0, 0, 4}, {0, 0, 30, 40}, {30, 0, 30, 10}, {0, 0, 0, 10}}).actions.empty());

    // After a completed hold the same roll stays latched until the head
    // returns below 20 degrees, so it cannot fire twice while held.
    const TraceResult repeat = run({{0, 0, 0, 4}, {0, 0, 30, 50}, {0, 0, 30, 80}});
    assert(count_action(repeat, Action::TiltRight) == 1);

    // Release and hold again after the cooldown is a legitimate second request.
    const TraceResult second = run({{0, 0, 0, 4}, {0, 0, 30, 50}, {0, 0, 0, 30},
                                    {0, 0, 30, 80}});
    assert(count_action(second, Action::TiltRight) == 2);
}

void test_cooldown_and_off()
{
    const TraceResult cooldown = run({{0, 0, 0, 4}, {0, 70, 0, 4}, {0, -70, 0, 4},
                                      {0, 0, 0, 12}, {0, 70, 0, 4}, {0, -70, 0, 4},
                                      {0, 0, 0, 36}, {0, 70, 0, 4}, {0, -70, 0, 4},
                                      {0, 0, 0, 10}});
    assert(count_action(cooldown, Action::Nod) == 2);
    assert(cooldown.actions.size() == 2);
    // The second nod inside the 1.5 s cooldown must not fire at all.
    const TraceResult blocked = run({{0, 0, 0, 4}, {0, 70, 0, 4}, {0, -70, 0, 4},
                                      {0, 0, 0, 12}, {0, 70, 0, 4}, {0, -70, 0, 4},
                                      {0, 0, 0, 10}});
    assert(blocked.actions.size() == 1);

    const TraceResult off = run({{0, 0, 0, 4}, {0, 70, 0, 4}, {0, -70, 0, 4},
                                 {0, 0, 0, 10}}, false);
    assert(off.actions.empty());
    assert(!off.has_partial);
    assert(!off.has_ring);

    // Re-enabling starts a clean clock and the same trace fires exactly once.
    State s;
    hud_gesture::reset(s);
    for (int i = 0; i < 4; ++i) hud_gesture::step(s, 0, 0, 0, 0.025f, false);
    int actions = 0;
    for (int i = 0; i < 4; ++i) actions += (hud_gesture::step(s, 0, 70, 0, 0.025f, true).action == Action::Nod);
    for (int i = 0; i < 4; ++i) actions += (hud_gesture::step(s, 0, -70, 0, 0.025f, true).action == Action::Nod);
    assert(actions == 1);
}

void test_partial_arc_and_alert_dismiss()
{
    State s;
    hud_gesture::reset(s);
    for (int i = 0; i < 4; ++i) hud_gesture::step(s, 0, 0, 0, 0.025f, true);
    for (int i = 0; i < 7; ++i) hud_gesture::step(s, 0, 70, 0, 0.025f, true);
    const Output partial = hud_gesture::step(s, 0, 70, 0, 0.025f, true);
    assert(partial.action == Action::None);
    assert(partial.visual == Action::Nod);
    assert(partial.progress > 0.0f && partial.progress < 1.0f);
    assert(partial.ring < 0.0f);

    hud_alert::Stack stack;
    hud_alert::reset(stack);
    hud_alert::push(stack, "INFO", hud_ui::AlertLevel::Info, 1000);
    assert(hud_alert::dismiss(stack) == 1);
    assert(hud_alert::count(stack) == 0);

    hud_alert::push(stack, "WARN-A", hud_ui::AlertLevel::Warning, 1000);
    hud_alert::push(stack, "WARN-B", hud_ui::AlertLevel::Warning, 1001);
    assert(hud_alert::dismiss(stack) == 1);
    assert(hud_alert::count(stack) == 1);
    assert(std::strcmp(hud_alert::top(stack)->text, "WARN-A") == 0);
}

struct FakePrefs {
    uint8_t stored;
    uint8_t getUChar(const char *, uint8_t fallback) const { (void)fallback; return stored; }
    void putUChar(const char *, uint8_t v) { stored = v; }
};

void test_gesture_setting()
{
    hud_ui::HudSettings cfg{};
    assert(!cfg.gestures); // default off
    bool enabled = true;
    assert(!hud_gestures::decode(2, enabled));
    assert(hud_gestures::decode(1, enabled) && enabled);
    FakePrefs prefs{2};
    cfg.gestures = true;
    hud_gestures::load(prefs, cfg);
    assert(!cfg.gestures); // invalid NVS value falls back to off
    prefs.stored = 1;
    hud_gestures::load(prefs, cfg);
    assert(cfg.gestures);
    hud_gestures::save(prefs, cfg);
    assert(prefs.stored == 1);
    cfg.gestures = false;
    hud_gestures::save(prefs, cfg);
    assert(prefs.stored == 0);
    char json[32];
    hud_gestures::json_field(json, sizeof(json), true);
    assert(std::strcmp(json, ",\"gestures\":true") == 0);
    assert(std::strcmp(hud_gestures::kNvsKey, "hudges") == 0);
}

void print_fixture()
{
    const TraceResult nod = run({{0, 0, 0, 4}, {0, 70, 0, 4}, {0, -70, 0, 4}, {0, 0, 0, 10}});
    const TraceResult shake = run({{0, 0, 0, 4}, {70, 0, 0, 4}, {-70, 0, 0, 4}, {0, 0, 0, 10}});
    const TraceResult tilt = run({{0, 0, 0, 4}, {0, 0, 30, 50}, {0, 0, 0, 10}});
    const TraceResult slow = run({{30, 0, 0, 60}, {0, 0, 0, 10}});
    const TraceResult noise = run({{25, 0, 0, 10}, {-28, 0, 0, 10}, {30, 0, 0, 10},
                                   {-34, 0, 0, 10}, {40, 0, 0, 10}, {-42, 0, 0, 10},
                                   {18, 22, 0, 10}, {-20, -24, 0, 10}});
    const TraceResult turn = run({{0, 0, 0, 4}, {80, 0, 0, 8}, {0, 0, 0, 10}});
    const TraceResult cooldown = run({{0, 0, 0, 4}, {0, 70, 0, 4}, {0, -70, 0, 4},
                                      {0, 0, 0, 12}, {0, 70, 0, 4}, {0, -70, 0, 4},
                                      {0, 0, 0, 36}, {0, 70, 0, 4}, {0, -70, 0, 4},
                                      {0, 0, 0, 10}});
    const TraceResult blocked = run({{0, 0, 0, 4}, {0, 70, 0, 4}, {0, -70, 0, 4},
                                      {0, 0, 0, 12}, {0, 70, 0, 4}, {0, -70, 0, 4},
                                      {0, 0, 0, 10}});
    const TraceResult off = run({{0, 0, 0, 4}, {0, 70, 0, 4}, {0, -70, 0, 4},
                                 {0, 0, 0, 10}}, false);

    std::printf("{\"constants\":{\"nodRate\":60,\"yawLimit\":40,\"crossWindow\":0.90,"
                "\"release\":55,\"tiltDeg\":25,\"tiltRelease\":20,\"tiltHold\":1.20,"
                "\"tiltRate\":20,\"cooldown\":1.50,\"ringMs\":150,\"arcR\":26,\"ringR\":34},");
    std::printf("\"labels\":{\"nod\":\"ACK\",\"shake\":\"DISMISS\",\"tiltRight\":\"MODE >\","
                "\"tiltLeft\":\"< MODE\"},");
    std::printf("\"colors\":{\"nod\":%u,\"shake\":%u,\"tilt\":%u},",
                static_cast<unsigned>(hud_gesture::kNodRgb),
                static_cast<unsigned>(hud_gesture::kShakeRgb),
                static_cast<unsigned>(hud_gesture::kTiltRgb));
    std::printf("\"defaultOff\":true,\"traces\":{");
    print_trace("nod", nod); std::printf(",");
    print_trace("shake", shake); std::printf(",");
    print_trace("tilt", tilt); std::printf(",");
    print_trace("slow", slow); std::printf(",");
    print_trace("noise", noise); std::printf(",");
    print_trace("turn", turn); std::printf(",");
    print_trace("cooldown", cooldown); std::printf(",");
    print_trace("blocked", blocked); std::printf(",");
    print_trace("off", off);
    std::printf("}}\n");
}

} // namespace

int main()
{
    test_nod_and_shake();
    test_rejections();
    test_tilt_hold();
    test_cooldown_and_off();
    test_partial_arc_and_alert_dismiss();
    test_gesture_setting();
    print_fixture();
    std::printf("gesture tests passed\n");
    return 0;
}
