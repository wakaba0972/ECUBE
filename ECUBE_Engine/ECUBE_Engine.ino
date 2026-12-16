#include "Animation.h"
#include "LuaAnimation.h"
#include "ScriptCatalog.h"
#include "Config.h"
#include "Settings.h"
#include "Version.h"
#include "OTA.h"
#include <math.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
void displayBegin(); void displayFrame(Animation&); void otaBootProgress(int percent);
struct Entry {const char* name; Animation*(*factory)();};
const Entry registry[]={{"ASCII Rain",makeRain},{"ASCII Aquarium V2",makeAquarium},{"ASCII Christmas",makeChristmas},{"ASCII Snow Globe",makeSnowGlobe},{"ASCII Santa Sleigh",makeSantaSleigh},{"WiFi Settings",makeSettings}};
constexpr int COUNT=sizeof(registry)/sizeof(registry[0]);
static_assert(COUNT==SCENE_COUNT+1,"Scene registry mismatch");
const char* sceneLabel(int i){if(i>=0&&i<COUNT)return registry[i].name;const char* id=luaSceneId(i);return id?id:"Unknown";}
Animation* active=nullptr; int indexNow=0;
SemaphoreHandle_t go,done; float stepDt; uint32_t updateUs,prevUs,windowUs,frames,freshFrames,sumUpdate,sumDraw;
void worker(void*){for(;;){xSemaphoreTake(go,portMAX_DELAY);uint32_t t=micros();active->update(stepDt);updateUs=micros()-t;xSemaphoreGive(done);}}
// Only called by loop owner, after worker and display have both completed.
void selectAnimation(int i){delete active;active=nullptr;indexNow=(i==SETTINGS_SCENE||luaSceneValid(i))?i:settingsDefault();for(int n=0;n<COUNT+scriptExtraCount();++n){active=indexNow<COUNT?registry[indexNow].factory():makeLuaScene(indexNow);if(active&&active->begin())break;delete active;active=nullptr;Serial.println("Animation allocation failed; trying next");indexNow=settingsNext(indexNow,1);}if(!active){Serial.println("No animation fits RAM");return;}active->snapshot();prevUs=windowUs=micros();frames=freshFrames=sumUpdate=sumDraw=0;Serial.printf("Scene: %s | heap=%u largest=%u\n",sceneLabel(indexNow),(unsigned)ESP.getFreeHeap(),(unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));}
// Repeat every hold interval; diagonal tilts cancel the entire pending hold.
int tiltInput(){
  static int candidate=0;
  static uint32_t start=0;
  float pitch=0,roll=0;
  bool validTilt=aquariumIMUPoll(pitch,roll);
  luaEngineSetTilt(validTilt?roll:0);
  if(!validTilt || fabsf(roll)>NAV_MAX_ROLL_DEG){candidate=0;return 0;}
  int direction=pitch>=NAV_TILT_DEG?NAV_POSITIVE_CHANGE:pitch<=-NAV_TILT_DEG?-NAV_POSITIVE_CHANGE:0;
  uint32_t now=millis();
  if(direction==0){candidate=0;return 0;}
  if(direction!=candidate){candidate=direction;start=now;return 0;}
  if(now-start<NAV_HOLD_MS)return 0;
  start=now;
  Serial.printf("Pitch navigation: %.1f deg, roll %.1f deg -> %s\n",pitch,roll,direction>0?"next":"previous");
  return direction;
}
int input(){int change=0;while(Serial.available()){int c=Serial.read();if(c=='n'||c=='N')change=1;if(c=='p'||c=='P')change=-1;}if(BUTTON_GPIO>=0){static bool raw=false,stable=false;static uint32_t changed=0;bool pressed=digitalRead(BUTTON_GPIO)==(BUTTON_ACTIVE_LOW?LOW:HIGH);if(pressed!=raw){raw=pressed;changed=millis();}if(raw!=stable&&millis()-changed>=35){stable=raw;if(stable)change=1;}}return change;}
void setup(){
  Serial.begin(115200);delay(300);
  Serial.printf("BOOT reset reason=%d (brownout=%d panic=%d task_wdt=%d)\n", int(esp_reset_reason()), int(ESP_RST_BROWNOUT), int(ESP_RST_PANIC), int(ESP_RST_TASK_WDT));
  Serial.flush();
  displayBegin();
  const uint16_t ok=rgb(100,255,150),warn=rgb(255,180,70),white=rgb(220,220,220);
  bootLine("ECUBE Engine v" ECUBE_VERSION,white);
  Serial.println("Engine build: " ECUBE_BUILD_ID " | Lua API 4");
  bootLine("[ OK ] ST7789 / SPI DMA",ok);
  aquariumIMUBegin();
  bool imu=aquariumIMUReady();
  bootLine(imu?"[ OK ] MPU6050 / I2C":"[WARN] IMU unavailable",imu?ok:warn);
  bool saved=settingsLoad();
  settingsApplyPower();
  bootLine(saved?"[ OK ] NVS settings":"[INFO] Factory defaults",saved?ok:white);
  bool scriptStorage=luaStorageBegin();
  bootLine(scriptStorage?"[ OK ] Script storage":"[WARN] Script storage",scriptStorage?ok:warn);
  scriptCatalogLoad();
  settingsLoadExtra();
  settingsBootCheck();
  scriptCatalogLoad();
  if(BUTTON_GPIO>=0)pinMode(BUTTON_GPIO,BUTTON_INTERNAL_PULL?(BUTTON_ACTIVE_LOW?INPUT_PULLUP:INPUT_PULLDOWN):INPUT);
  go=xSemaphoreCreateBinary();done=xSemaphoreCreateBinary();
  if(!go||!done||xTaskCreatePinnedToCore(worker,"anim",12288,nullptr,1,nullptr,1-xPortGetCoreID())!=pdPASS){bootLine("[FAIL] Animation worker",rgb(255,80,80));while(true)delay(1000);}
  bootLine("[ OK ] Dual core worker",ok);
  bootLine(imu?"[ OK ] Tilt navigation":"[WARN] Use serial n/p",imu?ok:warn);
  settingsRadioOff();
  Serial.println("WiFi off for animation playback");
  bootLine("[ OK ] Engine ready",ok);
  delay(3000);
  bootSignature();
  Serial.println("n=next, p=previous; front/back tilt 35 deg for 1.5 s (repeat), roll <= 15 deg");
  selectAnimation(settingsDefault());
}
void loop(){
 static bool suspended=false;static int lastProgress=-2;static char suspendedId[21]={};
 bool leave=settingsService();
 if(suspended){
  if(!settingsNetworkBusy()){suspended=false;lastProgress=-2;int slot=luaSceneFind(suspendedId);selectAnimation(slot>=0?slot:settingsDefault());}
  else {int p=otaProgress();if(p!=lastProgress){otaBootProgress(p);lastProgress=p;}delay(20);return;}
 }
 if(settingsInstallRequested()&&indexNow!=SETTINGS_SCENE){
  const char* id=luaSceneId(indexNow);snprintf(suspendedId,sizeof suspendedId,"%s",id?id:"");delete active;active=nullptr;suspended=true;lastProgress=otaProgress();
  otaBootProgress(lastProgress);settingsInstallReady();delay(10);return;
 }
 int tilt=tiltInput();int change=input();if(!change)change=tilt;
 int launch=settingsTakeScriptLaunch();
 if(launch>=0&&indexNow==SETTINGS_SCENE&&!settingsNetworkBusy()){selectAnimation(launch);leave=false;change=0;}
 if(change&&!settingsNetworkBusy())selectAnimation(settingsNext(indexNow,change));
 if(leave&&indexNow==SETTINGS_SCENE&&!settingsNetworkBusy())selectAnimation(settingsNext(indexNow,1));
 settingsDailyCheck(indexNow==SETTINGS_SCENE);
 if(!active){delay(50);return;}if(indexNow==SETTINGS_SCENE){
  // No worker wakeups or continuous DMA on this static page.
  active->snapshot();if(settingsFrameDirty())displayFrame(*active);delay(10);return;
}uint32_t now=micros();stepDt=min(.1f,(now-prevUs)*1e-6f);prevUs=now;xSemaphoreGive(go);uint32_t t=micros();displayFrame(*active);sumDraw+=micros()-t;xSemaphoreTake(done,portMAX_DELAY);sumUpdate+=updateUs;active->snapshot();if(!active->healthy()&&!settingsNetworkBusy()){int next=settingsNext(indexNow,1);if(next==SETTINGS_SCENE)next=settingsNext(next,1);selectAnimation(next);return;}if(active->frameReady())++freshFrames;++frames;if(frames>=60){uint32_t elapsed=micros()-windowUs;Serial.printf("%s FPS=%.2f displayFPS=%.2f update=%.2fms draw=%.2fms heap=%u\n",sceneLabel(indexNow),freshFrames*1e6f/elapsed,frames*1e6f/elapsed,sumUpdate/(frames*1000.f),sumDraw/(frames*1000.f),(unsigned)ESP.getFreeHeap());luaFrameStats(freshFrames*1e6f/elapsed,sumUpdate/(frames*1000.f),sumDraw/(frames*1000.f));frames=freshFrames=sumUpdate=sumDraw=0;windowUs=micros();}if(settingsLowHeat()){uint32_t elapsed=micros()-now;if(elapsed<LOW_HEAT_FRAME_US)delay((LOW_HEAT_FRAME_US-elapsed+999)/1000);}delay(1);}
