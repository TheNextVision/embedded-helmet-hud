#include "eyes/eyes.hpp"
#include "eyes/eyes_hal.hpp"
#include "web/ota_policy.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>
static unsigned duty[4];
namespace eyes_hal {void init(){} void write(uint8_t c,uint8_t d){assert(c<4);duty[c]=d;}}
int main(){
    eyes::init();eyes::set_color({0,120,255,160});eyes::set_brightness(200);
    assert(!eyes::state(0).on);
    const uint32_t start=0xffffff00u;
    eyes::set_power(true,start);
    for(uint32_t age:{0u,35u,70u,100u,130u,170u,210u,250u,290u,335u,380u,580u,779u,780u,1000u,2000u,5000u,10000u}){
        const uint32_t now=start+age;
        eyes::update(now);
        std::printf("%u,%u,%u,%u,%u\n",age,duty[0],duty[1],duty[2],duty[3]);
        eyes::set_power(true,now); // Repeated ON must never restart flicker.
    }
    eyes::set_power(false,start+10001);eyes::update(start+10001);
    for(auto v:duty)assert(v==0);
    eyes::set_startup_flicker(false);eyes::set_power(true,start+10002);eyes::update(start+10002);
    assert(duty[2]==157);assert(eyes::state(start+10002).startupElapsedMs==eyes::kStartupDurationMs);
    eyes::set_power(false,0);eyes::set_ota_indicator(true);
    for(uint32_t phase:{0u,700u,1400u,2100u,2800u}){
        eyes::update(phase);assert(duty[0]==0&&duty[2]==0&&duty[3]==0);
        std::printf("ota,%u,%u,%u,%u,%u\n",phase,duty[0],duty[1],duty[2],duty[3]);
        assert(!eyes::state(phase).on&&eyes::state(phase).otaIndicator);
    }
    eyes::set_ota_indicator(false);eyes::update(2801);for(auto v:duty)assert(v==0);
    eyes::set_power(true,2802);eyes::update(2802);assert(duty[2]==157);
    ota_control::Window window;assert(!window.remaining(0));
    window.begin(start);assert(window.remaining(start+299999)==1);assert(!window.remaining(start+300000));
    window.end();assert(!window.remaining(start));
    assert(ota_control::Window::validPassword("test-password-123"));
    assert(!ota_control::Window::validPassword("bad pass"));
    assert(!ota_control::Window::validPassword("short"));
}
