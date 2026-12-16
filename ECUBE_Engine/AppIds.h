#pragma once
#include <cstring>
// IDs are permanent; never reuse an ID for a different app. Registry order may change.
#define ECUBE_APPS(X) \
 X("rain", "Rain", makeRain) \
 X("aquarium", "Cyber Aquarium", makeAquarium) \
 X("christmas", "Christmas", makeChristmas) \
 X("snow_globe", "Snow Globe", makeSnowGlobe) \
 X("santa_sleigh", "Santa Sleigh", makeSantaSleigh) \
 X("gift_dog", "Puppy", makeGiftDog) \
 X("snowman", "Snowman", makeSnowman) \
 X("ice_crystal", "Ice Crystal", makeIceCrystal) \
 X("wifi_settings", "WiFi Settings", makeSettings)
#define ECUBE_ID(id,name,factory) id,
constexpr const char* appIds[]={ECUBE_APPS(ECUBE_ID)};
#undef ECUBE_ID
constexpr int APP_ID_COUNT=sizeof(appIds)/sizeof(appIds[0]);
constexpr int APP_ID_CAP=32;
#define ECUBE_CHECK_ID(id,name,factory) static_assert(sizeof(id)<=APP_ID_CAP,"App ID too long");
ECUBE_APPS(ECUBE_CHECK_ID)
#undef ECUBE_CHECK_ID
inline int findAppId(const char* id,const char* const* ids,int count){
 for(int i=0;i<count;++i)if(std::strcmp(id,ids[i])==0)return i;
 return -1;
}
inline int resolveAppScene(const char* id,bool menu,const char* const* ids,int count){
 int i=findAppId(id,ids,count);return i<0?-1:i+(menu?count:0);
}
