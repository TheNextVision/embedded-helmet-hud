/**
 * @file hud_boot_style.hpp
 * Boot-style command, NVS persistence and snapshot field.
 *
 * Shared by the ESP32 web API and the native boot-style test so the action
 * name, argument count, NVS key, clamp and snapshot key stay in one place.
 * Must NOT include Arduino.h or TFT_eSPI.h.
 */
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "hud/hud_types.hpp"

namespace hud_boot_style {

constexpr const char *kAction = "bootstyle";
constexpr const char *kNvsKey = "bootsty";
constexpr const char *kJsonKey = "bootStyle";
constexpr int kActionArgs = 3; // boot, action, style

inline bool action_matches(const char *action, int arg_count)
{
    return action != nullptr && arg_count == kActionArgs &&
           std::strcmp(action, kAction) == 0;
}

inline bool parse_style(const char *text, uint32_t &out)
{
    if (!text || text[0] == '\0' || std::strlen(text) > 10) return false;
    uint32_t value = 0;
    for (const char *p = text; *p != '\0'; ++p) {
        if (*p < '0' || *p > '9') return false;
        value = value * 10U + static_cast<uint32_t>(*p - '0');
        if (value >= static_cast<uint32_t>(hud_ui::BootStyle::Count)) return false;
    }
    out = value;
    return true;
}

inline bool decode(uint8_t raw, hud_ui::BootStyle &out)
{
    if (raw >= static_cast<uint8_t>(hud_ui::BootStyle::Count)) return false;
    out = static_cast<hud_ui::BootStyle>(raw);
    return true;
}

inline uint8_t encode(hud_ui::BootStyle style)
{
    return static_cast<uint8_t>(style);
}

inline unsigned json_value(hud_ui::BootStyle style)
{
    return static_cast<unsigned>(style);
}

inline int json_field(char *out, unsigned size, hud_ui::BootStyle style)
{
    return std::snprintf(out, size, ",\"%s\":%u", kJsonKey, json_value(style));
}

template <typename Prefs>
void load(Prefs &prefs, hud_ui::HudSettings &cfg)
{
    const uint8_t raw = prefs.getUChar(kNvsKey, 0);
    hud_ui::BootStyle style = hud_ui::BootStyle::MarkVII;
    decode(raw, style);
    cfg.boot_style = style;
}

template <typename Prefs>
void save(Prefs &prefs, const hud_ui::HudSettings &cfg)
{
    prefs.putUChar(kNvsKey, encode(cfg.boot_style));
}

enum class ApplyResult : uint8_t { Applied, Rejected };

// One production entry point for the bootstyle action: action name, argument
// count, numeric parse, range clamp and persistence.
template <typename SaveFn>
ApplyResult apply(const char *action, int arg_count, const char *style_text,
                  hud_ui::HudSettings &cfg, SaveFn save)
{
    if (!action_matches(action, arg_count)) return ApplyResult::Rejected;
    uint32_t raw = 0;
    if (!parse_style(style_text, raw)) return ApplyResult::Rejected;
    hud_ui::BootStyle next = hud_ui::BootStyle::MarkVII;
    if (!decode(static_cast<uint8_t>(raw), next)) return ApplyResult::Rejected;
    cfg.boot_style = next;
    save();
    return ApplyResult::Applied;
}

} // namespace hud_boot_style
