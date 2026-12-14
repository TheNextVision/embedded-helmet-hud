#include "web_control.hpp"
#if defined(ARDUINO) && defined(MASK_BOARD_ESP32S3)
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <LittleFS.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <cstring>
#include "eyes/eyes.hpp"
#include "ota_control.hpp"
#include "rf_scanner.hpp"
#include "hud_boot_style.hpp"
#include "hud_damage_style.hpp"
#include "hud_center_offset.hpp"
#include "hud_aa_lines.hpp"
#include "hud_gestures.hpp"
#include "hud_profile.hpp"

#if !__has_include("secrets.h")
#error "Missing include/secrets.h. Run: python tools/install_secrets.py (see docs/configuration.md)."
#endif
#include "secrets.h"

namespace web_control {
namespace {

WebServer server(80);
SemaphoreHandle_t guard = nullptr;
uint32_t revision = 1;
String boot;
bool fsReady = false;
bool serviceReady = false;
const IPAddress ip(192, 168, 4, 1);

hud_ui::HudSettings hudCfg{};
float pitchOffsetDeg = 0.0f;
float rollOffsetDeg = 0.0f;
bool pendingBoot = false;
bool pendingOpenFx = false;
bool manualOpen = false;
bool pendingGlitch = false;
bool pendingLock = false;
bool pendingLevel = false;
bool pendingLevelReset = false;
bool pendingAck = false;
char pendingAlert[32] = {};

bool hudNvsDirty = false;
uint32_t hudNvsDirtyMs = 0;

bool clockValid = false;
uint32_t clockBaseSec = 0;
uint32_t clockSyncMs = 0;

bool telemImuOk = false;
float telemTempC = 34.0f;
uint8_t telemFps = 0; // no measurement until the first one-second window
uint16_t telemFreeHeapKb = 0;
bool telemFreeHeapValid = false;
uint16_t telemFrameMs = 0;
bool telemFrameTimeValid = false;
int8_t telemWifiTxDbm = 0;
bool telemWifiTxValid = false;

void loadHudNvs()
{
    Preferences prefs;
    if (!prefs.begin("imhud", true)) return;
    const uint8_t m = prefs.getUChar("mode", 0);
    hudCfg.mode = (m < static_cast<uint8_t>(hud_ui::HudMode::Count))
                      ? static_cast<hud_ui::HudMode>(m)
                      : hud_ui::HudMode::Mark46;
    const uint8_t bl = prefs.getUChar("bl", 242);
    hudCfg.backlight = bl < 25 ? 25 : bl;
    hudCfg.glow = prefs.getBool("glow", true);
    hudCfg.eye_sync = prefs.getBool("esync", true);
    hudCfg.impact_glitch = prefs.getBool("glitch", true);
    hudCfg.battle_damage = prefs.getBool("bdmg", false);
    hud_damage_style::load(prefs, hudCfg);
    hud_center_offset::load(prefs, hudCfg);
    hud_aa_lines::load(prefs, hudCfg);
    hud_gestures::load(prefs, hudCfg);
    hud_profile::load(prefs, hudCfg);
    hudCfg.auto_sleep = prefs.getBool("asleep", false);
    hud_boot_style::load(prefs, hudCfg);
    const uint8_t mx = prefs.getUChar("maxx", 60);
    hudCfg.max_offset_x = mx < 10 ? 10 : (mx > 60 ? 60 : mx);
    const uint8_t my = prefs.getUChar("maxy", 24);
    hudCfg.max_offset_y = my < 6 ? 6 : (my > 30 ? 30 : my);
    const uint16_t ret = prefs.getUShort("retms", 380);
    hudCfg.return_ms = ret < 120 ? 120 : (ret > 700 ? 700 : ret);
    const uint8_t damp = prefs.getUChar("damp", 105);
    hudCfg.damping_x100 = damp < 60 ? 60 : (damp > 150 ? 150 : damp);
    pitchOffsetDeg = prefs.getFloat("poff", 0.0f);
    rollOffsetDeg = prefs.getFloat("roff", 0.0f);
    if (pitchOffsetDeg < -60.0f || pitchOffsetDeg > 60.0f || pitchOffsetDeg != pitchOffsetDeg) pitchOffsetDeg = 0.0f;
    if (rollOffsetDeg < -60.0f || rollOffsetDeg > 60.0f || rollOffsetDeg != rollOffsetDeg) rollOffsetDeg = 0.0f;
    prefs.end();
}

void saveHudNvs()
{
    Preferences prefs;
    if (!prefs.begin("imhud", false)) return;
    prefs.putUChar("mode", static_cast<uint8_t>(hudCfg.mode));
    prefs.putUChar("bl", hudCfg.backlight);
    prefs.putBool("glow", hudCfg.glow);
    prefs.putBool("esync", hudCfg.eye_sync);
    prefs.putBool("glitch", hudCfg.impact_glitch);
    prefs.putBool("bdmg", hudCfg.battle_damage);
    hud_damage_style::save(prefs, hudCfg);
    hud_center_offset::save(prefs, hudCfg);
    hud_aa_lines::save(prefs, hudCfg);
    hud_gestures::save(prefs, hudCfg);
    hud_profile::save(prefs, hudCfg);
    prefs.putBool("asleep", hudCfg.auto_sleep);
    hud_boot_style::save(prefs, hudCfg);
    prefs.putUChar("maxx", hudCfg.max_offset_x);
    prefs.putUChar("maxy", hudCfg.max_offset_y);
    prefs.putUShort("retms", hudCfg.return_ms);
    prefs.putUChar("damp", hudCfg.damping_x100);
    prefs.putFloat("poff", pitchOffsetDeg);
    prefs.putFloat("roff", rollOffsetDeg);
    prefs.end();
}

void applyEyePresetForMode(hud_ui::HudMode m, uint32_t now)
{
    switch (m) {
        case hud_ui::HudMode::Mark46:
            eyes::set_color({0, 120, 255, 160});
            eyes::set_brightness(200);
            eyes::set_power(true, now);
            break;
        case hud_ui::HudMode::Combat:
            eyes::set_color({255, 10, 0, 0});
            eyes::set_brightness(220);
            eyes::set_power(true, now);
            break;
        case hud_ui::HudMode::Flight:
            eyes::set_color({0, 90, 220, 220});
            eyes::set_brightness(210);
            eyes::set_power(true, now);
            break;
        case hud_ui::HudMode::Radar:
            eyes::set_color({0, 120, 255, 60});
            eyes::set_brightness(90);
            eyes::set_power(true, now);
            break;
        case hud_ui::HudMode::SuitCore3D:
            eyes::set_color({0, 0, 0, 255});
            eyes::set_brightness(200);
            eyes::set_power(true, now);
            break;
        case hud_ui::HudMode::Stealth:
            eyes::set_power(false, now);
            break;
        case hud_ui::HudMode::Mark2:
            eyes::set_color({120, 200, 255, 120});
            eyes::set_brightness(190);
            eyes::set_power(true, now);
            break;
        case hud_ui::HudMode::Mark3:
            eyes::set_color({255, 130, 0, 40});
            eyes::set_brightness(200);
            eyes::set_power(true, now);
            break;
        case hud_ui::HudMode::Mark42:
            eyes::set_color({255, 175, 40, 120});
            eyes::set_brightness(210);
            eyes::set_power(true, now);
            break;
        default:
            break;
    }
    eyes::update(now);
}

void sendJson(int status, const String &body)
{
    server.sendHeader("Cache-Control", "no-store");
    server.send(status, "application/json", body);
}

String snapshot()
{
    xSemaphoreTake(guard, portMAX_DELAY);
    const uint32_t now = millis();
    const auto s = eyes::state(now);
    String body;
    body.reserve(1152);
    body = "{\"version\":2,\"boot\":\"" + boot + "\",\"revision\":" + String(revision);
    body += ",\"now\":" + String(now);
    body += ",\"eyes\":{\"on\":" + String(s.on ? "true" : "false") +
            ",\"startupFlicker\":" + String(s.startupFlicker ? "true" : "false");
    body += ",\"startupElapsedMs\":" + String(s.startupElapsedMs) + ",\"brightness\":" + String(s.brightness);
    body += ",\"otaIndicator\":" + String(s.otaIndicator ? "true" : "false") + ",\"otaPhaseMs\":" + String(s.otaPhaseMs);
    body += ",\"color\":[" + String(s.color.r) + "," + String(s.color.g) + "," + String(s.color.b) + "," + String(s.color.w) + "]}";
    body += ",\"hud\":{\"mode\":" + String(static_cast<unsigned>(hudCfg.mode));
    body += ",\"backlight\":" + String(hudCfg.backlight);
    body += ",\"glow\":" + String(hudCfg.glow ? "true" : "false");
    body += ",\"eyeSync\":" + String(hudCfg.eye_sync ? "true" : "false");
    body += ",\"impactGlitch\":" + String(hudCfg.impact_glitch ? "true" : "false");
    body += ",\"battleDamage\":" + String(hudCfg.battle_damage ? "true" : "false");
    char damage_style_field[32];
    hud_damage_style::json_field(damage_style_field, sizeof(damage_style_field), hudCfg.damage_style);
    body += damage_style_field;
    char boot_style_field[24];
    hud_boot_style::json_field(boot_style_field, sizeof(boot_style_field), hudCfg.boot_style);
    body += boot_style_field;
    body += ",\"manualOpen\":" + String(manualOpen ? "true" : "false");
    body += ",\"autoSleep\":" + String(hudCfg.auto_sleep ? "true" : "false");
    body += ",\"maxOffsetX\":" + String(hudCfg.max_offset_x);
    body += ",\"maxOffsetY\":" + String(hudCfg.max_offset_y);
    body += ",\"returnMs\":" + String(hudCfg.return_ms);
    body += ",\"damping\":" + String(hudCfg.damping_x100);
    char aa_field[32];
    hud_aa_lines::json_field(aa_field, sizeof(aa_field), hudCfg.aa_lines);
    body += aa_field;
    char gestures_field[32];
    hud_gestures::json_field(gestures_field, sizeof(gestures_field), hudCfg.gestures);
    body += gestures_field;
    char profile_field[32];
    hud_profile::json_field(profile_field, sizeof(profile_field), hudCfg.profile);
    body += profile_field;
    char center_field[48];
    hud_center_offset::json_field(center_field, sizeof(center_field), hudCfg);
    body += center_field;
    body += ",\"calibGrid\":" + String(hudCfg.calib_grid ? "true" : "false");
    body += ",\"pitchOff\":" + String(pitchOffsetDeg, 1);
    body += ",\"rollOff\":" + String(rollOffsetDeg, 1);
    body += ",\"imuOk\":" + String(telemImuOk ? "true" : "false");
    body += ",\"tempC\":" + String(telemTempC, 1);
    body += ",\"fps\":" + String(telemFps);
    body += ",\"freeHeapKb\":" + String(telemFreeHeapKb);
    body += ",\"freeHeapValid\":" + String(telemFreeHeapValid ? "true" : "false");
    body += ",\"frameMs\":" + String(telemFrameMs);
    body += ",\"frameTimeValid\":" + String(telemFrameTimeValid ? "true" : "false");
    body += ",\"wifiTxDbm\":" + String(telemWifiTxDbm);
    body += ",\"wifiTxValid\":" + String(telemWifiTxValid ? "true" : "false") + "}";
    body += ",\"faceplate\":{\"available\":false,\"position\":\"unknown\"},\"ota\":" + ota_control::describe() + "}";
    xSemaphoreGive(guard);
    return body;
}

bool number(const char *key, uint32_t maximum, uint32_t &value, uint32_t minimum = 0)
{
    if (!server.hasArg(key)) return false;
    String s = server.arg(key);
    if (s.length() == 0 || s.length() > 10) return false;
    uint64_t n = 0;
    for (unsigned i = 0; i < s.length(); ++i) {
        if (s[i] < '0' || s[i] > '9') return false;
        n = n * 10 + (s[i] - '0');
        if (n > maximum) return false;
    }
    if (n < minimum) return false;
    value = static_cast<uint32_t>(n);
    return true;
}

bool sameOriginOrAbsent()
{
    const String host = server.hostHeader();
    return !(server.hasHeader("Origin") && server.header("Origin") != "http://" + host);
}

void command()
{
    if (ota_control::busy()) { sendJson(423, "{\"error\":\"OTA transfer active\"}"); return; }
    if (!sameOriginOrAbsent()) { sendJson(403, "{\"error\":\"origin\"}"); return; }
    uint32_t rev, r, g, b, w, brightness, on, flicker;
    if (server.header("Content-Type") != "application/x-www-form-urlencoded" ||
        server.args() != 9 || !number("revision", UINT32_MAX, rev) || !number("on", 1, on) ||
        !number("startupFlicker", 1, flicker) || !number("r", 255, r) || !number("g", 255, g) ||
        !number("b", 255, b) || !number("w", 255, w) || !number("brightness", 255, brightness)) {
        sendJson(400, "{\"error\":\"invalid command\"}"); return;
    }
    xSemaphoreTake(guard, portMAX_DELAY);
    if (rev != revision || server.arg("boot") != boot) {
        xSemaphoreGive(guard);
        sendJson(409, "{\"error\":\"state changed; refresh\"}"); return;
    }
    eyes::set_color({static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b), static_cast<uint8_t>(w)});
    eyes::set_brightness(brightness);
    eyes::set_startup_flicker(flicker);
    eyes::set_power(on, millis());
    eyes::update(millis());
    ++revision;
    xSemaphoreGive(guard);
    sendJson(200, snapshot());
}

// Signed decimal (for example "-7"), bounded so the HUD never sees an
// out-of-range centre correction.
bool signed_number(const char *key, int minimum, int maximum, int &value)
{
    if (!server.hasArg(key)) return false;
    String s = server.arg(key);
    if (s.length() == 0 || s.length() > 4) return false;
    unsigned i = 0;
    bool neg = false;
    if (s[0] == '-') {
        neg = true;
        i = 1;
        if (s.length() == 1) return false;
    }
    int v = 0;
    for (; i < s.length(); ++i) {
        const char ch = s[i];
        if (ch < '0' || ch > '9') return false;
        v = v * 10 + (ch - '0');
        if (v > 99) return false;
    }
    if (neg) v = -v;
    if (v < minimum || v > maximum) return false;
    value = v;
    return true;
}

void hudCommand()
{
    if (ota_control::busy()) { sendJson(423, "{\"error\":\"OTA transfer active\"}"); return; }
    if (!sameOriginOrAbsent()) { sendJson(403, "{\"error\":\"origin\"}"); return; }
    uint32_t rev, mode, bl, glow, esync, glitch, asleep, maxX, maxY, retMs, damp;
    const bool hasBdmg = server.hasArg("battleDamage");
    const bool hasStyle = server.hasArg("damageStyle");
    const bool hasDx = server.hasArg("centerDx");
    const bool hasDy = server.hasArg("centerDy");
    const bool hasGrid = server.hasArg("calibGrid");
    const bool hasAa = server.hasArg("aaLines");
    const bool hasGestures = server.hasArg("gestures");
    const bool hasProfile = server.hasArg("profile");
    const int expectedArgs = 12 + (hasBdmg ? 1 : 0) + (hasStyle ? 1 : 0) +
                            (hasDx ? 1 : 0) + (hasDy ? 1 : 0) + (hasGrid ? 1 : 0) +
                            (hasAa ? 1 : 0) + (hasGestures ? 1 : 0) +
                            (hasProfile ? 1 : 0);
    uint32_t bdmg = hudCfg.battle_damage ? 1U : 0U;
    uint32_t dstyle = static_cast<uint32_t>(hudCfg.damage_style);
    uint32_t grid = hudCfg.calib_grid ? 1U : 0U;
    uint32_t aa = hudCfg.aa_lines ? 1U : 0U;
    uint32_t gestures = hudCfg.gestures ? 1U : 0U;
    uint32_t profile = static_cast<uint32_t>(hudCfg.profile);
    int dx = hudCfg.center_dx;
    int dy = hudCfg.center_dy;
    if (server.header("Content-Type") != "application/x-www-form-urlencoded" ||
        server.args() != expectedArgs || !number("revision", UINT32_MAX, rev) ||
        !number("mode", static_cast<uint32_t>(hud_ui::HudMode::Count) - 1, mode) ||
        !number("backlight", 255, bl, 25) || !number("glow", 1, glow) ||
        !number("eyeSync", 1, esync) || !number("impactGlitch", 1, glitch) ||
        (hasBdmg && !number("battleDamage", 1, bdmg)) ||
        (hasStyle && !number("damageStyle", hud_damage_style::max_value(), dstyle)) ||
        (hasDx && !signed_number("centerDx", -hud_center_offset::kMaxX, hud_center_offset::kMaxX, dx)) ||
        (hasDy && !signed_number("centerDy", -hud_center_offset::kMaxY, hud_center_offset::kMaxY, dy)) ||
        (hasGrid && !number("calibGrid", 1, grid)) ||
        (hasAa && !number("aaLines", 1, aa)) ||
        (hasGestures && !number("gestures", 1, gestures)) ||
        (hasProfile && !number("profile", hud_profile::kMax, profile)) ||
        !number("autoSleep", 1, asleep) || !number("maxOffsetX", 60, maxX, 10) ||
        !number("maxOffsetY", 30, maxY, 6) || !number("returnMs", 700, retMs, 120) ||
        !number("damping", 150, damp, 60)) {
        sendJson(400, "{\"error\":\"invalid hud command\"}"); return;
    }
    xSemaphoreTake(guard, portMAX_DELAY);
    if (rev != revision || server.arg("boot") != boot) {
        xSemaphoreGive(guard);
        sendJson(409, "{\"error\":\"state changed; refresh\"}"); return;
    }
    const auto nextMode = static_cast<hud_ui::HudMode>(mode);
    const bool modeChanged = (nextMode != hudCfg.mode);
    hudCfg.mode = nextMode;
    hudCfg.backlight = static_cast<uint8_t>(bl);
    hudCfg.glow = (glow != 0);
    hudCfg.eye_sync = (esync != 0);
    hudCfg.impact_glitch = (glitch != 0);
    if (hasBdmg) hudCfg.battle_damage = (bdmg != 0);
    if (hasStyle) hudCfg.damage_style = static_cast<hud_ui::DamageStyle>(dstyle);
    hudCfg.center_dx = static_cast<int8_t>(dx);
    hudCfg.center_dy = static_cast<int8_t>(dy);
    hudCfg.calib_grid = (grid != 0);
    if (hasAa) hudCfg.aa_lines = (aa != 0);
    if (hasGestures) hudCfg.gestures = (gestures != 0);
    if (hasProfile) hudCfg.profile = static_cast<hud_ui::LegibilityProfile>(profile);
    hudCfg.auto_sleep = (asleep != 0);
    hudCfg.max_offset_x = static_cast<uint8_t>(maxX);
    hudCfg.max_offset_y = static_cast<uint8_t>(maxY);
    hudCfg.return_ms = static_cast<uint16_t>(retMs);
    hudCfg.damping_x100 = static_cast<uint8_t>(damp);
    if (hudCfg.eye_sync && modeChanged) {
        applyEyePresetForMode(hudCfg.mode, millis());
    }
    hudNvsDirty = true;
    hudNvsDirtyMs = millis();
    ++revision;
    xSemaphoreGive(guard);
    sendJson(200, snapshot());
}

void hudAction()
{
    if (ota_control::busy()) { sendJson(423, "{\"error\":\"OTA transfer active\"}"); return; }
    if (!sameOriginOrAbsent()) { sendJson(403, "{\"error\":\"origin\"}"); return; }
    if (server.header("Content-Type") != "application/x-www-form-urlencoded") {
        sendJson(400, "{\"error\":\"content type\"}"); return;
    }
    if (server.arg("boot") != boot) {
        sendJson(409, "{\"error\":\"device restarted\"}"); return;
    }
    const String action = server.arg("action");
    if (action == "boot" && server.args() == 2) {
        xSemaphoreTake(guard, portMAX_DELAY);
        manualOpen = false;
        pendingBoot = true;
        ++revision;
        xSemaphoreGive(guard);
    } else if (action == "faceplate" && server.args() == 3) {
        uint32_t openVal = 0;
        if (!number("open", 1, openVal)) {
            sendJson(400, "{\"error\":\"open\"}"); return;
        }
        xSemaphoreTake(guard, portMAX_DELAY);
        manualOpen = (openVal != 0);
        ++revision;
        xSemaphoreGive(guard);
    } else if (action == "open-fx" && server.args() == 2) {
        xSemaphoreTake(guard, portMAX_DELAY);
        pendingOpenFx = true;
        xSemaphoreGive(guard);
    } else if (action == "glitch" && server.args() == 2) {
        xSemaphoreTake(guard, portMAX_DELAY);
        pendingGlitch = true;
        xSemaphoreGive(guard);
    } else if (action == "lock" && server.args() == 2) {
        xSemaphoreTake(guard, portMAX_DELAY);
        pendingLock = true;
        xSemaphoreGive(guard);
    } else if (action == "level" && server.args() == 2) {
        xSemaphoreTake(guard, portMAX_DELAY);
        pendingLevel = true;
        xSemaphoreGive(guard);
    } else if (action == "level-reset" && server.args() == 2) {
        xSemaphoreTake(guard, portMAX_DELAY);
        pendingLevelReset = true;
        xSemaphoreGive(guard);
    } else if (action == "ack" && server.args() == 2) {
        xSemaphoreTake(guard, portMAX_DELAY);
        pendingAck = true;
        xSemaphoreGive(guard);
    } else if (action == "alert" && server.args() == 3 && server.hasArg("text")) {
        const String txt = server.arg("text");
        if (txt.length() < 1 || txt.length() > 28) {
            sendJson(400, "{\"error\":\"alert length\"}"); return;
        }
        for (unsigned i = 0; i < txt.length(); ++i) {
            const char c = txt[i];
            if (c < 0x20 || c > 0x7E) {
                sendJson(400, "{\"error\":\"alert ascii\"}"); return;
            }
        }
        xSemaphoreTake(guard, portMAX_DELAY);
        std::strncpy(pendingAlert, txt.c_str(), sizeof(pendingAlert) - 1);
        pendingAlert[sizeof(pendingAlert) - 1] = '\0';
        xSemaphoreGive(guard);
    } else if (hud_boot_style::action_matches(action.c_str(), server.args())) {
        xSemaphoreTake(guard, portMAX_DELAY);
        const hud_boot_style::ApplyResult result = hud_boot_style::apply(
            action.c_str(), server.args(),
            server.hasArg("style") ? server.arg("style").c_str() : nullptr,
            hudCfg, []() { saveHudNvs(); });
        if (result != hud_boot_style::ApplyResult::Applied) {
            xSemaphoreGive(guard);
            sendJson(400, "{\"error\":\"boot style\"}"); return;
        }
        ++revision;
        xSemaphoreGive(guard);
    } else if (action == "clock" && server.args() == 5) {
        uint32_t h, m, s;
        if (!number("h", 23, h) || !number("m", 59, m) || !number("s", 59, s)) {
            sendJson(400, "{\"error\":\"clock\"}"); return;
        }
        xSemaphoreTake(guard, portMAX_DELAY);
        clockBaseSec = h * 3600U + m * 60U + s;
        clockSyncMs = millis();
        clockValid = true;
        xSemaphoreGive(guard);
    } else {
        sendJson(400, "{\"error\":\"invalid action\"}"); return;
    }
    sendJson(200, snapshot());
}

void otaCommand()
{
    if (!sameOriginOrAbsent()) { sendJson(403, "{\"error\":\"origin\"}"); return; }
    if (server.header("Content-Type") != "application/x-www-form-urlencoded") { sendJson(400, "{\"error\":\"content type\"}"); return; }
    if (server.arg("boot") != boot) { sendJson(409, "{\"error\":\"device restarted\"}"); return; }
    const String action = server.arg("action");
    if ((action == "enable" && server.args() != 3) || (action == "disable" && server.args() != 2)) {
        sendJson(400, "{\"error\":\"fields\"}"); return;
    }
    if (ota_control::busy()) { sendJson(423, "{\"error\":\"OTA transfer active\"}"); return; }
    bool ok = false;
    if (action == "enable") ok = ota_control::enable(server.arg("password"));
    else if (action == "disable") ok = ota_control::disable();
    else { sendJson(400, "{\"error\":\"action\"}"); return; }
    sendJson(ok ? 200 : 400, snapshot());
}

void asset()
{
    if (ota_control::busy()) { server.send(503, "text/plain", "OTA transfer active"); return; }
    String path = server.uri();
    if (path == "/") path = "/index.html";
    if (path.indexOf("..") >= 0 || path.indexOf('\\') >= 0) { server.send(400); return; }
    if (path.startsWith("/api/")) { sendJson(404, "{\"error\":\"not found\"}"); return; }
    if (!fsReady) { server.send(503, "text/plain", "LittleFS web assets missing. Build/upload filesystem separately."); return; }
    File f = LittleFS.open(path + ".gz", "r");
    if (!f) { server.send(404, "text/plain", "not found"); return; }
    constexpr const char *kOctetStream = "application/octet-stream";
    const char *type = kOctetStream;
    if (path.endsWith(".html")) type = "text/html; charset=utf-8";
    if (path.endsWith(".js")) type = "text/javascript";
    if (path.endsWith(".css")) type = "text/css";
    if (path.endsWith(".json")) type = "application/json";
    if (path.endsWith(".webp")) type = "image/webp";
    if (path.endsWith(".png")) type = "image/png";
    if (path.endsWith(".svg")) type = "image/svg+xml";
    if (path.endsWith(".txt")) type = "text/plain";
    if (type == kOctetStream) server.sendHeader("Content-Encoding", "gzip");
    if (path.endsWith(".html") || path.endsWith(".js") || path.endsWith(".css") || path.endsWith(".json")) {
        server.sendHeader("Cache-Control", "no-store, no-cache, must-revalidate");
        server.sendHeader("Pragma", "no-cache");
        server.sendHeader("Expires", "0");
    } else {
        server.sendHeader("Cache-Control", "no-cache");
    }
    server.streamFile(f, type);
    f.close();
}

void run(void *)
{
    for (;;) {
        server.handleClient();
        ota_control::tick(server);
        const bool otaBusy = ota_control::busy();
        xSemaphoreTake(guard, portMAX_DELAY);
        const bool radarActive = (hudCfg.mode == hud_ui::HudMode::Radar);
        const bool flushNvs = !otaBusy && hudNvsDirty &&
                              ((millis() - hudNvsDirtyMs) >= 1500UL);
        if (flushNvs) {
            hudNvsDirty = false;
            saveHudNvs();
        }
        xSemaphoreGive(guard);
        rf_scanner::tick(radarActive, otaBusy);
        vTaskDelay(pdMS_TO_TICKS(2));
    }
}

} // namespace

void begin()
{
    guard = xSemaphoreCreateMutex();
    if (!guard) { Serial.println("[web] mutex allocation failed"); return; }
    boot = String(esp_random(), HEX);
    loadHudNvs();
    rf_scanner::init();

    fsReady = LittleFS.begin(false);
    WiFi.mode(WIFI_AP_STA);
    if (!WiFi.softAPConfig(ip, ip, IPAddress(255, 255, 255, 0)) ||
        !WiFi.softAP(MASK_AP_SSID, MASK_AP_PASSWORD, 1, false, 4)) {
        Serial.println("[web] AP start failed");
        return;
    }
    MDNS.begin("ironman");
    const char *headers[] = {"Origin", "Content-Type"};
    server.collectHeaders(headers, 2);
    server.on("/api/state", HTTP_GET, [] { sendJson(200, snapshot()); });
    server.on("/api/eyes", HTTP_POST, command);
    server.on("/api/hud", HTTP_POST, hudCommand);
    server.on("/api/hud/action", HTTP_POST, hudAction);
    server.on("/api/ota", HTTP_POST, otaCommand);
    server.on("/api/faceplate", HTTP_POST, [] { sendJson(501, "{\"error\":\"faceplate hardware unconfigured\"}"); });
    server.onNotFound(asset);
    server.begin();
    serviceReady = xTaskCreatePinnedToCore(run, "helmet-web", 8192, nullptr, 1, nullptr, 0) == pdPASS;
    Serial.printf("[web] http://192.168.4.1/ AP=%s filesystem=%s task=%s mode=%u\n",
                  MASK_AP_SSID, fsReady ? "ready" : "missing", serviceReady ? "ready" : "failed",
                  static_cast<unsigned>(hudCfg.mode));
}

void update(uint32_t now)
{
    if (guard) xSemaphoreTake(guard, portMAX_DELAY);
    eyes::set_ota_indicator(ota_control::busy());
    eyes::update(now);
    if (guard) xSemaphoreGive(guard);
}

hud_ui::HudSettings hud_settings()
{
    hud_ui::HudSettings copy{};
    if (guard) xSemaphoreTake(guard, portMAX_DELAY);
    copy = hudCfg;
    if (guard) xSemaphoreGive(guard);
    return copy;
}

void step_hud_mode(int8_t dir)
{
    if (!guard || dir == 0 || ota_control::busy()) return;
    xSemaphoreTake(guard, portMAX_DELAY);
    const int count = static_cast<int>(hud_ui::HudMode::Count);
    const int current = static_cast<int>(hudCfg.mode);
    const int next = (current + (dir > 0 ? 1 : count - 1)) % count;
    if (next != current) {
        hudCfg.mode = static_cast<hud_ui::HudMode>(next);
        if (hudCfg.eye_sync) {
            applyEyePresetForMode(hudCfg.mode, millis());
        }
        hudNvsDirty = true;
        hudNvsDirtyMs = millis();
        ++revision;
    }
    xSemaphoreGive(guard);
}

void cycle_hud_mode()
{
    step_hud_mode(1);
}

void consume_hud_events(bool &boot_req, bool &glitch_req, bool &lock_req,
                        bool &ack_req, char *alert_buf, size_t alert_len)
{
    boot_req = false;
    glitch_req = false;
    lock_req = false;
    ack_req = false;
    if (alert_buf && alert_len > 0) alert_buf[0] = '\0';
    if (!guard) return;
    xSemaphoreTake(guard, portMAX_DELAY);
    boot_req = pendingBoot;
    glitch_req = pendingGlitch;
    lock_req = pendingLock;
    ack_req = pendingAck;
    pendingBoot = false;
    pendingGlitch = false;
    pendingLock = false;
    pendingAck = false;
    if (pendingAlert[0] != '\0' && alert_buf && alert_len > 0) {
        std::strncpy(alert_buf, pendingAlert, alert_len - 1);
        alert_buf[alert_len - 1] = '\0';
        pendingAlert[0] = '\0';
    }
    xSemaphoreGive(guard);
}

bool consume_open_fx()
{
    if (!guard) return false;
    xSemaphoreTake(guard, portMAX_DELAY);
    const bool req = pendingOpenFx;
    pendingOpenFx = false;
    xSemaphoreGive(guard);
    return req;
}

bool manual_open()
{
    if (!guard) return false;
    xSemaphoreTake(guard, portMAX_DELAY);
    const bool open = manualOpen;
    xSemaphoreGive(guard);
    return open;
}

void level_offsets(float &pitch_deg, float &roll_deg)
{
    if (!guard) {
        pitch_deg = 0.0f;
        roll_deg = 0.0f;
        return;
    }
    xSemaphoreTake(guard, portMAX_DELAY);
    pitch_deg = pitchOffsetDeg;
    roll_deg = rollOffsetDeg;
    xSemaphoreGive(guard);
}

void save_level_offsets(float pitch_deg, float roll_deg)
{
    if (!guard) return;
    xSemaphoreTake(guard, portMAX_DELAY);
    pitchOffsetDeg = pitch_deg;
    rollOffsetDeg = roll_deg;
    saveHudNvs();
    ++revision;
    xSemaphoreGive(guard);
}

void consume_level_events(bool &level_req, bool &reset_req)
{
    level_req = false;
    reset_req = false;
    if (!guard) return;
    xSemaphoreTake(guard, portMAX_DELAY);
    level_req = pendingLevel;
    reset_req = pendingLevelReset;
    pendingLevel = false;
    pendingLevelReset = false;
    xSemaphoreGive(guard);
}

bool get_clock(uint32_t now_ms, uint8_t &h, uint8_t &m, uint8_t &s)
{
    if (!guard) return false;
    xSemaphoreTake(guard, portMAX_DELAY);
    const bool valid = clockValid;
    const uint32_t base = clockBaseSec;
    const uint32_t syncMs = clockSyncMs;
    xSemaphoreGive(guard);
    if (!valid) return false;
    const uint32_t elapsedSec = static_cast<uint32_t>(now_ms - syncMs) / 1000U;
    const uint32_t total = (base + elapsedSec) % 86400U;
    h = static_cast<uint8_t>(total / 3600U);
    m = static_cast<uint8_t>((total % 3600U) / 60U);
    s = static_cast<uint8_t>(total % 60U);
    return true;
}

void publish_telemetry(const hud_ui::HudInput &in)
{
    if (!guard) return;
    xSemaphoreTake(guard, portMAX_DELAY);
    telemImuOk = in.imu_available;
    telemTempC = in.temp_c;
    telemFps = in.fps;
    telemFreeHeapKb = in.free_heap_kb;
    telemFreeHeapValid = in.free_heap_valid;
    telemFrameMs = in.frame_ms;
    telemFrameTimeValid = in.frame_time_valid;
    telemWifiTxDbm = in.wifi_tx_dbm;
    telemWifiTxValid = in.wifi_tx_valid;
    xSemaphoreGive(guard);
}

uint8_t connected_clients()
{
    return static_cast<uint8_t>(WiFi.softAPgetStationNum());
}

bool ota_status(uint8_t &progress_out)
{
    progress_out = ota_control::progress_pct();
    return ota_control::busy();
}

void get_rf_snapshot(hud_ui::RfSnapshot &out)
{
    rf_scanner::snapshot(out);
}

} // namespace web_control

#else

#include "eyes/eyes.hpp"

namespace web_control {
namespace {
hud_ui::HudSettings g_stub_cfg{};
}
void begin() {}
void update(uint32_t now) { eyes::update(now); }
hud_ui::HudSettings hud_settings() { return g_stub_cfg; }
void step_hud_mode(int8_t dir)
{
    if (dir == 0) return;
    const int count = static_cast<int>(hud_ui::HudMode::Count);
    const int current = static_cast<int>(g_stub_cfg.mode);
    g_stub_cfg.mode = static_cast<hud_ui::HudMode>((current + (dir > 0 ? 1 : count - 1)) % count);
}
void cycle_hud_mode()
{
    step_hud_mode(1);
}
void consume_hud_events(bool &b, bool &g, bool &l, bool &a, char *buf, size_t len)
{
    b = false; g = false; l = false; a = false;
    if (buf && len > 0) buf[0] = '\0';
}
bool consume_open_fx() { return false; }
bool manual_open() { return false; }
void level_offsets(float &p, float &r) { p = 0.0f; r = 0.0f; }
void save_level_offsets(float, float) {}
void consume_level_events(bool &lvl, bool &rst) { lvl = false; rst = false; }
bool get_clock(uint32_t, uint8_t &, uint8_t &, uint8_t &) { return false; }
void publish_telemetry(const hud_ui::HudInput &) {}
uint8_t connected_clients() { return 0; }
bool ota_status(uint8_t &p) { p = 0; return false; }
void get_rf_snapshot(hud_ui::RfSnapshot &out) { out = hud_ui::RfSnapshot{}; }
} // namespace web_control

#endif
