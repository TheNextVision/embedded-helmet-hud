/**
 * WP17 host tests: profile resolution, Day LUT/backlight, Night cap, AutoClock
 * and the persisted setting. No S3 board is used.
 */
#include "hud/hud_canvas.hpp"
#include "hud/hud_profile.hpp"
#include "hud/hud_types.hpp"
#include "hud/hud_ui.hpp"
#include "web/hud_profile.hpp"

#include <lvgl.h>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

constexpr int kW = 240;
constexpr int kH = 135;

using hud_ui::LegibilityProfile;

void check(bool ok, const char *what)
{
    if (!ok) {
        std::fprintf(stderr, "WP17 test FAIL: %s\n", what);
        std::exit(1);
    }
}

uint32_t hash_all(const lv_color_t *buf)
{
    uint32_t h = 2166136261u;
    const uint8_t *bytes = reinterpret_cast<const uint8_t *>(buf);
    for (int i = 0; i < kW * kH * static_cast<int>(sizeof(lv_color_t)); ++i) {
        h ^= bytes[i];
        h *= 16777619u;
    }
    return h;
}

int dim_lit(const lv_color_t *buf)
{
    int dim = 0;
    for (int i = 0; i < kW * kH; ++i) {
        const uint16_t v = buf[i].full;
        if (!v) continue;
        const int r = ((v >> 11) & 31) * 255 / 31;
        const int g = ((v >> 5) & 63) * 255 / 63;
        const int b = (v & 31) * 255 / 31;
        if (r < 102 && g < 102 && b < 102) ++dim;
    }
    return dim;
}

hud_ui::HudInput input(uint32_t now_ms)
{
    hud_ui::HudInput in;
    in.now_ms = now_ms;
    in.distance_mm = 1200;
    in.distance_in_range = true;
    in.imu_available = true;
    in.fps = 40;
    in.free_heap_kb = 184;
    in.free_heap_valid = true;
    in.clock_valid = false;
    return in;
}

void settle(LegibilityProfile profile, uint32_t now = 12000)
{
    hud_ui::HudSettings s = hud_ui::settings();
    s.mode = hud_ui::HudMode::Mark46;
    s.profile = profile;
    s.battle_damage = false;
    hud_ui::set_settings(s);
    for (uint32_t t = 2000; t < now; t += 25) hud_ui::update(input(t));
    hud_ui::update(input(now));
}

struct FakePrefs {
    uint8_t value = 255;
    uint8_t written = 0;
    const char *last_key = nullptr;
    uint8_t getUChar(const char *key, uint8_t fallback)
    {
        last_key = key;
        return value == 255 ? fallback : value;
    }
    void putUChar(const char *key, uint8_t v) { last_key = key; written = v; }
};

void test_pure_rules()
{
    check(hud_ui::profile_valid(0), "Standard is valid");
    check(hud_ui::profile_valid(3), "AutoClock is valid");
    check(!hud_ui::profile_valid(4), "4 is invalid");

    LegibilityProfile resolved = hud_ui::resolve_profile(LegibilityProfile::AutoClock, false, 12);
    check(resolved == LegibilityProfile::Standard, "AutoClock without a clock is Standard");
    check(hud_ui::resolve_profile(LegibilityProfile::AutoClock, true, 7) ==
          LegibilityProfile::Standard, "07:00 is Standard");
    check(hud_ui::resolve_profile(LegibilityProfile::AutoClock, true, 8) ==
          LegibilityProfile::Day, "08:00 is Day");
    check(hud_ui::resolve_profile(LegibilityProfile::AutoClock, true, 17) ==
          LegibilityProfile::Day, "17:59 is Day");
    check(hud_ui::resolve_profile(LegibilityProfile::AutoClock, true, 18) ==
          LegibilityProfile::Standard, "18:00 is Standard");

    check(hud_ui::profile_aa_width(LegibilityProfile::Day) == 2, "Day width 2");
    check(hud_ui::profile_aa_width(LegibilityProfile::Night) == 1, "Night width 1");
    check(hud_ui::profile_halo_scale(LegibilityProfile::Night) == 0.6f, "Night halo 0.6");
    check(!hud_ui::profile_halos_enabled(LegibilityProfile::Day), "Day halos off");
    check(hud_ui::profile_halos_enabled(LegibilityProfile::Night), "Night halos on");

    check(hud_ui::day_lift_565(0) == 0, "black stays black");
    check(hud_ui::day_lift_565(0x7FFF) == 0x7FFF, "white stays white");
    const uint16_t dim = 0x0800; // r5 = 1
    const uint16_t lifted = hud_ui::day_lift_565(dim);
    const int lr = (lifted >> 11) & 31;
    check(lr >= 18, "dim red reaches at least 55 %");
    check(lifted != dim, "dim pixel changes");
    const uint16_t mid = 0x4208; // r5 = 8 (~26 %), g6 = 16, b5 = 8
    const uint16_t mid_lift = hud_ui::day_lift_565(mid);
    check(mid_lift != mid, "coloured mid pixel lifts");
    const uint16_t bright = 0x6800; // r5 = 13 (~42 %)
    check(hud_ui::day_lift_565(bright) == bright, "bright pixel is untouched");

    check(hud_ui::profile_backlight(100, LegibilityProfile::Day) == 230, "Day floor 230");
    check(hud_ui::profile_backlight(255, LegibilityProfile::Day) == 255, "Day no cap");
    check(hud_ui::profile_backlight(255, LegibilityProfile::Night) == 110, "Night cap 110");
    check(hud_ui::profile_backlight(25, LegibilityProfile::Night) == 25, "Night no floor");
    check(hud_ui::profile_backlight(100, LegibilityProfile::Standard) == 100, "Standard unchanged");
}

void test_setting()
{
    hud_ui::HudSettings cfg;
    FakePrefs absent;
    hud_profile::load(absent, cfg);
    check(cfg.profile == LegibilityProfile::Standard, "missing key defaults Standard");
    check(std::strcmp(absent.last_key, "hudprof") == 0, "load reads hudprof");

    FakePrefs auto_clock;
    auto_clock.value = 3;
    hud_profile::load(auto_clock, cfg);
    check(cfg.profile == LegibilityProfile::AutoClock, "hudprof=3 loads AutoClock");

    FakePrefs bad;
    bad.value = 9;
    hud_profile::load(bad, cfg);
    check(cfg.profile == LegibilityProfile::Standard, "invalid hudprof falls back");

    cfg.profile = LegibilityProfile::Night;
    FakePrefs saved;
    hud_profile::save(saved, cfg);
    check(saved.written == 2, "save writes hudprof=2");
    check(std::strcmp(saved.last_key, "hudprof") == 0, "save writes hudprof");

    char json[32];
    hud_profile::json_field(json, sizeof(json), LegibilityProfile::AutoClock);
    check(std::strcmp(json, ",\"profile\":3") == 0, "JSON profile field");
}

void test_backlight_from_input()
{
    hud_ui::HudSettings s = hud_ui::settings();
    s.mode = hud_ui::HudMode::Mark46;
    s.backlight = 100;
    s.profile = LegibilityProfile::Day;
    hud_ui::set_settings(s);
    hud_ui::update(input(2000));
    check(hud_ui::effective_backlight() == 230, "Day raises the live backlight to 230");

    s.profile = LegibilityProfile::Night;
    s.backlight = 255;
    hud_ui::set_settings(s);
    hud_ui::update(input(2025));
    check(hud_ui::effective_backlight() == 110, "Night caps the live backlight at 110");

    s.profile = LegibilityProfile::AutoClock;
    s.backlight = 100;
    hud_ui::set_settings(s);
    hud_ui::HudInput eight = input(2050);
    eight.clock_valid = true; eight.clock_hour = 8;
    hud_ui::update(eight);
    check(hud_ui::effective_backlight() == 230, "AutoClock 08:00 uses Day");
    hud_ui::HudInput evening = input(2075);
    evening.clock_valid = true; evening.clock_hour = 18;
    hud_ui::update(evening);
    check(hud_ui::effective_backlight() == 100, "AutoClock 18:00 is Standard");
    hud_ui::HudInput invalid = input(2100);
    invalid.clock_valid = false;
    hud_ui::update(invalid);
    check(hud_ui::effective_backlight() == 100, "AutoClock without clock is Standard");

    // The profile bounds are final values, not only the idle setting.
    hud_ui::init();
    s.profile = LegibilityProfile::Night;
    s.backlight = 255;
    hud_ui::set_settings(s);
    hud_ui::update(input(2000));
    hud_ui::trigger_boot();
    hud_ui::update(input(2342));
    check(hud_ui::effective_backlight() <= 110, "Night cap survives the boot boost");

    hud_ui::init();
    s.profile = LegibilityProfile::Day;
    s.backlight = 100;
    s.battle_damage = false;
    hud_ui::set_settings(s);
    hud_ui::update(input(2000));
    hud_ui::trigger_boot();
    hud_ui::update(input(2342));
    check(hud_ui::effective_backlight() >= 230, "Day floor survives the boot ramp");

    s.battle_damage = true;
    hud_ui::set_settings(s);
    hud_ui::update(input(5000));
    check(hud_ui::effective_backlight() >= 230, "Day floor survives battle damage");
}

void test_render_pass()
{
    settle(LegibilityProfile::Standard);
    const uint32_t standard_hash = hash_all(lv_stub_buffer());

    settle(LegibilityProfile::Day);
    const uint32_t day_hash = hash_all(lv_stub_buffer());
    check(day_hash != standard_hash, "Day changes the finished frame");
    check(dim_lit(lv_stub_buffer()) == 0, "Day lifts every lit pixel out of the dim band");

    // The LUT itself never turns black into light; width 2 is a separate rule.
    lv_color_t buf[kW * kH];
    hud_canvas::Canvas c(buf);
    c.clear(lv_color_black());
    c.set_px(10, 10, lv_color_hex(0x0800));
    c.lift_day();
    check(buf[10 * kW + 10].full != 0, "LUT lifts a lit pixel");
    check(buf[11 * kW + 10].full == 0, "LUT keeps black black");

    settle(LegibilityProfile::Night);
    check(hash_all(lv_stub_buffer()) != standard_hash, "Night changes halo pixels");
}

void print_fixture()
{
    std::printf("{\"constants\":{\"dayFloor\":230,\"nightCap\":110,\"below\":0.40,\"to\":0.55,\"nightHalo\":0.6},");
    std::printf("\"resolve\":[");
    bool first = true;
    const uint8_t hours[] = {12, 7, 8, 17, 18};
    const bool valid[] = {false, true, true, true, true};
    for (int p = 0; p < 4; ++p) {
        for (int i = 0; i < 5; ++i) {
            const LegibilityProfile in = static_cast<LegibilityProfile>(p);
            const LegibilityProfile out = hud_ui::resolve_profile(in, valid[i], hours[i]);
            std::printf("%s[%d,%d,%u,%u]", first ? "" : ",", p, valid[i] ? 1 : 0,
                        hours[i], static_cast<unsigned>(out));
            first = false;
        }
    }
    const uint16_t lift_in[] = {0x0000, 0x0800, 0x0821, 0x2108, 0x4208, 0x7FFF, 0x001F, 0x07E0};
    std::printf("],\"lift\":[");
    for (size_t i = 0; i < sizeof(lift_in) / sizeof(lift_in[0]); ++i) {
        std::printf("%s[%u,%u]", i ? "," : "", lift_in[i], hud_ui::day_lift_565(lift_in[i]));
    }
    const uint8_t settings[] = {25, 100, 229, 230, 255};
    std::printf("],\"backlight\":[");
    first = true;
    for (size_t i = 0; i < sizeof(settings) / sizeof(settings[0]); ++i) {
        for (int p = 0; p < 4; ++p) {
            const uint8_t out = hud_ui::profile_backlight(settings[i],
                static_cast<LegibilityProfile>(p));
            std::printf("%s[%u,%d,%u]", first ? "" : ",", settings[i], p, out);
            first = false;
        }
    }
    std::printf("],\"width\":[%d,%d,%d,%d],\"halo\":[%.1f,%.1f,%.1f,%.1f]}\n",
                hud_ui::profile_aa_width(LegibilityProfile::Standard),
                hud_ui::profile_aa_width(LegibilityProfile::Day),
                hud_ui::profile_aa_width(LegibilityProfile::Night),
                hud_ui::profile_aa_width(LegibilityProfile::AutoClock),
                static_cast<double>(hud_ui::profile_halo_scale(LegibilityProfile::Standard)),
                static_cast<double>(hud_ui::profile_halo_scale(LegibilityProfile::Day)),
                static_cast<double>(hud_ui::profile_halo_scale(LegibilityProfile::Night)),
                static_cast<double>(hud_ui::profile_halo_scale(LegibilityProfile::AutoClock)));
}

} // namespace

int main()
{
    hud_ui::init();
    test_pure_rules();
    test_setting();
    test_backlight_from_input();
    test_render_pass();
    std::printf("profile native tests passed\n");
    print_fixture();
    return 0;
}
