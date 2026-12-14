/**
 * WP14 host tests: pure frame-time window, Suit Core reflow geometry and
 * render-level sparkline pixels. The native path uses the real hud_ui::update
 * renderer and the same lvgl stub as the golden baseline.
 */
#include "hud/hud_canvas.hpp"
#include "hud/hud_telemetry.hpp"
#include "hud/hud_types.hpp"
#include "hud/hud_ui.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

constexpr int kW = 240;
constexpr int kH = 135;

void check(bool ok, const char *what)
{
    if (!ok) {
        std::fprintf(stderr, "WP14 test FAIL: %s\n", what);
        std::exit(1);
    }
}

uint32_t fnv1a(const lv_color_t *buf)
{
    uint32_t h = 2166136261u;
    const uint8_t *bytes = reinterpret_cast<const uint8_t *>(buf);
    for (int i = 0; i < kW * kH * static_cast<int>(sizeof(lv_color_t)); ++i) {
        h ^= bytes[i];
        h *= 16777619u;
    }
    return h;
}

hud_ui::HudInput input(uint32_t now, uint16_t frame_ms, bool frame_valid)
{
    hud_ui::HudInput in{};
    in.now_ms = now;
    in.yaw_dps = 20.0f;
    in.pitch_dps = 10.0f;
    in.roll_deg = -3.0f;
    in.pitch_deg = 4.0f;
    in.heading_deg = 42.0f;
    in.g_force = 1.4f;
    in.temp_c = 37.5f;
    in.imu_available = true;
    in.fps = 40;
    in.free_heap_kb = 184;
    in.free_heap_valid = true;
    in.frame_ms = frame_ms;
    in.frame_time_valid = frame_valid;
    in.wifi_tx_dbm = 20;
    in.wifi_tx_valid = true;
    in.wifi_clients = 0;
    return in;
}

int lit(int x0, int x1, int y0, int y1)
{
    const lv_color_t *buf = lv_stub_buffer();
    int n = 0;
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            if (buf[y * kW + x].full != 0) ++n;
        }
    }
    return n;
}

void set_suit_core()
{
    hud_ui::init();
    hud_ui::HudSettings s = hud_ui::settings();
    s.mode = hud_ui::HudMode::SuitCore3D;
    s.glow = true;
    hud_ui::set_settings(s);
}

void settle(uint32_t &now, uint16_t frame_ms, bool frame_valid)
{
    for (int i = 0; i < 120; ++i) {
        hud_ui::update(input(now, frame_ms, frame_valid));
        now += 25;
    }
}

uint32_t suit_hash(uint16_t heap_kb, bool heap_valid,
                   int8_t tx_dbm, bool tx_valid)
{
    set_suit_core();
    uint32_t now = 2000;
    for (int i = 0; i < 120; ++i) {
        hud_ui::HudInput in = input(now, 17, true);
        in.free_heap_kb = heap_kb;
        in.free_heap_valid = heap_valid;
        in.wifi_tx_dbm = tx_dbm;
        in.wifi_tx_valid = tx_valid;
        hud_ui::update(in);
        now += 25;
    }
    return fnv1a(lv_stub_buffer());
}

void test_window()
{
    hud_ui::FrameTimeWindow w;
    check(w.count == 0, "window starts empty");
    check(hud_ui::frame_spark_y(0, false) == -1, "absent sample has no pixel");

    w.push(17, true);
    check(w.count == 1 && w.sample(0) == 17 && w.sample_valid(0),
          "first valid sample is readable");
    w.reset();
    w.push(10, true);
    w.push(20, true);
    check(w.count == 2, "two samples are retained");
    check(w.sample(0) == 10 && w.sample(1) == 20,
          "ring advances instead of overwriting the newest slot");

    w.reset();
    w.push(0, false);
    w.push(12, true);
    check(w.count == 2 && !w.sample_valid(0) && w.sample_valid(1),
          "invalid samples stay absent and do not become zero");
    check(hud_ui::frame_spark_y(w.sample(0), w.sample_valid(0)) == -1,
          "absent sample is a gap");

    // Spike, top/bottom clamp and the 33 ms reference.
    check(hud_ui::frame_spark_y(40, true) == hud_ui::kSuitSparkY, "40 ms is the top");
    check(hud_ui::frame_spark_y(65535, true) == hud_ui::kSuitSparkY, "spike clamps to the top");
    check(hud_ui::frame_spark_y(0, true) == hud_ui::kSuitSparkY + hud_ui::kSuitSparkH - 1,
          "0 ms is the bottom");
    const int ref = hud_ui::frame_spark_y(hud_ui::kFrameSparkRefMs, true);
    check(ref == hud_ui::kSuitSparkY + 1, "33 ms reference sits below the 40 ms top");

    // Quiet steady frame: every sample maps to the same row.
    const int steady = hud_ui::frame_spark_y(17, true);
    for (uint16_t i = 0; i < hud_ui::kFrameSparkSamples; ++i) {
        w.push(17, true);
        check(hud_ui::frame_spark_y(w.sample(w.count - 1), true) == steady,
              "steady frame keeps one row");
    }
    check(w.count == hud_ui::kFrameSparkSamples, "window fills to 44 samples");

    // Wrap: the 45th push must drop the oldest sample, not freeze the window.
    w.push(39, true);
    check(w.count == hud_ui::kFrameSparkSamples, "window stays at 44");
    check(w.sample(0) == 17 && w.sample(w.count - 1) == 39,
          "wrap drops the oldest sample and keeps the newest");

    // Rounding and overflow of the measured microseconds.
    check(hud_ui::frame_time_ms_from_us(0) == 0, "0 us is 0 ms");
    check(hud_ui::frame_time_ms_from_us(999) == 1, "999 us rounds up");
    check(hud_ui::frame_time_ms_from_us(1000) == 1, "1000 us is 1 ms");
    check(hud_ui::frame_time_ms_from_us(0xFFFFFFFFu) == 65535, "long frame clamps");
}

void test_layout_and_render()
{
    // The plan scopes WP14 to the single 240 x 135 layout. Pin its reflow so a
    // moved line, a removed sparkline or a return to the old 10 px pitch fails.
    check(hud_ui::kSuitOscY + hud_ui::kSuitOscH == 68, "oscilloscope ends at y 68");
    check(hud_ui::kSuitSparkY > 68, "sparkline starts below the scope");
    check(hud_ui::kSuitSparkY + hud_ui::kSuitSparkH <= hud_ui::kSuitTextY,
          "sparkline ends above the text block");
    check(hud_ui::suit_text_y(0) == 76, "text block starts at y 76");
    check(hud_ui::suit_text_y(4) == 100, "last text row starts at y 100");
    check(hud_ui::suit_text_y(4) + 5 <= hud_ui::kSuitAlertY,
          "last text row ends above the alert box");

    // Invalid telemetry: one absent sample, only the reference line in the plot.
    set_suit_core();
    uint32_t now = 2000;
    hud_ui::update(input(now, 17, false));
    const int reference_only = lit(hud_ui::kSuitSparkX,
                                   hud_ui::kSuitSparkX + 86,
                                   hud_ui::kSuitSparkY,
                                   hud_ui::kSuitSparkY + hud_ui::kSuitSparkH - 1);

    // A full valid 17 ms window draws real data over the reference.
    set_suit_core();
    now = 2000;
    settle(now, 17, true);
    hud_ui::update(input(now, 17, true));
    const int with_data = lit(hud_ui::kSuitSparkX,
                              hud_ui::kSuitSparkX + 86,
                              hud_ui::kSuitSparkY,
                              hud_ui::kSuitSparkY + hud_ui::kSuitSparkH - 1);
    check(with_data > reference_only + 40,
          "44 measured samples draw a visible sparkline, not only the reference");

    // Every reflowed text row must actually contain glyph pixels. The old
    // 10 px block left row y 82 and y 100 empty.
    for (int line = 0; line < hud_ui::kSuitTextLines; ++line) {
        const int y = hud_ui::suit_text_y(line);
        check(lit(hud_ui::kSuitTextX, 236, y, y + 4) > 0,
              "reflowed telemetry text row is drawn");
    }
    check(lit(hud_ui::kSuitTextX, 236, hud_ui::kSuitAlertY, hud_ui::kSuitAlertY) == 0,
          "telemetry does not enter the alert band");

    // The sparkline is fed by the measurement, not frozen: all 40 ms samples
    // put the newest point on the top row, all 0 ms samples on the bottom row.
    set_suit_core();
    now = 2000;
    settle(now, 40, true);
    hud_ui::update(input(now, 40, true));
    const int top_x = hud_ui::kSuitSparkX +
        (hud_ui::kFrameSparkSamples - 1) * hud_ui::kSuitSparkStep;
    check(lv_stub_buffer()[hud_ui::kSuitSparkY * kW + top_x].full != 0,
          "40 ms sample lands on the top row");

    set_suit_core();
    now = 2000;
    settle(now, 0, true);
    hud_ui::update(input(now, 0, true));
    check(lv_stub_buffer()[(hud_ui::kSuitSparkY + hud_ui::kSuitSparkH - 1) * kW + top_x].full != 0,
          "0 ms sample lands on the bottom row");

    // Valid versus N/A telemetry must change the real frame (text + plot), and
    // a non-Suit-Core mode must ignore all WP14 fields.
    set_suit_core();
    now = 2000;
    settle(now, 17, true);
    hud_ui::update(input(now, 17, true));
    const uint32_t valid_hash = fnv1a(lv_stub_buffer());
    set_suit_core();
    now = 2000;
    settle(now, 17, false);
    hud_ui::update(input(now, 17, false));
    check(fnv1a(lv_stub_buffer()) != valid_hash, "N/A telemetry changes the frame");

    // Changing the measured heap and TX values must change the real pixels.
    // A renderer that hardcodes 184 KB or 20 dBm cannot pass this.
    check(suit_hash(184, true, 20, true) != suit_hash(123, true, 20, true),
          "heap value reaches the Suit Core frame");
    check(suit_hash(184, true, 20, true) != suit_hash(184, true, -7, true),
          "Wi-Fi TX value reaches the Suit Core frame");
    check(suit_hash(184, true, 20, true) != suit_hash(184, false, 20, false),
          "heap/TX validity reaches the Suit Core frame");

    hud_ui::init();
    hud_ui::HudSettings mark46 = hud_ui::settings();
    mark46.mode = hud_ui::HudMode::Mark46;
    hud_ui::set_settings(mark46);
    now = 2000;
    for (int i = 0; i < 120; ++i) {
        hud_ui::HudInput plain = input(now, 17, true);
        plain.free_heap_valid = false;
        plain.free_heap_kb = 0;
        plain.frame_time_valid = false;
        plain.frame_ms = 0;
        plain.wifi_tx_valid = false;
        plain.wifi_tx_dbm = 0;
        hud_ui::update(plain);
        now += 25;
    }
    hud_ui::HudInput plain = input(now, 17, true);
    plain.free_heap_valid = false;
    plain.free_heap_kb = 0;
    plain.frame_time_valid = false;
    plain.frame_ms = 0;
    plain.wifi_tx_valid = false;
    plain.wifi_tx_dbm = 0;
    hud_ui::update(plain);
    const uint32_t plain_mark46 = fnv1a(lv_stub_buffer());
    hud_ui::update(input(now, 39, true));
    check(fnv1a(lv_stub_buffer()) == plain_mark46,
          "WP14 telemetry does not alter a mode that does not display it");
}

} // namespace

int main()
{
    test_window();
    test_layout_and_render();
    std::puts("telemetry window, reflow and sparkline render OK");
    return 0;
}
