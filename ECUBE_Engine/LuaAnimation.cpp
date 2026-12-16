#include "Animation.h"
#include "LuaAnimation.h"
#include "ScriptCatalog.h"
#ifdef ARDUINO_ARCH_ESP32
#include <esp_partition.h>
#endif
#include "Config.h"
#if ECUBE_LUA_SD_ENABLED
#include <SD.h>
#include <SPI.h>
#endif
#include "LuaRender.h"
#include "LuaScene.h"
#include "SmoothGlyph.h"
#include "EmbeddedScripts.h"
#include <SPIFFS.h>
#include <esp_timer.h>
#include <stdlib.h>
#include <atomic>
#include <initializer_list>
extern "C" {
#include "src/lua/lua.h"
#include "src/lua/lauxlib.h"
#include "src/lua/lualib.h"
}
const char* const luaSlotNames[5]={"rain","aquarium","christmas","snow_globe","santa_sleigh"};
const char* luaSceneId(int slot){if(slot>=0&&slot<5)return luaSlotNames[slot];return scriptExtraId(slot-SCRIPT_DYNAMIC_FIRST);}
bool luaSceneValid(int slot){return luaSceneId(slot)!=nullptr;}
int luaSceneFind(const char* id){if(!id)return -1;for(int i=0;i<5;i++)if(!strcmp(id,luaSlotNames[i]))return i;for(int i=0;i<scriptExtraCount();i++)if(!strcmp(id,scriptExtraId(i)))return i+SCRIPT_DYNAMIC_FIRST;return -1;}
namespace {bool mounted=false;int64_t retryMountAfter=0;char fsStatus[128]="Not mounted";std::atomic<int> tiltMilli{0};char errorText[180]="No Lua errors recorded";size_t lastVM=0;float lastFPS=0,lastUpdate=0,lastDraw=0;LuaRenderStats lastProfile{};
String pathFor(int slot){return String(slot<5?"/":"/u_")+luaSceneId(slot)+".lua";}
bool slotOK(int slot){return luaSceneValid(slot);}
bool readText(File& f,String& out){if(!f)return false;size_t n=f.size();if(!n||n>LUA_SCRIPT_MAX)return false;out="";if(!out.reserve(n))return false;char buf[256];size_t total=0;while(total<n){size_t want=min(sizeof buf,n-total);size_t got=f.read((uint8_t*)buf,want);if(!got||got>want||memchr(buf,0,got)||!out.concat(buf,got))return false;total+=got;}return out.length()==n;}

#if ECUBE_LUA_SD_ENABLED
SPIClass sdBus(HSPI);
bool readSD(int slot,String& out){if(!slotOK(slot))return false;sdBus.begin(ECUBE_SD_SCLK,ECUBE_SD_MISO,ECUBE_SD_MOSI,ECUBE_SD_CS);if(!SD.begin(ECUBE_SD_CS,sdBus,4000000)){sdBus.end();return false;}String p=String("/animations/")+luaSceneId(slot)+".lua";bool ok=false;{File f=SD.open(p,"r");ok=readText(f,out);}SD.end();sdBus.end();return ok;}
#else
bool readSD(int,String&){return false;}
#endif
}
void luaEngineSetTilt(float deg){tiltMilli.store(int(ecube::clamp(deg,-180,180)*1000),std::memory_order_relaxed);}
const char* luaStorageStatus(){return fsStatus;}
void luaStorageRetry(){retryMountAfter=0;}
bool luaStorageBegin(bool formatIfFailed){
 if(mounted)return true;
 #ifdef ARDUINO_ARCH_ESP32
 if(!formatIfFailed&&esp_timer_get_time()<retryMountAfter)return false;
 const esp_partition_t* p=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_SPIFFS,"spiffs");
 // Do not format or mount an unexpected layout. OTA and NVS partitions stay untouched.
 if(!p||p->address!=0x3d0000||p->size!=0x20000){snprintf(fsStatus,sizeof fsStatus,"Unexpected/missing SPIFFS partition; expected 0x3d0000 / 128 KiB");retryMountAfter=esp_timer_get_time()+30000000;Serial.println(fsStatus);return false;}
 Serial.printf("SPIFFS: partition=0x%lx size=%lu heap=%u\n",(unsigned long)p->address,(unsigned long)p->size,(unsigned)ESP.getFreeHeap());
#endif
 // Try mounting without formatting first, including for an explicit initialize request.
 mounted=SPIFFS.begin(false,"/spiffs",3,"spiffs");
#ifdef ARDUINO_ARCH_ESP32
 if(!mounted){
  bool blank=true,readOK=true;uint8_t bytes[256];
  for(size_t off=0;blank&&off<p->size;off+=sizeof bytes){if(esp_partition_read(p,off,bytes,sizeof bytes)!=ESP_OK){readOK=blank=false;break;}for(auto b:bytes)if(b!=255){blank=false;break;}}
  if(readOK&&(blank||formatIfFailed)){
   Serial.println(blank?"SPIFFS: provisioning erased script partition":"SPIFFS: explicitly authorized initialization of script partition");
   SPIFFS.end();mounted=SPIFFS.begin(true,"/spiffs",3,"spiffs");
  }else if(!readOK){snprintf(fsStatus,sizeof fsStatus,"SPIFFS raw partition read failed; no format attempted");}
  else snprintf(fsStatus,sizeof fsStatus,"SPIFFS mount failed, nonblank data retained; retry or confirm Initialize in Lua page");
  if(!mounted&&(blank||formatIfFailed)&&readOK)snprintf(fsStatus,sizeof fsStatus,"SPIFFS initialization failed; inspect flash and free heap");
 }
#else
 if(!mounted&&formatIfFailed)mounted=SPIFFS.begin(true,"/spiffs",3,"spiffs");
 if(!mounted)snprintf(fsStatus,sizeof fsStatus,"Script storage unavailable");
#endif
 if(mounted){retryMountAfter=0;
#ifdef ARDUINO_ARCH_ESP32
  snprintf(fsStatus,sizeof fsStatus,"Mounted: %u / %u bytes",(unsigned)SPIFFS.usedBytes(),(unsigned)SPIFFS.totalBytes());
#else
  snprintf(fsStatus,sizeof fsStatus,"Mounted");
#endif
 }else retryMountAfter=esp_timer_get_time()+30000000;
 Serial.println(fsStatus);return mounted;
}
void luaStorageRelease(){if(mounted){SPIFFS.end();mounted=false;}}
const char* luaLastError(){return errorText;}
size_t luaLastVMBytes(){return lastVM;}
void luaFrameStats(float fps,float updateMs,float drawMs){lastFPS=fps;lastUpdate=updateMs;lastDraw=drawMs;Serial.printf("Lua profile: calls=%u tris=%u rasterized=%u culled=%u cellTests=%u points=%u LOD=%u dropped=%u peakVM=%u update=%.2fms surfaces=%.2fms meshes=%.2fms clouds=%.2fms retained=%.2fms ops=%u screen=%.2fms particles=%.2fms primitives=%.2fms gc=%.2fms other=%.2fms\n",lastProfile.calls,lastProfile.triangles,lastProfile.rasterized,lastProfile.culled,lastProfile.cellTests,lastProfile.points,lastProfile.lod,lastProfile.dropped,(unsigned)lastProfile.peakVM,lastProfile.updateMs,lastProfile.surfaceMs,lastProfile.indexedMs,lastProfile.cloudMs,lastProfile.retainedMs,lastProfile.retainedOps,lastProfile.screenMs,lastProfile.particleMs,lastProfile.immediateMs,lastProfile.gcMs,lastProfile.otherMs);}
LuaRenderStats luaLastRenderStats(){return lastProfile;}
float luaLastFPS(){return lastFPS;}float luaLastUpdateMs(){return lastUpdate;}float luaLastDrawMs(){return lastDraw;}
size_t luaStorageUsed(){
#ifdef ARDUINO_ARCH_ESP32
 return mounted?SPIFFS.usedBytes():0;
#else
 return 0;
#endif
}
size_t luaStorageCapacity(){
#ifdef ARDUINO_ARCH_ESP32
 return mounted?SPIFFS.totalBytes():0;
#else
 return 0;
#endif
}
const char* luaBuiltin(int slot){return slot>=0&&slot<5?embeddedScripts[slot]:"";}
namespace {
bool readOverrideVersion(int slot,bool previous,String& out){if(!slotOK(slot)||!luaStorageBegin())return false;String p=pathFor(slot);if(previous)p+=".bak";File f=SPIFFS.open(p,"r");return readText(f,out);}
void rejectOverrideVersion(int slot,bool previous){
 if(!slotOK(slot)||!luaStorageBegin())return;
 String p=pathFor(slot);if(previous)p+=".bak";String bad=pathFor(slot)+".bad";
 // Keep one rejected script for recovery/diagnostics; never replace the backup
 // when rejecting a new override. If storage fails, runtime still falls back.
 if(SPIFFS.exists(p)){SPIFFS.remove(bad);bool ok=SPIFFS.rename(p,bad);Serial.printf("Lua %s: %s override rejected (%s)\n",luaSceneId(slot),previous?"previous":"current",ok?"saved as .bad":"storage rename failed");}
 luaStorageRelease();
}
}
bool luaReadOverride(int slot,String& out){return readOverrideVersion(slot,false,out)||readOverrideVersion(slot,true,out);}
bool luaWriteOverride(int slot,const String& src){
 if(!slotOK(slot)||!src.length()||src.length()>LUA_SCRIPT_MAX||memchr(src.c_str(),0,src.length())||!luaStorageBegin())return false;
 String p=pathFor(slot),tmp=p+".tmp",bak=p+".bak";SPIFFS.remove(tmp);File f=SPIFFS.open(tmp,"w");if(!f)return false;size_t n=f.write((const uint8_t*)src.c_str(),src.length());f.flush();f.close();if(n!=src.length()){SPIFFS.remove(tmp);return false;}
 String check;{File verify=SPIFFS.open(tmp,"r");if(!readText(verify,check)||check!=src){verify.close();SPIFFS.remove(tmp);return false;}}
 if(SPIFFS.exists(p)){if(SPIFFS.exists(bak)&&!SPIFFS.remove(bak)){SPIFFS.remove(tmp);return false;}if(!SPIFFS.rename(p,bak)){SPIFFS.remove(tmp);return false;}}
 if(!SPIFFS.rename(tmp,p)){if(!SPIFFS.exists(p)&&SPIFFS.exists(bak))SPIFFS.rename(bak,p);return false;}
 // Retain the previous version until the next successful save or explicit delete.
 return true;
}
bool luaRemoveOverride(int slot){if(!slotOK(slot)||!luaStorageBegin())return false;String p=pathFor(slot);bool ok=true;for(const char* suffix:{"",".bak",".bad",".tmp"}){String f=p+suffix;if(SPIFFS.exists(f)&&!SPIFFS.remove(f))ok=false;}return ok;}
bool luaReadEffective(int slot,String& out){if(!slotOK(slot))return false;if(luaReadOverride(slot,out)||scriptRemoteRead(luaSceneId(slot),false,out)||scriptRemoteRead(luaSceneId(slot),true,out))return true;out=luaBuiltin(slot);return out.length()>0;}
namespace {
constexpr size_t VM_LIMIT=72*1024; constexpr unsigned MAX_GLYPHS=320;
struct Glyph {int16_t x,y;uint8_t w,h,c;uint16_t color;bool mirror;float angle;};
class LuaAnimation final:public Animation {
 // Allocation is lazy, and only snapshot() publishes pointers to the renderer.
 // A worker may allocate live buffers while the main core draws an old view.
 // Never free these buffers until the engine has joined the worker and DMA.
 struct GlyphFrame {Glyph live[MAX_GLYPHS],view[MAX_GLYPHS];};
 ecube::Raster* raster=nullptr;const ecube::Raster* visibleRaster=nullptr;
 GlyphFrame* glyphs=nullptr;const GlyphFrame* visibleGlyphs=nullptr;
 ecube::SceneGraph* graph=nullptr;ecube::Emitter* emitters[4]{};
 unsigned count=0,viewCount=0,calls=0;uint8_t mask[94][12]{};
 lua_State* L=nullptr;size_t bytes=0;int slot;int64_t deadline=0;unsigned ticks=0;bool failed=false,transientFailure=false,allocatorFailed=false;int sourceStage=-1;bool initial=false,building=false,timedOut=false,fresh=true;unsigned lod=0,slow=0,fast=0,timeouts=0,dropped=0;size_t peakVM=0;float runtimeMs=0;uint32_t surfaceUs=0,indexedUs=0,cloudUs=0,screenUs=0,retainedUs=0,particleUs=0,immediateUs=0,gcUs=0;unsigned retainedOps=0;
 struct IndexedScratch{ecube::Vec v[128];ecube::Projected q[128];};IndexedScratch* indexedScratch=nullptr;
 static LuaAnimation& self(lua_State* l){return **(LuaAnimation**)lua_getextraspace(l);}
 static void* alloc(void* ud,void* ptr,size_t old,size_t n){auto& s=*static_cast<LuaAnimation*>(ud);if(!ptr)old=0;if(!n){free(ptr);s.bytes-=old;return nullptr;}if(n>old&&(s.bytes>VM_LIMIT||n-old>VM_LIMIT-s.bytes))return nullptr;void* q=realloc(ptr,n);if(q){s.bytes=s.bytes-old+n;if(s.bytes>s.peakVM)s.peakVM=s.bytes;}else s.allocatorFailed=true;return q;}
 static void hook(lua_State* l,lua_Debug*){auto& s=self(l);if(++s.ticks>(s.initial?2400u:1200u))luaL_error(l,"script instruction limit exceeded");if(esp_timer_get_time()>s.deadline){s.timedOut=true;luaL_error(l,"script frame deadline exceeded");}}
 void limit(bool init){ticks=0;calls=0;surfaceUs=indexedUs=cloudUs=screenUs=retainedUs=particleUs=immediateUs=gcUs=0;retainedOps=0;initial=init;timedOut=false;transientFailure=allocatorFailed=false;deadline=esp_timer_get_time()+(init?800000:160000);lua_sethook(L,hook,LUA_MASKCOUNT,250);}
 static float num(lua_State* l,int i,float lo=-100,float hi=100){lua_Number v=luaL_checknumber(l,i);if(!isfinite(v)||v<lo||v>hi)luaL_argerror(l,i,"number outside engine range");return float(v);}
 static int integer(lua_State* l,int i,int lo,int hi){lua_Integer n=luaL_checkinteger(l,i);if(n<lo||n>hi)luaL_argerror(l,i,"integer outside engine range");return int(n);}
 static ecube::Vec vec(lua_State* l,int i){return {num(l,i),num(l,i+1),num(l,i+2)};}
 static uint8_t glyph(lua_State* l,int i){size_t n;const char* p=luaL_checklstring(l,i,&n);if(n!=1||*p<32||*p>126)luaL_argerror(l,i,"one ASCII character required");return uint8_t(*p);}
 static uint16_t col(lua_State* l,int i){return ecube::color(integer(l,i,0,255),integer(l,i+1,0,255),integer(l,i+2,0,255));}
 static LuaAnimation& call(lua_State* l){auto& s=self(l);if(++s.calls>(s.initial?8000u:5000u))luaL_error(l,"native call limit exceeded");if((s.raster&&s.raster->saturated)||((s.calls&7u)==0&&esp_timer_get_time()>s.deadline)){s.timedOut=true;luaL_error(l,"native frame work/deadline exceeded");}return s;}
 ecube::Raster& grid(lua_State* l){if(capture)luaL_error(l,"unsupported drawing API in group_record");if(!raster){raster=new(std::nothrow) ecube::Raster;if(!raster)luaL_error(l,"ASCII grid allocation failed");raster->lod=lod;}return *raster;}
 void clearFrame(){if(raster)raster->clear();count=0;}
 // Retained, reusable object descriptions authored by Lua once during init.
 // No std::vector/RAII across Lua's longjmp. The userdata is rooted on the
 // Lua stack throughout the protected recording callback.
 enum Op:uint8_t{OP_BOX,OP_SPHERE,OP_FRUSTUM,OP_TRI,OP_LINE,OP_POINT,OP_BIASED};
 struct DrawOp{ecube::Vec a,b,c;float extra;uint16_t color;uint8_t kind,glyph,sides,bands;};
 struct DrawGroup{unsigned count,capacity;DrawOp* data(){return reinterpret_cast<DrawOp*>(this+1);}const DrawOp* data()const{return reinterpret_cast<const DrawOp*>(this+1);}};
 DrawGroup* capture=nullptr;
 static DrawGroup& groupAt(lua_State* l,int i){return *static_cast<DrawGroup*>(luaL_checkudata(l,i,"ecube.draw_group"));}
 bool record(lua_State* l,const DrawOp& op){if(!capture)return false;if(capture->count>=capture->capacity)luaL_error(l,"retained group capacity exceeded");capture->data()[capture->count++]=op;return true;}
 static void renderOp(ecube::Raster& r,const DrawOp& o){switch(o.kind){
  case OP_BOX:r.box(o.a,o.b,o.glyph,o.color);break;
  case OP_SPHERE:r.sphere(o.a,o.b,o.glyph,o.color,o.sides,o.bands,o.extra);break;
  case OP_FRUSTUM:r.frustum(o.a,o.b.x,o.b.y,o.b.z,o.sides,o.glyph,o.color);break;
  case OP_TRI:r.triangle(o.a,o.b,o.c,o.glyph,o.color);break;
  case OP_LINE:r.line(o.a,o.b,o.glyph,o.color);break;
  case OP_POINT:r.point(o.a,o.glyph,o.color);break;
  case OP_BIASED:r.biasedPoint(o.a,o.extra,o.glyph,o.color);break;
 }}
 static int groupRecord(lua_State* l){auto& s=call(l);if(!s.building||s.capture)return luaL_error(l,"group_record is only allowed during initialization, not nested");int n=integer(l,1,1,256);luaL_checktype(l,2,LUA_TFUNCTION);auto* b=static_cast<DrawGroup*>(lua_newuserdatauv(l,sizeof(DrawGroup)+n*sizeof(DrawOp),0));b->count=0;b->capacity=n;luaL_getmetatable(l,"ecube.draw_group");lua_setmetatable(l,-2);s.capture=b;lua_pushvalue(l,2);int rc=lua_pcall(l,0,0,0);s.capture=nullptr;if(rc!=LUA_OK)return lua_error(l);return 1;}
 // Shared replay implementation for direct groups, batch instances and scene nodes.
 bool replayGroup(ecube::Raster& r,const DrawGroup& group){for(unsigned i=0;i<group.count&&!r.saturated;i++){if((i&15u)==0&&esp_timer_get_time()>deadline){timedOut=true;return false;}renderOp(r,group.data()[i]);++retainedOps;}return true;}
 bool instance(ecube::Raster& r,const DrawGroup& group,ecube::Vec pos,ecube::Vec rot,float scale){if(scale<=0)return true;auto model=ecube::Matrix::trs(pos,rot,scale);const bool saved=r.transformed;auto old=r.model;if(saved)model=old*model;if(!model.valid())return false;if(saved||pos.x||pos.y||pos.z||rot.x||rot.y||rot.z||scale!=1)r.setModel(model);else r.resetModel();bool ok=replayGroup(r,group);if(saved)r.setModel(old);else r.resetModel();return ok;}
 static int groupDraw(lua_State* l){auto& s=call(l);auto& group=groupAt(l,1);auto pos=vec(l,2),rot=vec(l,5);float scale=num(l,8,0,10);auto& r=s.grid(l);int64_t start=esp_timer_get_time();bool ok=s.instance(r,group,pos,rot,scale);s.retainedUs+=uint32_t(esp_timer_get_time()-start);if(!ok)return luaL_error(l,s.timedOut?"retained frame deadline exceeded":"invalid retained group transform");return 0;}
 void submit(lua_State* l,const DrawOp& o,bool surface){if(record(l,o))return;auto& r=grid(l);int64_t start=esp_timer_get_time();renderOp(r,o);uint32_t us=uint32_t(esp_timer_get_time()-start);if(surface)surfaceUs+=us;else immediateUs+=us;}
 static int rect(lua_State* l){auto& s=call(l);s.grid(l).rect(integer(l,1,-512,512),integer(l,2,-512,512),integer(l,3,1,80),integer(l,4,1,60),num(l,5,0,65535),glyph(l,6),col(l,7));return 0;}
 static int pixel(lua_State* l){auto& s=call(l);s.grid(l).pixel(integer(l,1,-512,512),integer(l,2,-512,512),num(l,3,0,65535),glyph(l,4),col(l,5));return 0;}
 // Generic retained screen-space stamp: Lua authors geometry once, native code replays it.
 struct StampCell {int16_t x,y;uint16_t depth,color;uint8_t glyph,w,h;};
 struct Stamp {unsigned count;StampCell* data(){return reinterpret_cast<StampCell*>(this+1);}};
 static Stamp& stampAt(lua_State* l){return *static_cast<Stamp*>(luaL_checkudata(l,1,"ecube.stamp"));}
 static int stampNew(lua_State* l){call(l);int n=integer(l,1,1,512);auto* b=static_cast<Stamp*>(lua_newuserdatauv(l,sizeof(Stamp)+n*sizeof(StampCell),0));b->count=n;memset(b->data(),0,n*sizeof(StampCell));luaL_getmetatable(l,"ecube.stamp");lua_setmetatable(l,-2);return 1;}
 static int stampSet(lua_State* l){call(l);auto& b=stampAt(l);int i=integer(l,2,1,b.count)-1;StampCell q{};q.x=integer(l,3,-512,512);q.y=integer(l,4,-512,512);q.w=integer(l,5,1,80);q.h=integer(l,6,1,60);q.depth=integer(l,7,0,65535);q.glyph=glyph(l,8);q.color=col(l,9);b.data()[i]=q;return 0;}
 static int stampDraw(lua_State* l){auto& s=call(l);auto& b=stampAt(l);int x=integer(l,2,-512,512),y=integer(l,3,-512,512),n=lua_gettop(l)>=4?integer(l,4,0,b.count):int(b.count);auto& r=s.grid(l);int64_t start=esp_timer_get_time();for(int i=0;i<n&&!r.saturated;i++){auto q=b.data()[i];if(!q.glyph)continue;if(q.w==1&&q.h==1)r.pixel(x+q.x,y+q.y,q.depth,q.glyph,q.color);else r.rect(x+q.x,y+q.y,q.w,q.h,q.depth,q.glyph,q.color);}s.screenUs+=uint32_t(esp_timer_get_time()-start);return 0;}
 // Generic scrolling height-field: triangular ridge + two sine components, optional speckle.
 static int heightfield(lua_State* l){auto& s=call(l);auto& r=s.grid(l);float offset=num(l,1,-1000000,1000000),base=num(l,2,0,60),period=num(l,3,1,512),ridge=num(l,4,0,40),amp=num(l,5,-20,20),freq=num(l,6,-10,10),phase=num(l,7,-100,100),amp2=num(l,8,-20,20),freq2=num(l,9,-10,10);int depth=integer(l,10,0,65535),cap=integer(l,11,1,60);auto bodyGlyph=glyph(l,12);auto body=col(l,13);auto capGlyph=glyph(l,16);auto capColor=col(l,17);bool speckle=lua_toboolean(l,20);auto speckGlyph=glyph(l,21);auto speckColor=col(l,22);
  int64_t start=esp_timer_get_time();for(int x=0;x<ecube::W&&!r.saturated;x++){float u=x+offset;float mod=u-period*floorf(u/period);int top=int(floorf(base-ridge*(1-fabsf(mod/(period*.5f)-1))+amp*sinf(u*freq+phase)+amp2*sinf(u*freq2)));if(top<0)top=0;if(top>=ecube::H)continue;r.rect(x,top,1,ecube::H-top,depth,bodyGlyph,body);r.rect(x,top,1,cap,depth,capGlyph,capColor);if(speckle)for(int y=top+1;y<ecube::H;y++){int v=int(floorf(u))*11+y*311;if(v%17==0)r.pixel(x,y,depth,speckGlyph,speckColor);}}s.screenUs+=uint32_t(esp_timer_get_time()-start);return 0;}
 struct ScreenPoint{float x,y,vx,vy,base;int16_t si,co;uint16_t depth;uint8_t glyph,r,g,b;};
 struct ScreenField{unsigned count;ScreenPoint* data(){return reinterpret_cast<ScreenPoint*>(this+1);}};
 static ScreenField& screenAt(lua_State* l){return *static_cast<ScreenField*>(luaL_checkudata(l,1,"ecube.screen_field"));}
 static int screenNew(lua_State* l){call(l);int n=integer(l,1,1,256);auto* p=static_cast<ScreenField*>(lua_newuserdatauv(l,sizeof(ScreenField)+n*sizeof(ScreenPoint),0));p->count=n;memset(p->data(),0,n*sizeof(ScreenPoint));luaL_getmetatable(l,"ecube.screen_field");lua_setmetatable(l,-2);return 1;}
 static int screenSet(lua_State* l){call(l);auto& b=screenAt(l);int i=integer(l,2,1,b.count)-1;ScreenPoint p{};p.x=num(l,3,-512,512);p.y=num(l,4,-512,512);p.vx=num(l,5,-100,100);p.vy=num(l,6,-100,100);float a=num(l,7,-1000,1000);p.si=int16_t(sinf(a)*32767);p.co=int16_t(cosf(a)*32767);p.depth=integer(l,8,0,65535);p.glyph=glyph(l,9);p.r=integer(l,10,0,255);p.g=integer(l,11,0,255);p.b=integer(l,12,0,255);p.base=num(l,13,0,1);b.data()[i]=p;return 0;}
 static int screenDraw(lua_State* l){auto& s=call(l);auto& field=screenAt(l);float t=num(l,2,0,100000000),amp=num(l,3,0,80),freq=num(l,4,0,100),tw=num(l,5,0,1),tf=num(l,6,0,100);auto& r=s.grid(l);int64_t start=esp_timer_get_time();float sa=amp?sinf(t*freq)*amp/32767.f:0,ca=amp?cosf(t*freq)*amp/32767.f:0,st=tw?sinf(t*tf)*tw/32767.f:0,ct=tw?cosf(t*tf)*tw/32767.f:0;
  for(unsigned i=0;i<field.count;i++){const auto& p=field.data()[i];if(!p.glyph)continue;float x=p.x+t*p.vx+sa*p.co+ca*p.si,y=p.y+t*p.vy;x-=ecube::W*floorf(x/ecube::W);y-=ecube::H*floorf(y/ecube::H);float k=ecube::clamp(p.base+st*p.co+ct*p.si,0,1);r.pixel(int(x),int(y),p.depth,p.glyph,ecube::color(int(p.r*k),int(p.g*k),int(p.b*k)));}s.particleUs+=uint32_t(esp_timer_get_time()-start);return 0;}
 static int camera(lua_State* l){auto& s=call(l);s.grid(l).camera(num(l,1),num(l,2,-1.5,1.5),num(l,3,1,50),num(l,4,20,600),num(l,5),lua_gettop(l)>=6?num(l,6,0,80):40,lua_gettop(l)>=7?num(l,7,0,60):30);return 0;}
 static int point(lua_State* l){auto& s=call(l);DrawOp o{};o.kind=OP_POINT;o.a=vec(l,1);o.glyph=glyph(l,4);o.color=col(l,5);s.submit(l,o,false);return 0;}
 static int line(lua_State* l){auto& s=call(l);DrawOp o{};o.kind=OP_LINE;o.a=vec(l,1);o.b=vec(l,4);o.glyph=glyph(l,7);o.color=col(l,8);s.submit(l,o,false);return 0;}
 static int tri(lua_State* l){auto& s=call(l);DrawOp o{};o.kind=OP_TRI;o.a=vec(l,1);o.b=vec(l,4);o.c=vec(l,7);o.glyph=glyph(l,10);o.color=col(l,11);s.submit(l,o,false);return 0;}
 static int box(lua_State* l){auto& s=call(l);DrawOp o{};o.kind=OP_BOX;o.a=vec(l,1);o.b=vec(l,4);o.glyph=glyph(l,7);o.color=col(l,8);s.submit(l,o,true);return 0;}
 static int frustum(lua_State* l){auto& s=call(l);DrawOp o{};o.kind=OP_FRUSTUM;o.a=vec(l,1);o.b={num(l,4,0,20),num(l,5,0,20),num(l,6,0,20)};o.sides=integer(l,7,3,64);o.glyph=glyph(l,8);o.color=col(l,9);s.submit(l,o,true);return 0;}
 static int sphere(lua_State* l){auto& s=call(l);DrawOp o{};o.kind=OP_SPHERE;o.a=vec(l,1);o.b=vec(l,4);o.glyph=glyph(l,7);o.color=col(l,8);o.sides=lua_gettop(l)>=11?integer(l,11,6,32):8;o.bands=lua_gettop(l)>=12?integer(l,12,4,16):5;o.extra=lua_gettop(l)>=13?num(l,13,-7,7):0;s.submit(l,o,true);return 0;}
 static int lathe(lua_State* l){auto& s=call(l);int64_t started=esp_timer_get_time();s.grid(l).lathe(vec(l,1),num(l,4,0,20),num(l,5,0,20),num(l,6,0,1),integer(l,7,3,64),integer(l,8,1,16),num(l,9,.1,4),num(l,10,0,.4),integer(l,11,1,24),num(l,12,0,.4),integer(l,13,1,24),col(l,14));s.surfaceUs+=uint32_t(esp_timer_get_time()-started);return 0;}
 static int disc(lua_State* l){auto& s=call(l);int64_t started=esp_timer_get_time();s.grid(l).radialDisc(vec(l,1),num(l,4,0,20),num(l,5,0,1),integer(l,6,3,64),integer(l,7,1,8),col(l,8));s.surfaceUs+=uint32_t(esp_timer_get_time()-started);return 0;}
 static int biasedPoint(lua_State* l){auto& s=call(l);DrawOp o{};o.kind=OP_BIASED;o.a=vec(l,1);o.extra=num(l,4,0,100);o.glyph=glyph(l,5);o.color=col(l,6);s.submit(l,o,false);return 0;}
 // Packed numeric buffers use Lua's own allocator and memory cap. They are
 // scene-independent and avoid 16-byte TValue arrays for large point clouds.
 struct FloatBuffer {size_t count;float* data(){return reinterpret_cast<float*>(this+1);}};
 static FloatBuffer& bufferAt(lua_State* l,int i=1){return *static_cast<FloatBuffer*>(luaL_checkudata(l,i,"ecube.float_buffer"));}
 static int bufferGet(lua_State* l){auto& b=bufferAt(l);int i=integer(l,2,1,int(b.count));lua_pushnumber(l,b.data()[i-1]);return 1;}
 static int bufferSet(lua_State* l){auto& b=bufferAt(l);int i=integer(l,2,1,int(b.count));b.data()[i-1]=num(l,3,-1000000,1000000);return 0;}
 static int bufferNew(lua_State* l){call(l);int n=integer(l,1,1,4096);auto* b=static_cast<FloatBuffer*>(lua_newuserdatauv(l,sizeof(FloatBuffer)+n*sizeof(float),0));b->count=n;memset(b->data(),0,n*sizeof(float));luaL_getmetatable(l,"ecube.float_buffer");lua_setmetatable(l,-2);return 1;}
 // Packed transforms allow arbitrary repeated objects with one binding call.
 static int groupInstances(lua_State* l){auto& s=call(l);auto& group=groupAt(l,1);auto& b=bufferAt(l,2);int n=integer(l,3,0,128);if(b.count<size_t(n)*7)return luaL_argerror(l,2,"instance buffer too short");for(int i=0;i<n;i++){const float* p=b.data()+i*7;for(int j=0;j<6;j++)if(!isfinite(p[j])||fabsf(p[j])>100)return luaL_error(l,"instance transform outside range");if(!isfinite(p[6])||p[6]<0||p[6]>10)return luaL_error(l,"instance scale outside range");}auto& r=s.grid(l);int64_t start=esp_timer_get_time();for(int i=0;i<n&&!r.saturated;i++){const float* p=b.data()+i*7;if(!s.instance(r,group,{p[0],p[1],p[2]},{p[3],p[4],p[5]},p[6]))return luaL_error(l,s.timedOut?"retained frame deadline exceeded":"invalid retained group transform");}s.retainedUs+=uint32_t(esp_timer_get_time()-start);return 0;}
 // Native integration of vertically falling point fields. Buffer records are
 // x,z,y,speed,upper bound; Lua selects distribution, bounds and materials.
 static int fallDraw(lua_State* l){auto& s=call(l);auto& field=bufferAt(l);int n=integer(l,2,1,256);if(field.count<size_t(n)*5)return luaL_argerror(l,2,"buffer too short for falling field");float dt=num(l,3,0,.1f),floorY=num(l,4,-100,100);int shown=integer(l,5,0,n),every=integer(l,6,1,256);auto g=glyph(l,7),accent=glyph(l,8);auto c=col(l,9);auto& r=s.grid(l);int64_t start=esp_timer_get_time();for(int i=0;i<n;i++){float* p=field.data()+i*5;float cap=p[4];if(fabsf(p[0])>100||fabsf(p[1])>100||fabsf(p[2])>100||p[3]<0||p[3]>100||cap<0||cap>100)return luaL_error(l,"falling field record outside range");float y=p[2]-dt*p[3];if(y<ecube::hi(floorY,-cap))y=cap;p[2]=y;if(i<shown&&fabsf(y)<cap)r.point({p[0],y,p[1]},(i+1)%every==0?accent:g,c);}s.particleUs+=uint32_t(esp_timer_get_time()-start);return 0;}
 // A generic moving tail over a packed 3D path. The script defines the
 // timeline, glyph thresholds, RGB curve and brightness; one native batch.
 static float curvePow(float v,float e){return e==0?1:e==1?v:e==2?v*v:e==.5f?sqrtf(v):powf(v,e);}
 static int pathTail(lua_State* l){auto& s=call(l);auto& path=bufferAt(l);int n=integer(l,2,1,1024);if(path.count<size_t(n)*3)return luaL_argerror(l,2,"path buffer too short");float head=num(l,3,0,4096);int length=integer(l,4,1,1024);float threshold=num(l,5,0,1);size_t glyphCount;const char* glyphs=luaL_checklstring(l,6,&glyphCount);if(glyphCount!=4)return luaL_argerror(l,6,"four ramp glyphs required");for(unsigned i=0;i<4;i++)if(glyphs[i]<32||glyphs[i]>126)return luaL_argerror(l,6,"ASCII ramp required");float a=num(l,7,0,1),b=num(l,8,a,1),c=num(l,9,b,1);ecube::Vec from{num(l,10,0,255),num(l,11,0,255),num(l,12,0,255)},delta{num(l,13,-255,255),num(l,14,-255,255),num(l,15,-255,255)},exponent{num(l,16,0,4),num(l,17,0,4),num(l,18,0,4)};float brightness=num(l,19,0,4);auto& r=s.grid(l);int64_t start=esp_timer_get_time();int first=int(head)-length;if(first<0)first=0;int last=int(head);if(last>=n)last=n-1;float inv=1.f/length;
  for(int i=first;i<=last;i++){float v=ecube::clamp(1-(head-i)*inv,0,1);if(v<=threshold)continue;const float* p=path.data()+3*i;if(fabsf(p[0])>100||fabsf(p[1])>100||fabsf(p[2])>100)return luaL_error(l,"path vertex outside range");float k=curvePow(v,brightness);int rr=int(ecube::clamp((from.x+delta.x*curvePow(v,exponent.x))*k,0,255)),gg=int(ecube::clamp((from.y+delta.y*curvePow(v,exponent.y))*k,0,255)),bb=int(ecube::clamp((from.z+delta.z*curvePow(v,exponent.z))*k,0,255));r.point({p[0],p[1],p[2]},glyphs[v>c?3:v>b?2:v>a?1:0],ecube::color(rr,gg,bb));}s.particleUs+=uint32_t(esp_timer_get_time()-start);return 0;}
 // Immutable/persistent geometry records in the capped Lua allocator. The
 // script owns geometry, color, reveal and animation parameters; native code
 // handles a batch with one binding call and one projection per vertex.
 struct CloudPoint {ecube::Vec pos;float reveal;int16_t sinPhase,cosPhase;uint8_t glyph,r,g,b;};
 struct Cloud {unsigned count;CloudPoint* data(){return reinterpret_cast<CloudPoint*>(this+1);}};
 static Cloud& cloudAt(lua_State* l){return *static_cast<Cloud*>(luaL_checkudata(l,1,"ecube.point_cloud"));}
 static int cloudNew(lua_State* l){call(l);int n=integer(l,1,1,512);auto* b=static_cast<Cloud*>(lua_newuserdatauv(l,sizeof(Cloud)+n*sizeof(CloudPoint),0));b->count=n;memset(b->data(),0,n*sizeof(CloudPoint));luaL_getmetatable(l,"ecube.point_cloud");lua_setmetatable(l,-2);return 1;}
 static int cloudSet(lua_State* l){call(l);auto& b=cloudAt(l);int i=integer(l,2,1,int(b.count))-1;CloudPoint q{};q.pos=vec(l,3);q.reveal=num(l,6,0,1);q.glyph=glyph(l,7);q.r=integer(l,8,0,255);q.g=integer(l,9,0,255);q.b=integer(l,10,0,255);if(lua_gettop(l)>=11){float ph=num(l,11,-1000,1000);q.sinPhase=int16_t(sinf(ph)*32767);q.cosPhase=int16_t(cosf(ph)*32767);}b.data()[i]=q;return 0;}
 static int cloudDraw(lua_State* l){auto& s=call(l);auto& b=cloudAt(l);float reveal=num(l,2,0,1);ecube::Vec sc{num(l,3,0,10),num(l,4,0,10),num(l,5,0,10)};float bias=num(l,6,0,100),phase=lua_gettop(l)>=7?num(l,7,-1000,1000):0,amp=lua_gettop(l)>=8?num(l,8,0,1):0,base=lua_gettop(l)>=9?num(l,9,0,1):1;int mask=lua_gettop(l)>=10?integer(l,10,0,7):7;auto& r=s.grid(l);int64_t started=esp_timer_get_time();float ss=amp?sinf(phase)/32767.f:0,cs=amp?cosf(phase)/32767.f:0;
  for(unsigned i=0;i<b.count;i++){const auto& q=b.data()[i];if(!q.glyph||q.reveal>reveal)continue;auto p=r.projectFast(r.world({q.pos.x*sc.x,q.pos.y*sc.y,q.pos.z*sc.z}));++r.points;if(r.occluded(p,bias))continue;float k=(q.sinPhase||q.cosPhase)?ecube::clamp(base+amp*(ss*q.cosPhase+cs*q.sinPhase),0,1):1;uint16_t c=ecube::color(mask&1?int(q.r*k):q.r,mask&2?int(q.g*k):q.g,mask&4?int(q.b*k):q.b);r.pixel(int(p.x),int(p.y),p.q+bias,q.glyph,c);}s.cloudUs+=uint32_t(esp_timer_get_time()-started);return 0;}
 struct IndexedFace{uint16_t a,b,c,color;uint8_t glyph,cull;};
 struct IndexedMesh{unsigned vertices,faces;ecube::Vec* v(){return reinterpret_cast<ecube::Vec*>(this+1);}IndexedFace* f(){return reinterpret_cast<IndexedFace*>(v()+vertices);}};
 static IndexedMesh& indexedAt(lua_State* l){return *static_cast<IndexedMesh*>(luaL_checkudata(l,1,"ecube.indexed_mesh"));}
 static int indexedNew(lua_State* l){call(l);int nv=integer(l,1,3,128),nf=integer(l,2,1,256);auto* m=static_cast<IndexedMesh*>(lua_newuserdatauv(l,sizeof(IndexedMesh)+nv*sizeof(ecube::Vec)+nf*sizeof(IndexedFace),0));m->vertices=nv;m->faces=nf;memset(m->v(),0,nv*sizeof(ecube::Vec)+nf*sizeof(IndexedFace));luaL_getmetatable(l,"ecube.indexed_mesh");lua_setmetatable(l,-2);return 1;}
 static int indexedVertex(lua_State* l){call(l);auto& m=indexedAt(l);int i=integer(l,2,1,m.vertices)-1;m.v()[i]=vec(l,3);return 0;}
 static int indexedFace(lua_State* l){call(l);auto& m=indexedAt(l);int i=integer(l,2,1,m.faces)-1;IndexedFace f{};f.a=integer(l,3,1,m.vertices)-1;f.b=integer(l,4,1,m.vertices)-1;f.c=integer(l,5,1,m.vertices)-1;f.glyph=glyph(l,6);f.color=col(l,7);f.cull=lua_toboolean(l,10)?1:0;if(lua_gettop(l)>=11){f.color=integer(l,11,1,256)-1;f.cull|=2;}m.f()[i]=f;return 0;}
 static int indexedDraw(lua_State* l){auto& s=call(l);auto& m=indexedAt(l);auto p=vec(l,2);ecube::Vec sc{num(l,5,0,10),num(l,6,0,10),num(l,7,0,10)};FloatBuffer* palette=lua_gettop(l)>=8?&bufferAt(l,8):nullptr;
  // Validate the material table once per draw. The same mesh can be instanced
  // with different colors, without cloning vertex/index storage.
  if(palette){if(palette->count>256)return luaL_argerror(l,8,"palette limited to 256 RGB565 colors");for(unsigned i=0;i<palette->count;i++){float c=palette->data()[i];if(c<0||c>65535||floorf(c)!=c)return luaL_argerror(l,8,"palette entries must be RGB565 integers");}}
  auto& r=s.grid(l);if(r.saturated)return 0;int64_t started=esp_timer_get_time();if(!s.indexedScratch){s.indexedScratch=new(std::nothrow) IndexedScratch;if(!s.indexedScratch)return luaL_error(l,"indexed mesh scratch allocation failed");}auto* v=s.indexedScratch->v;auto* q=s.indexedScratch->q;
  for(unsigned i=0;i<m.vertices;i++){auto a=m.v()[i];v[i]=r.world({p.x+a.x*sc.x,p.y+a.y*sc.y,p.z+a.z*sc.z});q[i]=r.projectFast(v[i]);}
  for(unsigned i=0;i<m.faces&&!r.saturated;i++){auto f=m.f()[i];if(!f.glyph)continue;auto a=q[f.a],b=q[f.b],d=q[f.c];if(a.q<=0||b.q<=0||d.q<=0){++r.culled;continue;}if((f.cull&1)&&(b.x-a.x)*(d.y-a.y)-(b.y-a.y)*(d.x-a.x)<=0){++r.culled;continue;}uint16_t material=f.color;if(f.cull&2){if(!palette||f.color>=palette->count)return luaL_error(l,"indexed mesh material palette missing or too short");material=uint16_t(palette->data()[f.color]);}r.projectedTriangle(a,b,d,f.glyph,r.triangleColor(v[f.a],v[f.b],v[f.c],material));}s.indexedUs+=uint32_t(esp_timer_get_time()-started);return 0;}
 static int model(lua_State* l){auto& s=call(l);auto m=ecube::Matrix::trs(vec(l,1),vec(l,4),num(l,7,0,10));if(!m.valid())return luaL_error(l,"invalid model matrix");s.grid(l).setModel(m);return 0;}
 static int resetModel(lua_State* l){auto& s=call(l);s.grid(l).resetModel();return 0;}
 static int mesh(lua_State* l){auto& s=call(l);auto& b=bufferAt(l);int n=integer(l,2,1,455);if(size_t(n)*9>b.count)return luaL_argerror(l,2,"buffer too short for triangle count");auto g=glyph(l,3);auto c=col(l,4);auto& r=s.grid(l);const float* v=b.data();for(int i=0;i<n*9;i++)if(fabsf(v[i])>100)return luaL_error(l,"mesh vertex outside engine range");for(int i=0;i<n;i++,v+=9)r.triangle({v[0],v[1],v[2]},{v[3],v[4],v[5]},{v[6],v[7],v[8]},g,c);return 0;}
 static int polyline(lua_State* l){auto& s=call(l);auto& b=bufferAt(l);int n=integer(l,2,2,512);if(size_t(n)*3>b.count)return luaL_argerror(l,2,"buffer too short for point count");auto g=glyph(l,3);auto c=col(l,4);auto& r=s.grid(l);const float* v=b.data();for(int i=0;i<n*3;i++)if(fabsf(v[i])>100)return luaL_error(l,"polyline vertex outside engine range");for(int i=1;i<n;i++,v+=3)r.line({v[0],v[1],v[2]},{v[3],v[4],v[5]},g,c);return 0;}
 static int drawGlyph(lua_State* l){auto& s=call(l);if(s.capture)return luaL_error(l,"glyph is not supported in group_record");if(s.count>=MAX_GLYPHS)return luaL_error(l,"glyph limit exceeded");Glyph g;g.x=int(num(l,1,-512,512));g.y=int(num(l,2,-512,512));g.w=integer(l,3,1,240);g.h=integer(l,4,1,240);g.c=glyph(l,5);g.color=col(l,6);g.mirror=lua_toboolean(l,9);g.angle=num(l,10,-7,7);if(!s.glyphs){s.glyphs=new(std::nothrow) GlyphFrame;if(!s.glyphs)return luaL_error(l,"glyph allocation failed");}s.glyphs->live[s.count++]=g;return 0;}
 static int light(lua_State* l){auto& s=call(l);s.grid(l).light(vec(l,1),num(l,4,0,1));return 0;}
 static int node(lua_State* l){auto& s=call(l);int k=integer(l,1,0,3),parent=integer(l,2,0,ecube::SceneGraph::MAX_NODES);auto dims=vec(l,3);if(dims.x<0||dims.y<0||dims.z<0)return luaL_error(l,"negative node dimensions");auto g=glyph(l,6);auto c=col(l,7);int sides=integer(l,10,3,64);if(!s.graph){s.graph=new(std::nothrow) ecube::SceneGraph;if(!s.graph)return luaL_error(l,"scene graph allocation failed");}int id=s.graph->add(ecube::SceneGraph::Kind(k),parent,dims,g,c,sides);if(!id)return luaL_error(l,"invalid parent or node limit exceeded");lua_pushinteger(l,id);return 1;}
 static ecube::SceneGraph::Node& findNode(lua_State* l,LuaAnimation& s){int id=integer(l,1,1,ecube::SceneGraph::MAX_NODES);auto* n=s.graph?s.graph->get(id):nullptr;if(!n)luaL_argerror(l,1,"unknown node");return *n;}
 // An asset may be shared by many nodes. Registry references keep its Lua
 // userdata alive even if the script drops its original handle. Nodes live
 // until VM close, so references are reclaimed together with the VM.
 static int nodeGroup(lua_State* l){auto& s=call(l);if(!s.building||s.capture)return luaL_error(l,"node_group requires init");int parent=integer(l,1,0,ecube::SceneGraph::MAX_NODES);auto& asset=groupAt(l,2);if(!s.graph){s.graph=new(std::nothrow) ecube::SceneGraph;if(!s.graph)return luaL_error(l,"scene graph allocation failed");}int id=s.graph->add(ecube::SceneGraph::ASSET,parent,{0,0,0},0,0,3);if(!id)return luaL_error(l,"invalid parent or node limit exceeded");lua_pushvalue(l,2);luaL_ref(l,LUA_REGISTRYINDEX);s.graph->get(id)->asset=&asset;lua_pushinteger(l,id);return 1;}
 static int transform(lua_State* l){auto& s=call(l);auto& n=findNode(l,s);auto p=vec(l,2),r=vec(l,5);float sc=num(l,8,0,10);if(n.position.x!=p.x||n.position.y!=p.y||n.position.z!=p.z||n.rotation.x!=r.x||n.rotation.y!=r.y||n.rotation.z!=r.z||n.scale!=sc){n.position=p;n.rotation=r;n.scale=sc;s.graph->markDirty(integer(l,1,1,ecube::SceneGraph::MAX_NODES));}return 0;}
 static int visibility(lua_State* l){auto& s=call(l);auto& n=findNode(l,s);bool v=lua_toboolean(l,2);if(v!=n.visible){n.visible=v;s.graph->markDirty(integer(l,1,1,ecube::SceneGraph::MAX_NODES));}return 0;}
 static int nodeMaterial(lua_State* l){auto& s=call(l);auto& n=findNode(l,s);if(n.kind==ecube::SceneGraph::GROUP||n.kind==ecube::SceneGraph::ASSET)return luaL_error(l,"material requires primitive node");auto g=glyph(l,2);auto c=col(l,3);n.glyph=g;n.color=c;return 0;}
 static int drawScene(lua_State* l){auto& s=call(l);if(s.graph){auto& r=s.grid(l);int64_t start=esp_timer_get_time();s.graph->draw(r,[&](const void* asset){return asset&&s.replayGroup(r,*static_cast<const DrawGroup*>(asset));});s.retainedUs+=uint32_t(esp_timer_get_time()-start);if(s.timedOut)return luaL_error(l,"retained scene deadline exceeded");}return 0;}
 static int emitter(lua_State* l){auto& s=call(l);int id=0;while(id<4&&s.emitters[id])++id;if(id==4)return luaL_error(l,"emitter limit exceeded");int n=integer(l,1,1,128);auto o=vec(l,2),v=vec(l,5),spread=vec(l,8);float life=num(l,11,.1,60);auto g=glyph(l,12);auto c=col(l,13);if(spread.x<0||spread.y<0||spread.z<0)return luaL_error(l,"negative particle spread");auto* e=new(std::nothrow) ecube::Emitter;if(!e)return luaL_error(l,"emitter allocation failed");s.emitters[id]=e;if(!e->begin(n,o,v,spread,life,g,c,uint32_t(esp_timer_get_time())+id+1))return luaL_error(l,"particle allocation failed");lua_pushinteger(l,id+1);return 1;}
 static ecube::Emitter& findEmitter(lua_State* l,LuaAnimation& s){int id=integer(l,1,1,4)-1;if(!s.emitters[id])luaL_argerror(l,1,"unknown emitter");return *s.emitters[id];}
 static int particles(lua_State* l){auto& s=call(l);auto& e=findEmitter(l,s);e.draw(s.grid(l),num(l,2,0,.1),num(l,3,0,1));return 0;}
 static int emitterOrigin(lua_State* l){auto& s=call(l);findEmitter(l,s).origin=vec(l,2);return 0;}
 static int noise(lua_State* l){call(l);lua_pushnumber(l,ecube::noise(num(l,1),num(l,2),num(l,3)));return 1;}
 static int capsuleHit(lua_State* l){call(l);float ax=num(l,1,-512,512),ay=num(l,2,-512,512),bx=num(l,3,-512,512),by=num(l,4,-512,512),px=num(l,5,-512,512),py=num(l,6,-512,512);float r0=num(l,7,0,120),r1=num(l,8,0,120),r=num(l,9,0,120),vx=bx-ax,vy=by-ay;float u=ecube::clamp(((px-ax)*vx+(py-ay)*vy)/fmaxf(.0001f,vx*vx+vy*vy),0,1);float dx=px-ax-u*vx,dy=py-ay-u*vy,reach=r0+(r1-r0)*u+r;lua_pushboolean(l,dx*dx+dy*dy<=reach*reach);return 1;}
 static int tilt(lua_State* l){lua_pushnumber(l,tiltMilli.load(std::memory_order_relaxed)*.001);return 1;}
 static int bootstrap(lua_State* l){luaL_requiref(l,"_G",luaopen_base,1);lua_pop(l,1);luaL_requiref(l,"math",luaopen_math,1);lua_pop(l,1);luaL_requiref(l,"table",luaopen_table,1);lua_pop(l,1);
  for(const char* n:{"dofile","loadfile","load","collectgarbage","pcall","xpcall","print","warn","setmetatable","getmetatable","rawset","rawget"}){lua_pushnil(l);lua_setglobal(l,n);}
  if(luaL_newmetatable(l,"ecube.float_buffer")){lua_pushcfunction(l,bufferGet);lua_setfield(l,-2,"__index");lua_pushcfunction(l,bufferSet);lua_setfield(l,-2,"__newindex");lua_pushboolean(l,0);lua_setfield(l,-2,"__metatable");}lua_pop(l,1);
  for(const char* name:{"ecube.point_cloud","ecube.indexed_mesh","ecube.stamp","ecube.draw_group","ecube.screen_field"}){luaL_newmetatable(l,name);lua_pushboolean(l,0);lua_setfield(l,-2,"__metatable");lua_pop(l,1);}
  const luaL_Reg api[]={{"path_tail",pathTail},{"group_record",groupRecord},{"group_draw",groupDraw},{"group_instances",groupInstances},{"node_group",nodeGroup},{"node_material",nodeMaterial},{"screen_field_new",screenNew},{"screen_field_set",screenSet},{"screen_field_draw",screenDraw},{"fall_draw",fallDraw},{"stamp_new",stampNew},{"stamp_set",stampSet},{"stamp_draw",stampDraw},{"heightfield",heightfield},{"cloud_new",cloudNew},{"cloud_set",cloudSet},{"cloud_draw",cloudDraw},{"indexed_new",indexedNew},{"indexed_vertex",indexedVertex},{"indexed_face",indexedFace},{"indexed_draw",indexedDraw},{"pixel",pixel},{"rect",rect},{"camera",camera},{"point",point},{"line",line},{"triangle",tri},{"box",box},{"frustum",frustum},{"sphere",sphere},{"lathe",lathe},{"buffer",bufferNew},{"model",model},{"reset_model",resetModel},{"mesh",mesh},{"polyline",polyline},{"disc",disc},{"biased_point",biasedPoint},{"glyph",drawGlyph},{"light",light},{"node",node},{"transform",transform},{"visible",visibility},{"draw_scene",drawScene},{"emitter",emitter},{"particles",particles},{"emitter_origin",emitterOrigin},{"noise",noise},{"capsule_hit",capsuleHit},{"tilt",tilt},{nullptr,nullptr}};luaL_newlib(l,api);lua_setglobal(l,"engine");return 0;}
 static int invoke(lua_State* l,const char* name){lua_getglobal(l,name);if(!lua_isfunction(l,-1))return luaL_error(l,"missing function %s",name);lua_pushvalue(l,1);lua_call(l,1,0);return 0;}
 static int invokeInit(lua_State* l){return invoke(l,"init");}static int invokeUpdate(lua_State* l){return invoke(l,"update");}
 bool report(int rc){if(rc==LUA_OK)return true;const char* message=lua_type(L,-1)==LUA_TSTRING?lua_tostring(L,-1):"non-string error";
  // A system-heap allocation failure can be transient (e.g. Wi-Fi startup).
  // The deterministic VM quota remains a script failure; do not persist a
  // rejection solely because the device was temporarily short of RAM.
  transientFailure=(rc==LUA_ERRMEM&&allocatorFailed)||(message&&strstr(message,"allocation failed"));snprintf(errorText,sizeof errorText,"Lua %s: %s",luaSceneId(slot),message?message:"unknown error");Serial.println(errorText);lua_settop(L,0);return false;}
 bool run(const char* name,float dt,bool init=false){limit(init);building=name[0]=='i';int64_t start=esp_timer_get_time();lua_pushcfunction(L,name[0]=='i'?invokeInit:invokeUpdate);lua_pushnumber(L,dt);bool ok=report(lua_pcall(L,1,0,0));building=false;runtimeMs=(esp_timer_get_time()-start)*.001f;
  if(ok&&((raster&&raster->saturated)||esp_timer_get_time()>deadline)){timedOut=true;snprintf(errorText,sizeof errorText,"Lua %s: native frame work/deadline exceeded",luaSceneId(slot));Serial.println(errorText);ok=false;}
  // Incremental GC stays enabled. Persistent geometry prevents large per-frame
  // allocation bursts; only do an extra small GC step when a frame has headroom.
  if(ok&&!init&&runtimeMs<18.f&&bytes>VM_LIMIT*3/4){int64_t gcStart=esp_timer_get_time();lua_gc(L,LUA_GCSTEP,2);gcUs=uint32_t(esp_timer_get_time()-gcStart);runtimeMs+=gcUs*.001f;}
  return ok; }
 void closeVM(){capture=nullptr;if(L){lua_close(L);L=nullptr;}bytes=0;delete indexedScratch;indexedScratch=nullptr;delete graph;graph=nullptr;for(auto& e:emitters){delete e;e=nullptr;}}
 bool start(const char* src,size_t len){closeVM();clearFrame();if(raster){raster->camera(0,0,10,340,0);raster->light({.35f,.84f,-.41f},.62f);}transientFailure=allocatorFailed=false;L=lua_newstate(alloc,this);if(!L){transientFailure=true;Serial.println("Lua VM allocation failed; trying another source");return false;}*(LuaAnimation**)lua_getextraspace(L)=this;limit(true);lua_pushcfunction(L,bootstrap);if(!report(lua_pcall(L,0,0,0)))return false;if(!report(luaL_loadbufferx(L,src,len,luaSceneId(slot),"t")))return false;limit(true);if(!report(lua_pcall(L,0,0,0))||!run("init",0,true))return false;clearFrame();lua_gc(L,LUA_GCINC,150,200,10);return run("update",0,true);}
 public:
 explicit LuaAnimation(int s):slot(s){}~LuaAnimation()override{closeVM();delete raster;delete glyphs;}
 bool begin()override{for(int c=33;c<=126;c++){const uint8_t* src=glyphLevel0+(c-32)*18;for(int y=0;y<4;y++)for(int x=0;x<3;x++){int sum=0,mx=2-x;for(int sy=0;sy<7;sy++)for(int sx=0;sx<5;sx++){int wx=min((mx+1)*5,(sx+1)*3)-max(mx*5,sx*3),wy=min((y+1)*7,(sy+1)*4)-max(y*7,sy*4);if(wx>0&&wy>0)sum+=wx*wy*smoothglyph::coverage(src,sy*5+sx);}mask[c-33][y*3+x]=(sum+17)/35;}}
  return nextSource();}
 // Source order is stable for a scene instance. Recovery never retries a
 // failed source in the same instance and closes the VM before loading more data.
 enum SourceStage { LOCAL=0,LOCAL_PREVIOUS,REMOTE,REMOTE_PREVIOUS,SD_SOURCE,BUILTIN };
 void rejectSource(){if(transientFailure){Serial.println("Lua: temporary allocation failure; source retained for a later retry");return;}switch(sourceStage){case LOCAL:rejectOverrideVersion(slot,false);break;case LOCAL_PREVIOUS:rejectOverrideVersion(slot,true);break;case REMOTE:scriptRemoteReject(luaSceneId(slot),false);break;case REMOTE_PREVIOUS:scriptRemoteReject(luaSceneId(slot),true);break;default:break;}}
 bool nextSource(){closeVM();while(++sourceStage<=BUILTIN){
  String text;bool have=false;const char* label="";
  switch(sourceStage){case LOCAL:have=readOverrideVersion(slot,false,text);label="override";break;case LOCAL_PREVIOUS:have=readOverrideVersion(slot,true,text);label="previous override";break;case REMOTE:have=scriptRemoteRead(luaSceneId(slot),false,text);label="signed remote";break;case REMOTE_PREVIOUS:have=scriptRemoteRead(luaSceneId(slot),true,text);label="previous signed";break;case SD_SOURCE:have=readSD(slot,text);label="SD";break;case BUILTIN:break;}
  luaStorageRelease();lod=slow=fast=timeouts=0;if(raster)raster->lod=0;
  if(sourceStage==BUILTIN){const char* p=luaBuiltin(slot);if(*p&&start(p,strlen(p))){Serial.printf("Lua %s: built-in VM=%u bytes\n",luaSceneId(slot),unsigned(bytes));return true;}}
  else if(have){if(start(text.c_str(),text.length())){Serial.printf("Lua %s: %s, VM=%u bytes\n",luaSceneId(slot),label,unsigned(bytes));return true;}closeVM();rejectSource();Serial.println("Lua source rejected; trying fallback");}
 }
 closeVM();return false;}
 bool validate(const String& src){if(!start(src.c_str(),src.length()))return false;
  // Exercise nonzero dt and ordinary frame limits, not just a permissive init
  // frame. This is a smoke test; delayed failures are handled during playback.
  for(int i=0;i<8;i++){clearFrame();if(!run("update",.033f))return false;}return true;}
 bool frameReady()const override{return fresh;}
 bool healthy()const override{return !failed;}
 void update(float dt)override{
  if(failed){fresh=false;return;}clearFrame();if(raster)raster->lod=lod;
  if(run("update",ecube::clamp(dt,0,.1f))){fresh=true;timeouts=0;
   // Hysteresis: only lower the tessellation of sub-cell geometry under
   // sustained load. Return to requested detail after sustained headroom.
   if(runtimeMs>32.f){fast=0;if(++slow>=6&&lod<2){++lod;slow=0;}}
   else if(runtimeMs<22.f){slow=0;if(++fast>=90&&lod){--lod;fast=0;}}
   else{slow=fast=0;}return;
  }
  fresh=false;++dropped;
  if(timedOut&&++timeouts<=3){if(lod<2)++lod;slow=fast=0;Serial.printf("Lua recovery: %s dropped=%u LOD=%u attempt=%u/3\n",luaSceneId(slot),dropped,lod,timeouts);return;}
  // Never publish a partially rendered frame. Try the next trusted source
  // once per source stage, then let the main core move to a usable scene.
  closeVM();rejectSource();
  if(nextSource()){fresh=true;timeouts=0;slow=fast=0;return;}
  failed=true;closeVM();Serial.printf("Lua %s: exhausted sources, switching scene\n",luaSceneId(slot));
 }
 void snapshot()override{lastVM=bytes;lastProfile.calls=calls;lastProfile.lod=lod;lastProfile.dropped=dropped;lastProfile.peakVM=peakVM;lastProfile.updateMs=runtimeMs;lastProfile.surfaceMs=surfaceUs*.001f;lastProfile.indexedMs=indexedUs*.001f;lastProfile.cloudMs=cloudUs*.001f;lastProfile.screenMs=screenUs*.001f;lastProfile.retainedMs=retainedUs*.001f;lastProfile.particleMs=particleUs*.001f;lastProfile.immediateMs=immediateUs*.001f;lastProfile.gcMs=gcUs*.001f;lastProfile.retainedOps=retainedOps;lastProfile.otherMs=ecube::hi(0.f,runtimeMs-(surfaceUs+indexedUs+cloudUs+screenUs+retainedUs+particleUs+immediateUs+gcUs)*.001f);if(raster){lastProfile.triangles=raster->budget;lastProfile.rasterized=raster->rasterized;lastProfile.culled=raster->culled;lastProfile.cellTests=raster->cellTests;lastProfile.points=raster->points;}else{lastProfile.triangles=lastProfile.rasterized=lastProfile.culled=lastProfile.cellTests=lastProfile.points=0;}if(!fresh)return;if(raster)raster->snapshot();visibleRaster=raster;viewCount=count;if(glyphs&&count)memcpy(glyphs->view,glyphs->live,count*sizeof(Glyph));visibleGlyphs=glyphs;}
 void renderStrip(uint16_t* out,int y)override{memset(out,0,LCD_W*STRIP*2);if(visibleRaster)for(int row=y/4;row<ecube::H&&row*4<y+STRIP;row++)for(int x=0;x<ecube::W;x++){const auto& c=visibleRaster->view[row*ecube::W+x];if(c.glyph<33||c.glyph>126)continue;const uint8_t* a=mask[c.glyph-33];for(int dy=0;dy<4;dy++)for(int dx=0;dx<3;dx++)out[(row*4-y+dy)*LCD_W+(ecube::W-1-x)*3+dx]=smoothglyph::blend(0,c.color,a[dy*3+dx]);}for(unsigned i=0;i<viewCount;i++){const auto& g=visibleGlyphs->view[i];smoothglyph::drawRotated(out,y,LCD_W-g.x-g.w,g.y,g.w,g.h,g.c,g.color,g.mirror,-g.angle);}}
};
}
Animation* makeRain(){return new(std::nothrow) LuaAnimation(0);}Animation* makeAquarium(){return new(std::nothrow) LuaAnimation(1);}Animation* makeChristmas(){return new(std::nothrow) LuaAnimation(2);}Animation* makeSnowGlobe(){return new(std::nothrow) LuaAnimation(3);}Animation* makeSantaSleigh(){return new(std::nothrow) LuaAnimation(4);}

Animation* makeLuaScene(int slot){return slotOK(slot)?new(std::nothrow) LuaAnimation(slot):nullptr;}
bool luaValidateSource(const String& src){if(!src.length()||src.length()>LUA_SCRIPT_MAX)return false;LuaAnimation* a=new(std::nothrow) LuaAnimation(0);if(!a)return false;bool ok=a->validate(src);delete a;return ok;}
