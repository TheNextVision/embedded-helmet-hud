#include "web/ota_control.hpp"
#include <ArduinoOTA.h>
#include <WebServer.h>
#include <esp_ota_ops.h>
#include <cassert>
#include <cstdio>
uint32_t clockMs=0;uint32_t millis(){return clockMs;}
TestEsp ESP;TestUpdater Update;ArduinoOTAClass* testService=nullptr;
bool hasSlot=true;esp_partition_t testRunning{0},testNext{1};
bool contains(const char* part){return ota_control::describe().find(part)!=String::npos;}
int main(){
 WebServer server;ota_control::tick(server);
 assert(!testService&&!ota_control::busy());
 assert(!ota_control::enable("short"));assert(!testService);
 hasSlot=false;assert(!ota_control::enable("test-password-123"));assert(!testService);hasSlot=true;
 clockMs=0xffffff00u;assert(ota_control::enable("test-password-123"));
 assert(testService->password=="test-password-123"&&testService->port==3232&&!testService->mdns&&!testService->reboot);
 assert(ota_control::describe().find("test-password-123")==String::npos);
 clockMs+=300000;ota_control::tick(server);assert(!testService);
 assert(ota_control::enable("test-password-123"));testService->startCallback();assert(ota_control::busy());
 clockMs+=300001;testService->progressCallback(25,100);assert(server.calls>0&&contains("\"progress\":25"));
 assert(!ota_control::disable());ota_control::tick(server);assert(testService);
 testService->errorCallback(OTA_RECEIVE_ERROR);assert(!ota_control::busy());ota_control::tick(server);assert(!testService);
 assert(ota_control::enable("test-password-123"));testService->command=100;testService->startCallback();assert(Update.aborted);
 testService->errorCallback(OTA_END_ERROR);assert(contains("no filesystem"));assert(ota_control::disable());
 assert(ota_control::enable("test-password-123"));testService->errorCallback(OTA_AUTH_ERROR);assert(contains("password does not match"));assert(!ota_control::busy());assert(ota_control::disable());
 assert(ota_control::enable("test-password-123"));testService->startCallback();testService->endCallback();assert(ota_control::busy());
 clockMs+=1499;ota_control::tick(server);assert(!ESP.reboots);clockMs++;ota_control::tick(server);assert(ESP.reboots==1);
 std::puts("OTA controller: activation, expiry, rollover, locks, progress, errors, filesystem rejection and delayed reboot passed (simulated)");
}
