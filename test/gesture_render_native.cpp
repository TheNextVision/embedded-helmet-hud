/**
 * WP13 render pin: the real HUD path must show a cyan nod arc, the 150 ms
 * completion ring, and no pixels at all with gestures off.
 *
 * The tests compare the full frame against the same trace with gestures off, so
 * an overlay that is not drawn changes the diff to zero and fails. No golden
 * capture runs with a clean canvas.
 */
#include "hud/hud_canvas.hpp"
#include "hud/hud_gesture.hpp"
#include "hud/hud_ui.hpp"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

constexpr uint32_t kBase = 9000;
constexpr int kW = 240;
constexpr int kH = 135;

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

hud_ui::HudInput input(uint32_t now, float yaw = 0.0f, float pitch = 0.0f,
                       float roll = 0.0f)
{
    hud_ui::HudInput in{};
    in.now_ms = now;
    in.distance_mm = 1200;
    in.distance_in_range = true;
    in.yaw_dps = yaw;
    in.pitch_dps = pitch;
    in.roll_deg = roll;
    in.heading_deg = 42.0f;
    in.pitch_deg = 4.0f;
    in.roll_deg = roll;
    in.g_force = 1.4f;
    in.temp_c = 37.5f;
    in.imu_available = true;
    in.fps = 40;
    in.wifi_clients = 0;
    return in;
}

void settle(bool gestures)
{
    hud_ui::init();
    hud_ui::HudSettings cfg = hud_ui::settings();
    cfg.mode = hud_ui::HudMode::Mark46;
    cfg.gestures = gestures;
    cfg.aa_lines = true;
    hud_ui::set_settings(cfg);
    uint32_t now = 1000;
    for (int i = 0; i < 160; ++i) {
        hud_ui::update(input(now));
        now += 25;
    }
    hud_ui::update(input(kBase));
}

void feed(uint32_t &now, int frames, float yaw, float pitch, float roll)
{
    for (int i = 0; i < frames; ++i) {
        now += 25;
        hud_ui::update(input(now, yaw, pitch, roll));
    }
}

int diff_pixels(const uint16_t *a, const uint16_t *b, int x0, int x1, int y0, int y1)
{
    int n = 0;
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            if (a[y * kW + x] != b[y * kW + x]) ++n;
        }
    }
    return n;
}

bool has_color(const uint16_t *buf, int x0, int x1, int y0, int y1, uint16_t rgb)
{
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            if (buf[y * kW + x] == rgb) return true;
        }
    }
    return false;
}

uint16_t tone(uint32_t rgb)
{
    return lv_color_hex(rgb).full;
}

} // namespace

int main()
{
    // A nod acknowledges the visible warning; a shake dismisses a visible
    // timed Info. Both use the same trace that the detector test pins.
    settle(true);
    hud_ui::push_alert_level("GESTURE NOD", hud_ui::AlertLevel::Warning);
    uint32_t now = kBase;
    feed(now, 4, 0, 0, 0);
    feed(now, 4, 0, 70, 0);
    feed(now, 4, 0, -70, 0);
    assert(hud_ui::alert_level() == -1);

    settle(true);
    hud_ui::push_alert("GESTURE SHAKE");
    now = kBase;
    feed(now, 4, 0, 0, 0);
    feed(now, 4, 70, 0, 0);
    feed(now, 4, -70, 0, 0);
    assert(hud_ui::alert_level() == -1);

    // Tilt leaves one mode request, and only one.
    settle(true);
    now = kBase;
    feed(now, 4, 0, 0, 0);
    feed(now, 50, 0, 0, 30);
    int8_t dir = 0;
    assert(hud_ui::take_gesture_mode_request(dir));
    assert(dir == 1);
    assert(!hud_ui::take_gesture_mode_request(dir));

    settle(true);
    now = kBase;
    feed(now, 4, 0, 0, 0);
    feed(now, 50, 0, 0, -30);
    assert(hud_ui::take_gesture_mode_request(dir));
    assert(dir == -1);

    // Off is inert: a complete nod trace must not ack the warning and must not
    // draw the gesture overlay. The same trace with gestures off twice is
    // byte-identical, and the on/off idle frames are byte-identical too.
    settle(false);
    hud_ui::push_alert_level("GESTURE OFF", hud_ui::AlertLevel::Warning);
    now = kBase;
    feed(now, 4, 0, 0, 0);
    feed(now, 4, 0, 70, 0);
    feed(now, 4, 0, -70, 0);
    assert(hud_ui::alert_level() == 2);
    const uint32_t off_hash = fnv1a(lv_stub_buffer());

    settle(false);
    hud_ui::push_alert_level("GESTURE OFF", hud_ui::AlertLevel::Warning);
    now = kBase;
    feed(now, 4, 0, 0, 0);
    feed(now, 4, 0, 70, 0);
    feed(now, 4, 0, -70, 0);
    assert(fnv1a(lv_stub_buffer()) == off_hash);

    settle(true);
    now = kBase;
    feed(now, 4, 0, 0, 0);
    const uint32_t idle_on = fnv1a(lv_stub_buffer());
    settle(false);
    now = kBase;
    feed(now, 4, 0, 0, 0);
    assert(fnv1a(lv_stub_buffer()) == idle_on);

    // Partial nod: the cyan ACK arc appears, and removing it changes the diff.
    settle(true);
    now = kBase;
    feed(now, 4, 0, 0, 0);
    feed(now, 7, 0, 70, 0);
    static uint16_t partial_on[kW * kH];
    std::memcpy(partial_on, lv_stub_buffer(), sizeof(partial_on));
    // y >= 40 excludes the ACK label; the only clean cyan here is the arc.
    assert(has_color(partial_on, 90, 150, 40, 98, tone(hud_gesture::kNodRgb)));

    // Build a reference frame with the same partial inputs and gestures off.
    settle(false);
    now = kBase;
    feed(now, 4, 0, 0, 0);
    feed(now, 7, 0, 70, 0);
    static uint16_t partial_off[kW * kH];
    std::memcpy(partial_off, lv_stub_buffer(), sizeof(partial_off));
    assert(diff_pixels(partial_on, partial_off, 90, 150, 40, 98) > 0);
    // At p = 1/6 the arc stops 60° clockwise of the top; a static full arc
    // would show pixels on the left half too, so that region must stay clean.
    assert(diff_pixels(partial_on, partial_off, 90, 114, 58, 76) == 0);

    // Completion ring: after the nod action, the next frame expands past r=26.
    settle(true);
    now = kBase;
    feed(now, 4, 0, 0, 0);
    feed(now, 4, 0, 70, 0);
    feed(now, 1, 0, -70, 0);
    feed(now, 1, 0, 0, 0);
    static uint16_t ring_on[kW * kH];
    std::memcpy(ring_on, lv_stub_buffer(), sizeof(ring_on));
    settle(false);
    now = kBase;
    feed(now, 4, 0, 0, 0);
    feed(now, 4, 0, 70, 0);
    feed(now, 1, 0, -70, 0);
    feed(now, 1, 0, 0, 0);
    static uint16_t ring_off[kW * kH];
    std::memcpy(ring_off, lv_stub_buffer(), sizeof(ring_off));
    // y >= 40 excludes the ACK label row, so only the ring can satisfy this.
    assert(diff_pixels(ring_on, ring_off, 82, 158, 40, 104) > 0);
    // The ring has already expanded beyond r = 26, so a static r = 26 ring
    // cannot put a pixel at the top of the annulus (120, 40).
    assert(diff_pixels(ring_on, ring_off, 116, 124, 39, 40) > 0);

    // The 150 ms ring is gone after eight frames; with no alert and no partial
    // gesture the frame is then identical to gestures off.
    settle(true);
    now = kBase;
    feed(now, 4, 0, 0, 0);
    feed(now, 4, 0, 70, 0);
    feed(now, 4, 0, -70, 0);
    feed(now, 8, 0, 0, 0);
    const uint32_t ring_done_on = fnv1a(lv_stub_buffer());
    settle(false);
    now = kBase;
    feed(now, 4, 0, 0, 0);
    feed(now, 4, 0, 70, 0);
    feed(now, 4, 0, -70, 0);
    feed(now, 8, 0, 0, 0);
    assert(fnv1a(lv_stub_buffer()) == ring_done_on);

    // Busy states (OTA, open faceplate, boot) suppress gesture detection and mode requests.
    settle(true);
    hud_ui::push_alert_level("BUSY GUARD", hud_ui::AlertLevel::Warning);
    now = kBase;
    for (int i = 0; i < 4; ++i) { now += 25; hud_ui::HudInput x = input(now); x.ota_busy = true; hud_ui::update(x); }
    for (int i = 0; i < 4; ++i) { now += 25; hud_ui::HudInput x = input(now, 0, 70, 0); x.ota_busy = true; hud_ui::update(x); }
    for (int i = 0; i < 4; ++i) { now += 25; hud_ui::HudInput x = input(now, 0, -70, 0); x.ota_busy = true; hud_ui::update(x); }
    assert(hud_ui::alert_level() == 2); // OTA blocks nod ack

    settle(true);
    now = kBase;
    for (int i = 0; i < 54; ++i) {
        now += 25;
        hud_ui::HudInput x = input(now, 0, 0, 30);
        x.manual_open = true;
        hud_ui::update(x);
    }
    assert(!hud_ui::take_gesture_mode_request(dir)); // open faceplate blocks tilt mode step

    settle(true);
    now = kBase;
    hud_ui::trigger_boot();
    for (int i = 0; i < 54; ++i) {
        now += 25;
        hud_ui::update(input(now, 0, 0, 30));
    }
    assert(!hud_ui::take_gesture_mode_request(dir)); // boot cascade blocks tilt mode step

    std::printf("gesture render tests passed\n");
    return 0;
}
