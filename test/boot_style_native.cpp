#include "web/hud_boot_style.hpp"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

namespace {

struct FakePrefs {
    std::map<std::string, uint8_t> bytes;

    uint8_t getUChar(const char *key, uint8_t fallback)
    {
        const auto it = bytes.find(key);
        return it == bytes.end() ? fallback : it->second;
    }

    void putUChar(const char *key, uint8_t value) { bytes[key] = value; }
};

} // namespace

int main()
{
    using hud_ui::BootStyle;

    // Literal action, argument count, NVS key and snapshot key: changing any
    // of these in production code makes this test fail.
    assert(std::strcmp(hud_boot_style::kAction, "bootstyle") == 0);
    assert(std::strcmp(hud_boot_style::kNvsKey, "bootsty") == 0);
    assert(std::strcmp(hud_boot_style::kJsonKey, "bootStyle") == 0);
    assert(hud_boot_style::kActionArgs == 3);

    assert(hud_boot_style::action_matches("bootstyle", 3));
    assert(!hud_boot_style::action_matches("bootstyle", 2));
    assert(!hud_boot_style::action_matches("bootstyle", 4));
    assert(!hud_boot_style::action_matches("bootstyl", 3));
    assert(!hud_boot_style::action_matches("Bootstyle", 3));
    assert(!hud_boot_style::action_matches(nullptr, 3));

    BootStyle style = BootStyle::MarkVII;
    assert(hud_boot_style::decode(3, style) && style == BootStyle::NanoWeave);
    assert(hud_boot_style::decode(4, style) && style == BootStyle::Mark42);
    assert(!hud_boot_style::decode(5, style));
    assert(!hud_boot_style::decode(255, style));
    assert(style == BootStyle::Mark42);

    FakePrefs prefs;
    hud_ui::HudSettings cfg;
    hud_boot_style::load(prefs, cfg);
    assert(cfg.boot_style == BootStyle::MarkVII);
    assert(prefs.bytes.find("bootsty") == prefs.bytes.end());

    for (uint8_t raw = 0; raw < static_cast<uint8_t>(BootStyle::Count); ++raw) {
        cfg.boot_style = static_cast<BootStyle>(raw);
        hud_boot_style::save(prefs, cfg);
        assert(prefs.bytes["bootsty"] == raw);
        cfg.boot_style = BootStyle::MarkVII;
        hud_boot_style::load(prefs, cfg);
        assert(hud_boot_style::encode(cfg.boot_style) == raw);
    }

    prefs.bytes["bootsty"] = 5;
    cfg.boot_style = BootStyle::NanoWeave;
    hud_boot_style::load(prefs, cfg);
    assert(cfg.boot_style == BootStyle::MarkVII);

    uint32_t parsed = 0;
    assert(hud_boot_style::parse_style("3", parsed) && parsed == 3);
    assert(hud_boot_style::parse_style("4", parsed) && parsed == 4);
    assert(!hud_boot_style::parse_style("5", parsed));
    assert(!hud_boot_style::parse_style("", parsed));
    assert(!hud_boot_style::parse_style("x", parsed));
    assert(!hud_boot_style::parse_style(nullptr, parsed));

    FakePrefs action_prefs;
    hud_ui::HudSettings action_cfg;
    const auto persist = [&]() { hud_boot_style::save(action_prefs, action_cfg); };
    assert(hud_boot_style::apply("bootstyle", 3, "2", action_cfg, persist) ==
           hud_boot_style::ApplyResult::Applied);
    assert(action_cfg.boot_style == BootStyle::PowerSurge);
    assert(action_prefs.bytes["bootsty"] == 2);
    assert(hud_boot_style::apply("bootstyle", 2, "2", action_cfg, persist) ==
           hud_boot_style::ApplyResult::Rejected);
    assert(hud_boot_style::apply("bootstyle", 4, "2", action_cfg, persist) ==
           hud_boot_style::ApplyResult::Rejected);
    assert(hud_boot_style::apply("bootstyle", 3, "5", action_cfg, persist) ==
           hud_boot_style::ApplyResult::Rejected);
    assert(hud_boot_style::apply("bootstyle", 3, "4", action_cfg, persist) ==
           hud_boot_style::ApplyResult::Applied);
    assert(action_cfg.boot_style == BootStyle::Mark42);
    assert(hud_boot_style::apply("bootstyle", 3, "2", action_cfg, persist) ==
           hud_boot_style::ApplyResult::Applied);
    assert(hud_boot_style::apply("bootstyle", 3, "x", action_cfg, persist) ==
           hud_boot_style::ApplyResult::Rejected);
    assert(hud_boot_style::apply("bootstyle", 3, nullptr, action_cfg, persist) ==
           hud_boot_style::ApplyResult::Rejected);
    assert(hud_boot_style::apply("bootstyl", 3, "1", action_cfg, persist) ==
           hud_boot_style::ApplyResult::Rejected);
    assert(action_cfg.boot_style == BootStyle::PowerSurge);

    char field[32] = {};
    assert(hud_boot_style::json_field(field, sizeof(field), BootStyle::PowerSurge) > 0);
    assert(std::strcmp(field, ",\"bootStyle\":2") == 0);

    std::puts("boot style: action, arg count, NVS key, clamp and snapshot field passed");
    return 0;
}
