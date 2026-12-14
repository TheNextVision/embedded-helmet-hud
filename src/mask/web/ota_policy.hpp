#pragma once
#include <cstdint>
#include <cstddef>
namespace ota_control {
struct Window {
    static constexpr uint32_t durationMs=300000;
    bool active=false;
    uint32_t started=0;
    void begin(uint32_t now) {active=true;started=now;}
    void end() {active=false;}
    uint32_t remaining(uint32_t now) const {
        const uint32_t age=now-started;
        return active&&age<durationMs?durationMs-age:0;
    }
    static bool validPassword(const char* value) {
        if (!value) return false;
        size_t length=0;
        for (;value[length];++length)
            if (length>=64||value[length]<33||value[length]>126) return false;
        return length>=8;
    }
};
}
