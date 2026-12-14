/**
 * WP12: pins the alert queue, edge-triggered monitors, latch/ack rules,
 * Master Caution selection and the grow/type/border timing from known inputs.
 *
 * The JSON block at the end is compared with the Design Lab alert fixture in
 * labparity.test.mjs, so firmware and Lab cannot drift on capacity, headers,
 * colours or timing. The render-level checks live in alert_render_native.cpp.
 */
#include "hud/hud_alert.hpp"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace {

using hud_alert::Stack;
using hud_ui::AlertLevel;
using hud_ui::HudInput;

void clear_both(Stack &s, hud_alert::MonitorState &m)
{
    hud_alert::reset(s);
    hud_alert::reset_monitors(m);
}

HudInput base_input()
{
    HudInput in{};
    in.imu_available = true;
    in.temp_c = 40.0f;
    in.fps = 40;
    in.free_psram_kb = 0;
    in.wifi_clients = 0;
    return in;
}

bool has_text(const Stack &s, const char *text)
{
    for (int i = 0; i < s.count; ++i) {
        if (std::strcmp(s.items[i].text, text) == 0) return true;
    }
    return false;
}

void test_capacity_and_priority()
{
    Stack s;
    hud_alert::MonitorState m;
    clear_both(s, m);
    for (const char *text : {"A", "B", "C", "D"}) {
        assert(hud_alert::push(s, text, AlertLevel::Info, 1000));
    }
    assert(hud_alert::count(s) == 4);
    assert(has_text(s, "A"));
    assert(hud_alert::push(s, "E", AlertLevel::Info, 1001));
    assert(hud_alert::count(s) == 4);
    assert(!has_text(s, "A"));
    assert(has_text(s, "B") && has_text(s, "C") && has_text(s, "D") && has_text(s, "E"));

    // Four warnings fill the queue; a new Info cannot evict one, a new Warning
    // replaces the oldest warning instead of growing the queue.
    clear_both(s, m);
    for (const char *text : {"W1", "W2", "W3", "W4"}) {
        assert(hud_alert::push(s, text, AlertLevel::Warning, 2000));
    }
    assert(hud_alert::count(s) == 4);
    assert(!hud_alert::push(s, "LOW", AlertLevel::Info, 2001));
    assert(hud_alert::count(s) == 4);

    // A latched Warning is never evicted by another warning while all four
    // slots are latched; the new one is refused until an ack frees a slot.
    assert(!hud_alert::push(s, "W5", AlertLevel::Warning, 2002));
    assert(hud_alert::count(s) == 4);
    assert(has_text(s, "W1") && has_text(s, "W2") && has_text(s, "W3") && has_text(s, "W4"));
    assert(!has_text(s, "W5"));
    assert(hud_alert::master_level(s) == 2);

    // A new Warning may replace a non-latched Info/Caution entry.
    clear_both(s, m);
    assert(hud_alert::push(s, "W1", AlertLevel::Warning, 2100));
    assert(hud_alert::push(s, "W2", AlertLevel::Warning, 2101));
    assert(hud_alert::push(s, "W3", AlertLevel::Warning, 2102));
    assert(hud_alert::push(s, "INFO", AlertLevel::Info, 2103));
    assert(hud_alert::push(s, "W4", AlertLevel::Warning, 2104));
    assert(hud_alert::count(s) == 4);
    assert(!has_text(s, "INFO"));
    assert(has_text(s, "W1") && has_text(s, "W2") && has_text(s, "W3") && has_text(s, "W4"));
}

void test_expiry_and_ack()
{
    Stack s;
    hud_alert::MonitorState m;
    clear_both(s, m);

    assert(hud_alert::push(s, "INFO", AlertLevel::Info, 1000));
    assert(hud_alert::push(s, "CAUTION", AlertLevel::Caution, 1000));
    assert(hud_alert::push(s, "WARN-A", AlertLevel::Warning, 1000));
    assert(hud_alert::push(s, "WARN-B", AlertLevel::Warning, 1001));
    assert(hud_alert::master_level(s) == 2);

    // Ack removes only the visible warning, so the hidden +N warning stays
    // latched and the Master Caution remains Warning until it is acked too.
    assert(hud_alert::ack(s) == 1);
    assert(hud_alert::count(s) == 3);
    assert(has_text(s, "INFO") && has_text(s, "CAUTION"));
    assert(has_text(s, "WARN-A"));
    assert(!has_text(s, "WARN-B"));
    assert(hud_alert::master_level(s) == 2);
    assert(hud_alert::ack(s) == 1);
    assert(hud_alert::count(s) == 2);
    assert(hud_alert::master_level(s) == 1);
    assert(hud_alert::ack(s) == 0);
    assert(hud_alert::count(s) == 2);

    // Info/Caution expire at 4500 ms; a warning never expires by time.
    hud_alert::expire(s, 4499);
    assert(hud_alert::count(s) == 2);
    hud_alert::expire(s, 4500);
    assert(hud_alert::count(s) == 0);
    assert(hud_alert::master_level(s) == -1);
    assert(hud_alert::push(s, "LATCH", AlertLevel::Warning, 5000));
    hud_alert::expire(s, 900000);
    assert(hud_alert::count(s) == 1);
    assert(hud_alert::master_level(s) == 2);
}

void test_imu_monitor_is_edge_triggered()
{
    Stack s;
    hud_alert::MonitorState m;
    clear_both(s, m);
    HudInput in = base_input();

    // A first false sample is not a true -> false edge (no IMU at boot).
    in.imu_available = false;
    hud_alert::monitor(s, m, in, 1000);
    assert(hud_alert::count(s) == 0);

    in.imu_available = true;
    hud_alert::monitor(s, m, in, 1025);
    in.imu_available = false;
    hud_alert::monitor(s, m, in, 1050);
    assert(hud_alert::count(s) == 1);
    assert(hud_alert::master_level(s) == 2);
    assert(has_text(s, hud_alert::kTextImuLost));
    assert(s.items[0].latched);

    // Steady false frames must not respawn; an ack while still false clears the
    // warning and leaves it cleared until a real true -> false edge.
    for (uint32_t now = 1075; now <= 1250; now += 25) {
        hud_alert::monitor(s, m, in, now);
        assert(hud_alert::count(s) == 1);
    }
    hud_alert::ack(s);
    assert(hud_alert::count(s) == 0);
    for (uint32_t now = 1275; now <= 1450; now += 25) {
        hud_alert::monitor(s, m, in, now);
        assert(hud_alert::count(s) == 0);
    }

    in.imu_available = true;
    hud_alert::monitor(s, m, in, 1475);
    in.imu_available = false;
    hud_alert::monitor(s, m, in, 1500);
    assert(hud_alert::count(s) == 1);
    assert(has_text(s, hud_alert::kTextImuLost));
}

void test_temperature_hysteresis()
{
    Stack s;
    hud_alert::MonitorState m;
    clear_both(s, m);
    HudInput in = base_input();

    in.temp_c = 49.9f;
    hud_alert::monitor(s, m, in, 1000);
    assert(hud_alert::count(s) == 0);
    in.temp_c = 50.1f;
    hud_alert::monitor(s, m, in, 1025);
    assert(hud_alert::count(s) == 1);
    assert(has_text(s, hud_alert::kTextTempHigh));
    assert(hud_alert::master_level(s) == 1);

    // Steady above 50 and a step into the 47..50 dead band do not respawn.
    in.temp_c = 50.5f;
    hud_alert::monitor(s, m, in, 1050);
    in.temp_c = 49.0f;
    hud_alert::monitor(s, m, in, 1075);
    assert(hud_alert::count(s) == 1);

    in.temp_c = 46.9f;
    hud_alert::monitor(s, m, in, 1100);
    in.temp_c = 50.1f;
    hud_alert::monitor(s, m, in, 1125);
    assert(hud_alert::count(s) == 2);
}

void test_fps_hold_and_hysteresis()
{
    Stack s;
    hud_alert::MonitorState m;
    clear_both(s, m);
    HudInput in = base_input();

    in.fps = 19;
    hud_alert::monitor(s, m, in, 1000);
    hud_alert::monitor(s, m, in, 2999);
    assert(hud_alert::count(s) == 0);
    hud_alert::monitor(s, m, in, 3000);
    assert(hud_alert::count(s) == 1);
    assert(has_text(s, hud_alert::kTextLowFps));
    hud_alert::monitor(s, m, in, 5000);
    assert(hud_alert::count(s) == 1);

    // 24 fps is above the entry threshold but below the 25 fps re-arm value:
    // no new alert, and the continuous hold timer must start over.
    in.fps = 24;
    hud_alert::monitor(s, m, in, 5200);
    assert(hud_alert::count(s) == 1);
    in.fps = 25;
    hud_alert::monitor(s, m, in, 5225);
    in.fps = 19;
    hud_alert::monitor(s, m, in, 5300);
    hud_alert::monitor(s, m, in, 7300);
    assert(hud_alert::count(s) == 2);

    // Two short low spans separated by 24 fps do not add up to the 2 s hold.
    clear_both(s, m);
    in.fps = 19;
    hud_alert::monitor(s, m, in, 1000);
    hud_alert::monitor(s, m, in, 2000);
    in.fps = 24;
    hud_alert::monitor(s, m, in, 2100);
    in.fps = 19;
    hud_alert::monitor(s, m, in, 2200);
    hud_alert::monitor(s, m, in, 3100);
    assert(hud_alert::count(s) == 0);
    hud_alert::monitor(s, m, in, 4200);
    assert(hud_alert::count(s) == 1);
}

void test_psram_monitor()
{
    Stack s;
    hud_alert::MonitorState m;
    clear_both(s, m);
    HudInput in = base_input();

    in.free_psram_kb = 0;
    hud_alert::monitor(s, m, in, 1000);
    assert(hud_alert::count(s) == 0);
    in.free_psram_kb = 400;
    hud_alert::monitor(s, m, in, 1025);
    assert(hud_alert::count(s) == 1);
    assert(has_text(s, hud_alert::kTextPsramLow));
    in.free_psram_kb = 600;
    hud_alert::monitor(s, m, in, 1050);
    assert(hud_alert::count(s) == 1);
    in.free_psram_kb = 640;
    hud_alert::monitor(s, m, in, 1075);
    in.free_psram_kb = 300;
    hud_alert::monitor(s, m, in, 1100);
    assert(hud_alert::count(s) == 2);
}

void test_wifi_edges()
{
    Stack s;
    hud_alert::MonitorState m;
    clear_both(s, m);
    HudInput in = base_input();

    hud_alert::monitor(s, m, in, 1000);
    assert(hud_alert::count(s) == 0);
    in.wifi_clients = 1;
    hud_alert::monitor(s, m, in, 1025);
    assert(hud_alert::count(s) == 1);
    assert(has_text(s, hud_alert::kTextWifiJoined));
    hud_alert::monitor(s, m, in, 1050);
    assert(hud_alert::count(s) == 1);
    in.wifi_clients = 2; // a second client joins: this is a new edge
    hud_alert::monitor(s, m, in, 1075);
    assert(hud_alert::count(s) == 2);
    assert(has_text(s, hud_alert::kTextWifiJoined));
    in.wifi_clients = 1; // one of two leaves: also an edge
    hud_alert::monitor(s, m, in, 1100);
    assert(hud_alert::count(s) == 3);
    assert(has_text(s, hud_alert::kTextWifiLeft));
    in.wifi_clients = 0;
    hud_alert::monitor(s, m, in, 1125);
    assert(hud_alert::count(s) == 4);
    assert(has_text(s, hud_alert::kTextWifiLeft));
}

void test_master_level_selection()
{
    Stack s;
    hud_alert::MonitorState m;
    clear_both(s, m);
    // Caution starts first and expires first; Info starts later and outlives it,
    // so the Master Caution can be observed stepping 2 -> 1 -> 0.
    assert(hud_alert::push(s, "CAUTION", AlertLevel::Caution, 1000));
    assert(hud_alert::push(s, "INFO", AlertLevel::Info, 1100));
    assert(hud_alert::push(s, "WARNING", AlertLevel::Warning, 1200));
    assert(hud_alert::master_level(s) == 2);
    assert(hud_alert::top(s) && std::strcmp(hud_alert::top(s)->text, "WARNING") == 0);
    hud_alert::ack(s);
    assert(hud_alert::master_level(s) == 1);
    assert(hud_alert::top(s) && std::strcmp(hud_alert::top(s)->text, "CAUTION") == 0);
    hud_alert::expire(s, 4500);
    assert(hud_alert::master_level(s) == 0);
    assert(hud_alert::top(s) && std::strcmp(hud_alert::top(s)->text, "INFO") == 0);
}

void test_geometry_and_border()
{
    assert(hud_alert::grow_width(1000, 1000) == 8);
    assert(hud_alert::grow_width(1000, 1060) == 197);
    assert(hud_alert::grow_width(1000, 1120) == 224);
    assert(hud_alert::typed_chars(1000, 1120, 6) == 0);
    assert(hud_alert::typed_chars(1000, 1138, 6) == 1);
    assert(hud_alert::typed_chars(1000, 1210, 6) == 5);
    assert(hud_alert::typed_chars(1000, 1228, 6) == 6);

    Stack s;
    hud_alert::MonitorState m;
    clear_both(s, m);
    assert(!hud_alert::warning_border(s, 1000));
    assert(hud_alert::push(s, "WARN", AlertLevel::Warning, 1000));
    assert(hud_alert::warning_border(s, 1000));
    assert(!hud_alert::warning_border(s, 1250));
    assert(hud_alert::warning_border(s, 1500));
    assert(!hud_alert::warning_border(s, 4000));
    assert(std::strcmp(hud_alert::header(AlertLevel::Info), "J.A.R.V.I.S. // MSG") == 0);
    assert(std::strcmp(hud_alert::header(AlertLevel::Caution), "CAUTION") == 0);
    assert(std::strcmp(hud_alert::header(AlertLevel::Warning), "WARNING") == 0);
}

void print_fixture()
{
    Stack cap;
    hud_alert::MonitorState m;
    clear_both(cap, m);
    for (const char *text : {"A", "B", "C", "D", "E"}) {
        hud_alert::push(cap, text, AlertLevel::Info, 1000);
    }

    Stack ack;
    clear_both(ack, m);
    hud_alert::push(ack, "INFO", AlertLevel::Info, 1000);
    hud_alert::push(ack, "CAUTION", AlertLevel::Caution, 1000);
    hud_alert::push(ack, "WARN-A", AlertLevel::Warning, 1000);
    hud_alert::push(ack, "WARN-B", AlertLevel::Warning, 1001);
    const int cleared = hud_alert::ack(ack);

    Stack border;
    clear_both(border, m);
    hud_alert::push(border, "WARN", AlertLevel::Warning, 1000);

    Stack expiry;
    clear_both(expiry, m);
    hud_alert::push(expiry, "INFO", AlertLevel::Info, 1000);
    hud_alert::expire(expiry, 4499);
    const int expiry_before = hud_alert::count(expiry);
    hud_alert::expire(expiry, 4500);
    const int expiry_after = hud_alert::count(expiry);

    std::printf("{\"geometry\":{\"boxY\":%d,\"boxH\":%d,\"startW\":%d,\"fullW\":%d,"
                "\"durationMs\":%u,\"growMs\":%u,\"typeMs\":%u,\"warningMs\":%u,"
                "\"borderHalfMs\":%u},"
                "\"headers\":{\"info\":\"%s\",\"caution\":\"%s\",\"warning\":\"%s\"},"
                "\"colors\":{\"info\":%u,\"caution\":%u,\"warning\":%u},"
                "\"timing\":{\"widths\":[%d,%d,%d],\"typed\":[%d,%d,%d,%d]},"
                "\"capacity\":{\"count\":%d,\"texts\":[\"%s\",\"%s\",\"%s\",\"%s\"],"
                "\"master\":\"%s\"},"
                "\"ack\":{\"cleared\":%d,\"count\":%d,"
                "\"texts\":[\"%s\",\"%s\",\"%s\"],\"master\":\"%s\"},"
                "\"expiry\":{\"before\":%d,\"after\":%d},"
                "\"border\":[%d,%d,%d,%d]}\n",
                hud_alert::kBoxY, hud_alert::kBoxH, hud_alert::kStartW,
                hud_alert::kFullW, static_cast<unsigned>(hud_alert::kDurationMs),
                static_cast<unsigned>(hud_alert::kGrowMs),
                static_cast<unsigned>(hud_alert::kTypeMs),
                static_cast<unsigned>(hud_alert::kWarningBorderMs),
                static_cast<unsigned>(hud_alert::kBorderHalfMs),
                hud_alert::header(AlertLevel::Info),
                hud_alert::header(AlertLevel::Caution),
                hud_alert::header(AlertLevel::Warning),
                static_cast<unsigned>(hud_alert::level_rgb(AlertLevel::Info)),
                static_cast<unsigned>(hud_alert::level_rgb(AlertLevel::Caution)),
                static_cast<unsigned>(hud_alert::level_rgb(AlertLevel::Warning)),
                hud_alert::grow_width(1000, 1000), hud_alert::grow_width(1000, 1060),
                hud_alert::grow_width(1000, 1120),
                hud_alert::typed_chars(1000, 1120, 6), hud_alert::typed_chars(1000, 1138, 6),
                hud_alert::typed_chars(1000, 1210, 6), hud_alert::typed_chars(1000, 1228, 6),
                hud_alert::count(cap), cap.items[0].text, cap.items[1].text,
                cap.items[2].text, cap.items[3].text,
                hud_alert::level_name(static_cast<AlertLevel>(hud_alert::master_level(cap))),
                cleared, hud_alert::count(ack), ack.items[0].text, ack.items[1].text,
                ack.items[2].text,
                hud_alert::level_name(static_cast<AlertLevel>(hud_alert::master_level(ack))),
                expiry_before, expiry_after,
                hud_alert::warning_border(border, 1000) ? 1 : 0,
                hud_alert::warning_border(border, 1250) ? 1 : 0,
                hud_alert::warning_border(border, 1500) ? 1 : 0,
                hud_alert::warning_border(border, 4000) ? 1 : 0);
}

} // namespace

int main()
{
    test_capacity_and_priority();
    test_expiry_and_ack();
    test_imu_monitor_is_edge_triggered();
    test_temperature_hysteresis();
    test_fps_hold_and_hysteresis();
    test_psram_monitor();
    test_wifi_edges();
    test_master_level_selection();
    test_geometry_and_border();
    print_fixture();
    std::printf("alert stack tests passed\n");
    return 0;
}
