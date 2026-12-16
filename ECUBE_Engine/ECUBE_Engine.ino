#include "Animation.h"
#include "Config.h"
#include "Settings.h"
#include "Version.h"
#include "OTA.h"
#include "OtaSafety.h"
#include "AutoCycle.h"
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
Animation* active=nullptr; int indexNow=0; uint32_t cycleStarted=0;
SemaphoreHandle_t go,done; float stepDt; uint32_t updateUs,prevUs,windowUs,frames,sumUpdate,sumDraw;
void worker(void*){for(;;){xSemaphoreTake(go,portMAX_DELAY);uint32_t t=micros();active->update(stepDt);updateUs=micros()-t;xSemaphoreGive(done);}}
// Only called by loop owner, after worker and display have both completed.
void selectAnimation(int i){delete active;active=nullptr;indexNow=(i+COUNT)%COUNT;for(int n=0;n<COUNT;++n){active=registry[indexNow].factory();if(active&&active->begin())break;delete active;active=nullptr;Serial.println("Animation allocation failed; trying next");indexNow=settingsNext(indexNow,1);}if(!active){Serial.println("No animation fits RAM");return;}active->snapshot();cycleStarted=millis();prevUs=windowUs=micros();frames=sumUpdate=sumDraw=0;Serial.printf("Scene: %s | heap=%u largest=%u\n",registry[indexNow].name,(unsigned)ESP.getFreeHeap(),(unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));}
// Repeat every hold interval; diagonal tilts cancel the entire pending hold.
int tiltInput(){
  static int candidate=0;
  static uint32_t start=0;
  float pitch=0,roll=0;
  if(!aquariumIMUPoll(pitch,roll) || fabsf(roll)>NAV_MAX_ROLL_DEG){candidate=0;return 0;}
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
  otaSafetyBoot();
  displayBegin();
  const uint16_t ok=rgb(100,255,150),warn=rgb(255,180,70),white=rgb(220,220,220);
  bootLine("ECUBE Engine v" ECUBE_VERSION,white);
  bootLine("[ OK ] ST7789 / SPI DMA",ok);
  aquariumIMUBegin();
  bool imu=aquariumIMUReady();
  bootLine(imu?"[ OK ] MPU6050 / I2C":"[WARN] IMU unavailable",imu?ok:warn);
  bool saved=settingsLoad();
  settingsApplyPower();
  bootLine(saved?"[ OK ] NVS settings":"[INFO] Factory defaults",saved?ok:white);
  settingsBootCheck();
  if(BUTTON_GPIO>=0)pinMode(BUTTON_GPIO,BUTTON_INTERNAL_PULL?(BUTTON_ACTIVE_LOW?INPUT_PULLUP:INPUT_PULLDOWN):INPUT);
  go=xSemaphoreCreateBinary();done=xSemaphoreCreateBinary();
  if(!go||!done||xTaskCreatePinnedToCore(worker,"anim",8192,nullptr,1,nullptr,1-xPortGetCoreID())!=pdPASS){bootLine("[FAIL] Animation worker",rgb(255,80,80));while(true)delay(1000);}
  bootLine("[ OK ] Dual core worker",ok);
  bootLine(imu?"[ OK ] Tilt navigation":"[WARN] Use serial n/p",imu?ok:warn);
  settingsRadioOff();
  Serial.println("WiFi off for animation playback");
  bootLine(otaSafetyRecovery()?"[WARN] OTA safe mode":"[ OK ] Engine ready",otaSafetyRecovery()?warn:ok);
  delay(3000);
  bootSignature();
  Serial.println("n=next, p=previous; front/back tilt 35 deg for 1.5 s (repeat), roll <= 15 deg");
  selectAnimation(otaSafetyRecovery()?0:settingsDefault());
}
void loop(){
 static bool suspended=false;static int lastProgress=-2;
 bool leave=settingsService();
 if(suspended){
  if(!settingsNetworkBusy()){suspended=false;lastProgress=-2;selectAnimation(indexNow);}
  else {int p=max(0,otaProgress());if(p!=lastProgress){otaBootProgress(p);lastProgress=p;}delay(20);return;}
 }
 if(settingsInstallRequested()&&indexNow!=SETTINGS_SCENE){
  delete active;active=nullptr;suspended=true;lastProgress=0;
  otaBootProgress(0);settingsInstallReady();delay(10);return;
 }
 int tilt=tiltInput();int change=input();if(!change)change=tilt;
 if(change&&!settingsNetworkBusy()&&!otaSafetyTrial())selectAnimation(settingsNext(indexNow,change));
 if(leave&&indexNow==SETTINGS_SCENE&&!settingsNetworkBusy())selectAnimation(settingsNext(indexNow,1));
 if(indexNow==SETTINGS_SCENE||settingsNetworkBusy()||otaSafetyTrial()||otaSafetyRecovery())cycleStarted=millis();
 else if(!change&&auto_cycle::due(settingsAutoplayMinutes(),millis(),cycleStarted))selectAnimation(settingsAutoplayNext(indexNow));
 settingsDailyCheck(indexNow==SETTINGS_SCENE);
 if(!active){delay(50);return;}if(indexNow==SETTINGS_SCENE){
  // No worker wakeups or continuous DMA on this static page.
  active->snapshot();if(settingsFrameDirty())displayFrame(*active);delay(10);return;
}uint32_t now=micros();stepDt=min(.1f,(now-prevUs)*1e-6f);prevUs=now;xSemaphoreGive(go);uint32_t t=micros();displayFrame(*active);sumDraw+=micros()-t;if(xSemaphoreTake(done,pdMS_TO_TICKS(5000))!=pdTRUE){Serial.println("Animation worker timeout; restarting safely");ESP.restart();return;}sumUpdate+=updateUs;active->snapshot();otaSafetyFrame();++frames;if(frames>=60){uint32_t elapsed=micros()-windowUs;Serial.printf("%s FPS=%.2f update=%.2fms draw=%.2fms heap=%u\n",registry[indexNow].name,frames*1e6f/elapsed,sumUpdate/(frames*1000.f),sumDraw/(frames*1000.f),(unsigned)ESP.getFreeHeap());frames=sumUpdate=sumDraw=0;windowUs=micros();}if(settingsLowHeat()){uint32_t elapsed=micros()-now;if(elapsed<LOW_HEAT_FRAME_US)delay((LOW_HEAT_FRAME_US-elapsed+999)/1000);}delay(1);}
