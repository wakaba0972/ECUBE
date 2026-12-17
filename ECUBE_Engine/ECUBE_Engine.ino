#include "Animation.h"
#include "Config.h"
#include "Settings.h"
#include "Version.h"
#include "OTA.h"
#include "OtaSafety.h"
#include "OtaVerifyScreen.h"
#include "OtaResume.h"
#include "AppIds.h"
#include "AutoCycle.h"
#include "CoverFlow.h"
#include "Gesture.h"
#include <math.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
void displayBegin(); void displayFrame(Animation&); void otaBootProgress(int percent);
struct Entry {const char* name; Animation*(*factory)();};
#define ECUBE_ENTRY(id,name,factory) {name,factory},
const Entry registry[]={ECUBE_APPS(ECUBE_ENTRY)};
#undef ECUBE_ENTRY
constexpr int COUNT=sizeof(registry)/sizeof(registry[0]);
static_assert(COUNT==SCENE_COUNT+1,"Scene registry mismatch");
Animation* active=nullptr; int indexNow=0; int resumeScene=-1; uint32_t cycleStarted=0;
CoverFlow cover; Gesture gestures; bool menuOpen=false,menuDirty=false; uint32_t menuTick=0;
SemaphoreHandle_t go,done; float stepDt; uint32_t updateUs,prevUs,windowUs,frames,sumUpdate,sumDraw;
void worker(void*){for(;;){xSemaphoreTake(go,portMAX_DELAY);uint32_t t=micros();active->update(stepDt);updateUs=micros()-t;xSemaphoreGive(done);}}
// Only called by loop owner, after worker and display have both completed.
void selectAnimation(int i){bool fromMenu=menuOpen;menuOpen=false;gestures.reset();delete active;active=nullptr;if(fromMenu)settingsApplyPower();indexNow=(i+COUNT)%COUNT;for(int n=0;n<COUNT;++n){active=registry[indexNow].factory();if(active&&active->begin())break;delete active;active=nullptr;Serial.println("Animation allocation failed; trying next");indexNow=settingsNext(indexNow,1);}if(!active){Serial.println("No animation fits RAM");return;}active->snapshot();cycleStarted=millis();prevUs=windowUs=micros();frames=sumUpdate=sumDraw=0;Serial.printf("Scene: %s | heap=%u largest=%u\n",registry[indexNow].name,(unsigned)ESP.getFreeHeap(),(unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));}
// Menu is static storage and never runs alongside an app VM/worker.
void openMenu(int selected){
 delete active;active=nullptr;menuOpen=true;indexNow=selected;gestures.reset();
 settingsApplyMenuBrightness();cover.choose(indexNow,0);menuDirty=true;menuTick=millis();cycleStarted=millis();
 Serial.printf("Cover Flow: %s\n",registry[indexNow].name);
}
// Cover-only transition: no simultaneous app allocations, no full framebuffer.
void animateCover(bool opening){
 cover.choose(indexNow,0);
 const uint32_t start=millis();
 constexpr uint32_t duration=240;
 for(;;){
  float t=fminf(1.f,uint32_t(millis()-start)/float(duration));
  float eased=t*t*(3.f-2.f*t);
  cover.setZoom(opening?eased:1.f-eased);displayFrame(cover);
  if(t>=1.f)break;
  delay(1);
 }
 cover.setZoom(0);menuDirty=true;menuTick=millis();
}
void moveMenu(int delta){indexNow=settingsNext(indexNow,delta);cover.choose(indexNow,delta);menuDirty=true;}
void restoreScreen(int scene){if(scene>=COUNT)openMenu(scene-COUNT);else selectAnimation(scene);}
Gesture::Event input(){
 float pitch=0,roll=0;bool valid=aquariumIMUPoll(pitch,roll);
 auto event=gestures.poll(menuOpen,valid,pitch,roll,aquariumIMUYawRate(),millis(),!menuOpen&&active&&registry[indexNow].factory==makeGiftDog,!menuOpen&&active&&registry[indexNow].factory==makeSnowman,!menuOpen&&active&&registry[indexNow].factory==makeSantaSleigh);
 while(Serial.available()){
  int c=Serial.read();if(c=='n'||c=='N')event=Gesture::Right;else if(c=='p'||c=='P')event=Gesture::Left;
  else if(c=='e'||c=='E')event=Gesture::Enter;else if(c=='m'||c=='M')event=Gesture::Exit;
 }
 if(BUTTON_GPIO>=0){static bool raw=false,stable=false;static uint32_t changed=0;bool pressed=digitalRead(BUTTON_GPIO)==(BUTTON_ACTIVE_LOW?LOW:HIGH);if(pressed!=raw){raw=pressed;changed=millis();}if(raw!=stable&&millis()-changed>=35){stable=raw;if(stable)event=menuOpen?Gesture::Enter:Gesture::Exit;}}
 return event;
}
void setup(){
  Serial.begin(115200);delay(300);
  Serial.println("Engine build: 0.99-ecosystem-refinement");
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
  resumeScene=otaResumeBootScene();
  settingsBootCheck(resumeScene>=0);
  if(BUTTON_GPIO>=0)pinMode(BUTTON_GPIO,BUTTON_INTERNAL_PULL?(BUTTON_ACTIVE_LOW?INPUT_PULLUP:INPUT_PULLDOWN):INPUT);
  go=xSemaphoreCreateBinary();done=xSemaphoreCreateBinary();
  if(!go||!done||xTaskCreatePinnedToCore(worker,"anim",8192,nullptr,1,nullptr,1-xPortGetCoreID())!=pdPASS){bootLine("[FAIL] Animation worker",rgb(255,80,80));while(true)delay(1000);}
  bootLine("[ OK ] Dual core worker",ok);
  bootLine(imu?"[ OK ] Tilt navigation":"[WARN] Use serial n/p",imu?ok:warn);
  settingsRadioOff();
  Serial.println("WiFi off for animation playback");
  bootLine(otaSafetyRecovery()?"[WARN] OTA safe mode":"[ OK ] Engine ready",otaSafetyRecovery()?warn:ok);
  // Every boot, including a successful OTA reboot, completes the Linux-style
  // status screen and the full ECUBE signature before selecting any scene.
  // The OTA scene handoff must never bypass either startup screen.
  Serial.println("Startup: Linux-style status screen complete; holding before ECUBE title");
  delay(3000);
  Serial.println("Startup: ECUBE title animation begin");
  bootSignature();
  Serial.println("Startup: ECUBE title animation complete");
  Serial.println("Cover Flow: m=menu, n/p=browse, e=open; tilt forward 0.4 s to exit app");
  // Settings does not produce normal animation frames; keep the OTA health gate intact.
  // Ordinary startup always opens the launcher.
  const int normal=COUNT+settingsFirstApp();
  if(resumeScene<0&&otaSafetyTrial())resumeScene=normal;
  int initial=otaSafetyTrial()?settingsFirstApp():normal;
  if(resumeScene>=0&&!(otaSafetyTrial()&&resumeScene>=SETTINGS_SCENE)){
    initial=resumeScene;if(initial==SETTINGS_SCENE)settingsSkipNextAutoCheck();
  }else if(resumeScene>=SETTINGS_SCENE)Serial.println("OTA resume: menu/Settings after animation health check");
  Serial.printf("Startup target: %d (OTA resume=%d)\n",initial,resumeScene);
  restoreScreen(initial);
  if(resumeScene>=0&&!otaSafetyTrial()){
    if(!otaResumeClear())Serial.println("OTA resume: clear failed");
    resumeScene=-1;
  }
}
void loop(){
 static bool suspended=false;static int lastProgress=-2;
 // Consume the handoff only after the new firmware passes the existing health trial.
 if(resumeScene>=0&&!otaSafetyTrial()){
  if(!otaSafetyRecovery()&&(menuOpen?COUNT+indexNow:indexNow)!=resumeScene){
   if(resumeScene==SETTINGS_SCENE)settingsSkipNextAutoCheck();
   restoreScreen(resumeScene);
  }
  if(!otaResumeClear())Serial.println("OTA resume: clear failed");
  resumeScene=-1;
 }
 bool leave=settingsService();
 if(suspended){
  if(!settingsNetworkBusy()){suspended=false;lastProgress=-2;restoreScreen(menuOpen?COUNT+indexNow:indexNow);}
  else {int p=max(0,otaProgress());if(p!=lastProgress){otaBootProgress(p);lastProgress=p;}delay(20);return;}
 }
 if(settingsInstallRequested()&&(menuOpen||indexNow!=SETTINGS_SCENE)){
  delete active;active=nullptr;suspended=true;lastProgress=0;
  otaBootProgress(0);settingsInstallReady();delay(10);return;
 }
 auto event=input();
 if(settingsNavigationLocked()||otaSafetyTrial()){gestures.reset();event=Gesture::None;}
 if(event!=Gesture::None){
  if(menuOpen){if(event==Gesture::Left||event==Gesture::Right)moveMenu(event==Gesture::Right?1:-1);else if(event==Gesture::Enter){animateCover(true);selectAnimation(indexNow);}}
  else if(active&&event==Gesture::SnowTilt){active->tilt(gestures.snowAngle());}
  else if(event==Gesture::GiftThrow&&active){active->throwGift();}
  else if(event==Gesture::Pet&&active){active->pet();}
  else if(event==Gesture::Exit){openMenu(indexNow);animateCover(false);}
  else if(event==Gesture::Left||event==Gesture::Right){ // Serial navigation convenience; app tilt itself never switches.
   openMenu(indexNow);moveMenu(event==Gesture::Right?1:-1);
  }
 }
 if(leave&&!menuOpen&&indexNow==SETTINGS_SCENE&&!settingsNetworkBusy()){openMenu(indexNow);animateCover(false);}
 if(menuOpen||indexNow==SETTINGS_SCENE||settingsNetworkBusy()||otaSafetyTrial()||otaSafetyRecovery())cycleStarted=millis();
 else if(event==Gesture::None&&auto_cycle::due(settingsAutoplayMinutes(),millis(),cycleStarted))selectAnimation(settingsAutoplayNext(indexNow));
 settingsDailyCheck(menuOpen?COUNT+indexNow:indexNow);
 if(menuOpen){
  uint32_t now=millis();float dt=min(.1f,(now-menuTick)*.001f);menuTick=now;
  if(menuDirty||cover.moving()){cover.update(dt);displayFrame(cover);menuDirty=false;}delay(10);return;
 }
 if(!active){delay(50);return;}if(indexNow==SETTINGS_SCENE){
  // No worker wakeups or continuous DMA on this static page.
  active->snapshot();if(settingsFrameDirty())displayFrame(*active);delay(10);return;
}uint32_t now=micros();stepDt=min(.1f,(now-prevUs)*1e-6f);prevUs=now;xSemaphoreGive(go);uint32_t t=micros();if(otaSafetyTrial()){OtaVerifyScreen screen(*active,otaSafetyElapsed(),otaSafetyFrames());displayFrame(screen);}else displayFrame(*active);sumDraw+=micros()-t;if(xSemaphoreTake(done,pdMS_TO_TICKS(5000))!=pdTRUE){Serial.println("Animation worker timeout; restarting safely");ESP.restart();return;}sumUpdate+=updateUs;active->snapshot();otaSafetyFrame();
 ++frames;if(frames>=60){uint32_t elapsed=micros()-windowUs;Serial.printf("%s FPS=%.2f update=%.2fms draw=%.2fms heap=%u\n",registry[indexNow].name,frames*1e6f/elapsed,sumUpdate/(frames*1000.f),sumDraw/(frames*1000.f),(unsigned)ESP.getFreeHeap());frames=sumUpdate=sumDraw=0;windowUs=micros();}if(settingsLowHeat()){uint32_t elapsed=micros()-now;if(elapsed<LOW_HEAT_FRAME_US)delay((LOW_HEAT_FRAME_US-elapsed+999)/1000);}delay(1);}
