#include "ota_control.hpp"
#if defined(ARDUINO) && defined(MASK_BOARD_ESP32S3)
#include "ota_policy.hpp"
#include <ArduinoOTA.h>
#include <WebServer.h>
#include <esp_ota_ops.h>
#include <memory>
#include <atomic>
namespace ota_control {
namespace {
Window window;
std::unique_ptr<ArduinoOTAClass> service;
std::atomic<bool> transferring{false};
bool completed=false;
std::atomic<unsigned> progress{0};
const char* error="";
uint32_t rebootAt=0,lastHttp=0;
WebServer* http=nullptr;
void endService() {if(service){service->end();service.reset();}window.end();}
}
bool busy() {return transferring;}
uint8_t progress_pct() {
    const unsigned p = progress.load();
    return static_cast<uint8_t>(p > 100U ? 100U : p);
}
bool enable(const String& password) {
    if (transferring||window.active) {error="OTA is already active.";return false;}
    if (!Window::validPassword(password.c_str())) {error="Password: 8-64 visible ASCII characters without spaces.";return false;}
    const auto* next=esp_ota_get_next_update_partition(nullptr);
    if (!next||next==esp_ota_get_running_partition()) {error="Second OTA app slot missing. USB setup required.";return false;}
    progress=0;error="";completed=false;
    service.reset(new ArduinoOTAClass());
    service->setHostname("ironman").setPassword(password.c_str());
    service->setPort(3232).setMdnsEnabled(false).setRebootOnSuccess(false);
    service->setTimeout(10000);
    service->onStart([]{
        transferring=true;progress=0;error="";
        if (service->getCommand()!=U_FLASH) {Update.abort();error="Only app firmware is allowed; no filesystem upload.";}
    });
    service->onProgress([](unsigned received,unsigned total){
        progress=total?uint64_t(received)*100/total:0;
        // ArduinoOTA's receive loop blocks this task. Keep status HTTP responsive.
        if (http&&uint32_t(millis()-lastHttp)>=150) {lastHttp=millis();http->handleClient();}
    });
    service->onError([](ota_error_t code){
        transferring=false;
        if (*error) return;
        switch(code) {
        case OTA_AUTH_ERROR:error="OTA password does not match.";break;
        case OTA_BEGIN_ERROR:error="Firmware does not fit in the OTA slot or start failed.";break;
        case OTA_CONNECT_ERROR:error="Callback connection failed. Check firewall.";break;
        case OTA_RECEIVE_ERROR:error="Transfer aborted; firmware not activated.";break;
        default:error="Firmware verification failed; firmware not activated.";
        }
    });
    service->onEnd([]{progress=100;completed=true;transferring=true;rebootAt=millis()+1500;});
    service->begin();window.begin(millis());return true;
}
bool disable() {if(transferring)return false;endService();error="";return true;}
String describe() {
    const unsigned seconds=(window.remaining(millis())+999)/1000;
    return "{\"active\":"+String(window.active?"true":"false")+",\"busy\":"+String(transferring?"true":"false")+
        ",\"seconds\":"+String(seconds)+",\"progress\":"+String(progress.load())+",\"error\":\""+error+"\"}";
}
void tick(WebServer& server) {
    http=&server;
    if(completed){if(int32_t(millis()-rebootAt)>=0)ESP.restart();return;}
    if(window.active&&!transferring&&!window.remaining(millis()))endService();
    if(window.active)service->handle();
}
}
#endif
