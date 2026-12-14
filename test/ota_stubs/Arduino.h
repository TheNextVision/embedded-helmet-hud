#pragma once
#include <string>
#include <cstdint>
#include <type_traits>
class String:public std::string {
public:
 using std::string::string;
 String()=default;
 String(const std::string& value):std::string(value){}
 template<typename T,typename std::enable_if<std::is_integral<T>::value,int>::type=0>
 String(T value):std::string(std::to_string(value)){}
};
uint32_t millis();
struct TestEsp{unsigned reboots=0;void restart(){++reboots;}};
extern TestEsp ESP;
