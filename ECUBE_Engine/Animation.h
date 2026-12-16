#pragma once
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <new>
constexpr int LCD_W=240, LCD_H=240, STRIP=16;
inline uint16_t rgb(int r,int g,int b){return ((r&248)<<8)|((g&252)<<3)|(b>>3);}
class Animation { public:
 virtual ~Animation()=default;
 virtual bool begin()=0;
 virtual void update(float dt)=0;
 virtual bool frameReady()const{return true;} // true only for a newly completed simulation frame
 virtual bool healthy()const{return true;} // false requests a safe scene change
 virtual void snapshot()=0; // only called after update and DMA finish
 virtual void renderStrip(uint16_t* out,int y)=0; // immutable snapshot, host RGB565
};
Animation* makeRain(); Animation* makeAquarium(); Animation* makeChristmas(); Animation* makeSnowGlobe(); Animation* makeSantaSleigh();

void aquariumIMUBegin(); // once at boot

bool aquariumIMUPoll(float& pitchDeg, float& rollDeg); // main-loop owner, before worker starts

