#include "eyes.hpp"
#include "eyes_hal.hpp"
#include <cmath>
#include <cstddef>
namespace eyes {
namespace {
Color color{0,120,255,160};
uint8_t brightness=200;
bool on=false, startupFlicker=true, starting=false;
bool otaIndicator=false;
uint32_t started=0;
uint8_t last[4];
bool known[4]={};
double envelope(uint32_t now) {
    if (otaIndicator) {
        const double phase=double(now%kOtaPeriodMs)/kOtaPeriodMs*6.28318530718;
        return double(kOtaMinimum)+(1.0-double(kOtaMinimum))*(0.5+0.5*std::sin(phase));
    }
    if (!on) return 0.0;
    const uint32_t elapsed=now-started;
    if (!starting || elapsed>=kStartupDurationMs) return 1.0;
    constexpr size_t count=sizeof(kStartupFrames)/sizeof(kStartupFrames[0]);
    if (elapsed<=kStartupFrames[0].atMs) return double(kStartupFrames[0].level);
    for (size_t i=1;i<count;++i) {
        if (elapsed<=kStartupFrames[i].atMs) {
            const auto& next=kStartupFrames[i];
            if (elapsed==next.atMs) return double(next.level);
            const auto& prev=kStartupFrames[i-1];
            const uint32_t span=next.atMs>prev.atMs?(next.atMs-prev.atMs):1u;
            const double u=double(elapsed-prev.atMs)/double(span);
            return double(prev.level)+(double(next.level)-double(prev.level))*u;
        }
    }
    return 1.0;
}
}
void init() {
    eyes_hal::init();on=false;starting=false;otaIndicator=false;
    for (auto& value:known) value=false;
}
void set_color(Color value) { color=value; }
void set_brightness(uint8_t value) { brightness=value; }
void set_startup_flicker(bool enabled) { startupFlicker=enabled; if (!enabled) starting=false; }
void set_power(bool enabled,uint32_t now) {
    if (enabled==on) return;
    on=enabled;starting=on&&startupFlicker;started=now;
}
void set_ota_indicator(bool active) {otaIndicator=active;}
State state(uint32_t now) {
    const uint32_t elapsed=now-started;
    return {color,brightness,on,startupFlicker,starting&&elapsed<kStartupDurationMs?elapsed:kStartupDurationMs,otaIndicator,now%kOtaPeriodMs};
}
void update(uint32_t now) {
    const double master=envelope(now)*(otaIndicator?kOtaBrightness:brightness)/255.0;
    const uint8_t channels[]={color.r,color.g,color.b,color.w};
    for (uint8_t i=0;i<4;++i) {
        const uint8_t value=static_cast<uint8_t>((otaIndicator?kOtaColor[i]:channels[i])*master+0.5);
        const uint8_t duty=(static_cast<uint16_t>(value)*value+127u)/255u;
        if (!known[i]||last[i]!=duty) { eyes_hal::write(i,duty);last[i]=duty;known[i]=true; }
    }
    if (starting && uint32_t(now-started)>=kStartupDurationMs) starting=false;
}
}
