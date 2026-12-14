#pragma once
#include <Arduino.h>
#include <functional>
enum ota_error_t{OTA_AUTH_ERROR,OTA_BEGIN_ERROR,OTA_CONNECT_ERROR,OTA_RECEIVE_ERROR,OTA_END_ERROR};
constexpr int U_FLASH=0;
struct TestUpdater{bool aborted=false;void abort(){aborted=true;}};
extern TestUpdater Update;
class ArduinoOTAClass;
extern ArduinoOTAClass* testService;
class ArduinoOTAClass{
public:
 std::function<void()> startCallback,endCallback;
 std::function<void(ota_error_t)> errorCallback;
 std::function<void(unsigned,unsigned)> progressCallback;
 int command=U_FLASH,port=0;bool mdns=true,reboot=true,listening=false;String password;
 ArduinoOTAClass(){testService=this;}~ArduinoOTAClass(){testService=nullptr;}
 ArduinoOTAClass& setHostname(const char*){return *this;}
 ArduinoOTAClass& setPassword(const char* value){password=value;return *this;}
 ArduinoOTAClass& setPort(int value){port=value;return *this;}
 ArduinoOTAClass& setMdnsEnabled(bool value){mdns=value;return *this;}
 ArduinoOTAClass& setRebootOnSuccess(bool value){reboot=value;return *this;}
 void setTimeout(int){}
 void onStart(std::function<void()> fn){startCallback=fn;}
 void onEnd(std::function<void()> fn){endCallback=fn;}
 void onError(std::function<void(ota_error_t)> fn){errorCallback=fn;}
 void onProgress(std::function<void(unsigned,unsigned)> fn){progressCallback=fn;}
 void begin(){listening=true;}void end(){listening=false;}void handle(){}
 int getCommand(){return command;}
};
