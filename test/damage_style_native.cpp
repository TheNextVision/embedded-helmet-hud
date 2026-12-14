#include "web/hud_damage_style.hpp"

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
    using hud_ui::DamageStyle;

    // Literal NVS and snapshot keys: changing either breaks the web contract.
    assert(std::strcmp(hud_damage_style::kNvsKey, "dmgsty") == 0);
    assert(std::strcmp(hud_damage_style::kJsonKey, "damageStyle") == 0);
    assert(hud_damage_style::max_value() == 2U);

    DamageStyle style = DamageStyle::Structural;
    assert(hud_damage_style::decode(0, style) && style == DamageStyle::Structural);
    assert(hud_damage_style::decode(1, style) && style == DamageStyle::Thermal);
    assert(hud_damage_style::decode(2, style) && style == DamageStyle::Signal);
    assert(!hud_damage_style::decode(3, style));
    assert(!hud_damage_style::decode(255, style));
    assert(style == DamageStyle::Signal);

    FakePrefs prefs;
    hud_ui::HudSettings cfg;
    hud_damage_style::load(prefs, cfg);
    assert(cfg.damage_style == DamageStyle::Structural);
    assert(prefs.bytes.find("dmgsty") == prefs.bytes.end());

    for (uint8_t raw = 0; raw <= 2U; ++raw) {
        cfg.damage_style = static_cast<DamageStyle>(raw);
        hud_damage_style::save(prefs, cfg);
        assert(prefs.bytes["dmgsty"] == raw);
        cfg.damage_style = DamageStyle::Structural;
        hud_damage_style::load(prefs, cfg);
        assert(hud_damage_style::encode(cfg.damage_style) == raw);
    }

    prefs.bytes["dmgsty"] = 3;
    cfg.damage_style = DamageStyle::Signal;
    hud_damage_style::load(prefs, cfg);
    assert(cfg.damage_style == DamageStyle::Structural);

    char field[40] = {};
    assert(hud_damage_style::json_field(field, sizeof(field), DamageStyle::Thermal) > 0);
    assert(std::strcmp(field, ",\"damageStyle\":1") == 0);

    std::printf("damage style: NVS key, clamp and snapshot field passed\n");
    return 0;
}
