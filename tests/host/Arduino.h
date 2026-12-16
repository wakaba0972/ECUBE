#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <string>
#include <algorithm>
#include <cstdio>
#include <cmath>
using std::min;using std::max;
#define PROGMEM
#define pgm_read_byte(p) (*(p))
struct String:std::string {using std::string::string; String():std::string(){} String(const std::string&s):std::string(s){} using std::string::operator=;bool reserve(unsigned n){std::string::reserve(n);return true;}bool concat(const char* p,unsigned n){append(p,n);return true;}};
struct Log {template<class...A>void printf(const char*f,A...a){std::printf(f,a...);}void println(const char*s){std::puts(s);}};static Log Serial;

struct HostESP {unsigned getFreeHeap()const{return 200000;}};static HostESP ESP;
