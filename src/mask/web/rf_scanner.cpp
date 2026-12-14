/**
 * @file rf_scanner.cpp
 * Async 2.4 GHz Wi-Fi RSSI and channel-energy scanner (ESP32-S3 only).
 */
#include "rf_scanner.hpp"

#if defined(ARDUINO) && defined(MASK_BOARD_ESP32S3)

#include <Arduino.h>
#include <WiFi.h>
#include <cstring>

namespace {

constexpr uint32_t kScanIntervalMs = 6000;

SemaphoreHandle_t g_rf_mutex = nullptr;
hud_ui::RfSnapshot g_snap{};
uint32_t g_last_scan_ms = 0;
bool g_scan_in_flight = false;

void sanitize_ssid(const String &src, char *dst, size_t dst_len)
{
    if (dst_len == 0) return;
    size_t j = 0;
    const size_t n = src.length();
    for (size_t i = 0; i < n && j + 1 < dst_len; ++i) {
        const unsigned char c = static_cast<unsigned char>(src[i]);
        dst[j++] = (c >= 0x20 && c <= 0x7E) ? static_cast<char>(c) : '?';
    }
    if (j == 0) {
        std::strncpy(dst, "HIDDEN", dst_len - 1);
        dst[dst_len - 1] = '\0';
    } else {
        dst[j] = '\0';
    }
}

void harvest_scan(int found)
{
    hud_ui::RfSnapshot next{};
    next.top_rssi = -100;
    next.scanning = false;

    if (found > 0) {
        // Sort indices by strongest RSSI (descending) using simple insertion
        int order[32];
        const int capped = found > 32 ? 32 : found;
        for (int i = 0; i < capped; ++i) order[i] = i;
        for (int i = 1; i < capped; ++i) {
            const int key = order[i];
            const int key_rssi = WiFi.RSSI(key);
            int j = i - 1;
            while (j >= 0 && WiFi.RSSI(order[j]) < key_rssi) {
                order[j + 1] = order[j];
                --j;
            }
            order[j + 1] = key;
        }

        for (int i = 0; i < capped; ++i) {
            const int idx = order[i];
            const int rssi = WiFi.RSSI(idx);
            const int ch = WiFi.channel(idx);
            if (rssi > next.top_rssi) next.top_rssi = static_cast<int8_t>(rssi);

            if (ch >= 1 && ch <= 12) {
                int energy = (rssi + 100) / 5;
                if (energy < 2) energy = 2;
                if (energy > 14) energy = 14;
                if (energy > next.ch_energy[ch - 1]) {
                    next.ch_energy[ch - 1] = static_cast<uint8_t>(energy);
                }
            }

            if (next.count < 6) {
                auto &e = next.entries[next.count++];
                sanitize_ssid(WiFi.SSID(idx), e.ssid, sizeof(e.ssid));
                e.rssi = static_cast<int8_t>(rssi);
                e.channel = static_cast<uint8_t>(ch > 0 && ch <= 14 ? ch : 1);
            }
        }
    }

    WiFi.scanDelete();

    if (g_rf_mutex) {
        xSemaphoreTake(g_rf_mutex, portMAX_DELAY);
        next.scan_seq = static_cast<uint16_t>(g_snap.scan_seq + 1U);
        g_snap = next;
        xSemaphoreGive(g_rf_mutex);
    }
}

} // namespace

namespace rf_scanner {

void init()
{
    if (!g_rf_mutex) {
        g_rf_mutex = xSemaphoreCreateMutex();
    }
}

void tick(bool active, bool ota_busy)
{
    if (!g_rf_mutex) return;
    if (ota_busy) {
        if (g_scan_in_flight && WiFi.scanComplete() >= 0) {
            WiFi.scanDelete();
            g_scan_in_flight = false;
        }
        return;
    }

    const int status = WiFi.scanComplete();
    if (g_scan_in_flight) {
        if (status >= 0) {
            harvest_scan(status);
            g_scan_in_flight = false;
        } else if (status == WIFI_SCAN_FAILED) {
            WiFi.scanDelete();
            g_scan_in_flight = false;
        }
        return;
    }

    if (!active) return;

    const uint32_t now = millis();
    if (g_last_scan_ms == 0 || static_cast<uint32_t>(now - g_last_scan_ms) >= kScanIntervalMs) {
        g_last_scan_ms = now;
        const int16_t started = WiFi.scanNetworks(true, true);
        if (started == WIFI_SCAN_RUNNING) {
            g_scan_in_flight = true;
            xSemaphoreTake(g_rf_mutex, portMAX_DELAY);
            g_snap.scanning = true;
            xSemaphoreGive(g_rf_mutex);
        }
    }
}

void snapshot(hud_ui::RfSnapshot &out)
{
    if (!g_rf_mutex) {
        out = hud_ui::RfSnapshot{};
        return;
    }
    xSemaphoreTake(g_rf_mutex, portMAX_DELAY);
    out = g_snap;
    xSemaphoreGive(g_rf_mutex);
}

} // namespace rf_scanner

#else

namespace rf_scanner {
void init() {}
void tick(bool /*active*/, bool /*ota_busy*/) {}
void snapshot(hud_ui::RfSnapshot &out) { out = hud_ui::RfSnapshot{}; }
} // namespace rf_scanner

#endif
