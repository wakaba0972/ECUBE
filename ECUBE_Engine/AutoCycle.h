#pragma once
#include <stdint.h>
namespace auto_cycle {
constexpr uint16_t MAX_MINUTES=3600;
inline bool parse(const char* value,uint16_t& out){
 if(!value||!*value)return false;
 uint32_t n=0;unsigned count=0;
 for(;*value;++value){if(*value<'0'||*value>'9'||++count>4)return false;n=n*10+(*value-'0');if(n>MAX_MINUTES)return false;}
 out=uint16_t(n);return true;
}
inline bool due(uint16_t minutes,uint32_t now,uint32_t since){return minutes&&minutes<=MAX_MINUTES&&uint32_t(now-since)>=uint32_t(minutes)*60000u;}
inline int next(const uint8_t* order,int count,int current){for(int i=0;i<count;++i)if(order[i]==current)return order[(i+1)%count];return order[0];}
}
