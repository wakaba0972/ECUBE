#pragma once
#include <Arduino.h>
constexpr size_t LUA_SCRIPT_MAX=8192;
extern const char* const luaSlotNames[5];
void luaEngineSetTilt(float degrees);
bool luaStorageBegin(bool formatIfFailed=false);
void luaStorageRelease();
void luaStorageRetry();
const char* luaStorageStatus();
bool luaReadOverride(int slot,String& out);
bool luaWriteOverride(int slot,const String& src);
bool luaRemoveOverride(int slot);
const char* luaBuiltin(int slot);

class Animation;
const char* luaSceneId(int slot);
bool luaSceneValid(int slot);
int luaSceneFind(const char* id);
Animation* makeLuaScene(int slot);
bool luaValidateSource(const String& src);
bool luaReadEffective(int slot,String& out);

const char* luaLastError();
size_t luaLastVMBytes();
void luaFrameStats(float fps,float updateMs,float drawMs);
float luaLastFPS();float luaLastUpdateMs();float luaLastDrawMs();
size_t luaStorageUsed();size_t luaStorageCapacity();

struct LuaRenderStats{unsigned calls=0,triangles=0,rasterized=0,culled=0,cellTests=0,points=0,lod=0,dropped=0;size_t peakVM=0;float updateMs=0,surfaceMs=0,indexedMs=0,cloudMs=0,retainedMs=0,screenMs=0,particleMs=0,immediateMs=0,gcMs=0,otherMs=0;unsigned retainedOps=0;};
LuaRenderStats luaLastRenderStats();
