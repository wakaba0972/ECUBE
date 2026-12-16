#include "OtaResume.h"
#include "OtaSafety.h"
#include "Settings.h"
#include "AppIds.h"
#include "Version.h"
#include <Arduino.h>
#include <esp_ota_ops.h>
#include <nvs.h>
#include <cstring>
#include <atomic>
namespace {
constexpr char NS[]="ecube-ota", KEY[]="resume1";
constexpr uint32_t MAGIC=0x45435232u;
struct ResumeRecord {uint32_t magic,build,address;uint32_t menu;char id[APP_ID_CAP];};
static_assert(sizeof(ResumeRecord)==48,"resume layout");
std::atomic<int> requestedScene{-1};
bool valid(const ResumeRecord& r){return r.magic==MAGIC&&r.build>=65&&r.build<=2147483647u&&(r.address==0x10000u||r.address==0x1f0000u)&&r.menu<=1&&r.id[0]!=0&&memchr(r.id,0,sizeof r.id)!=nullptr;}
esp_err_t read(ResumeRecord& r){
 nvs_handle_t h;esp_err_t rc=nvs_open(NS,NVS_READONLY,&h);if(rc!=ESP_OK)return rc;
 size_t n=sizeof r;rc=nvs_get_blob(h,KEY,&r,&n);nvs_close(h);
 if(rc==ESP_OK&&(n!=sizeof r||!valid(r)))return ESP_FAIL;
 return rc;
}
}
void otaResumeSetScene(int scene){requestedScene.store(scene>=0&&scene<=2*APP_ID_COUNT-1?scene:-1);}
bool otaResumeClear(){
 nvs_handle_t h;esp_err_t rc=nvs_open(NS,NVS_READWRITE,&h);if(rc!=ESP_OK)return false;
 rc=nvs_erase_key(h,KEY);if(rc==ESP_ERR_NVS_NOT_FOUND)rc=ESP_OK;else if(rc==ESP_OK)rc=nvs_commit(h);
 nvs_close(h);ResumeRecord check{};return rc==ESP_OK&&read(check)==ESP_ERR_NVS_NOT_FOUND;
}
bool otaResumeStage(uint32_t build,uint32_t address){
 int scene=requestedScene.load();if(scene<0)return otaResumeClear();
 ResumeRecord r{MAGIC,build,address,uint32_t(scene>=APP_ID_COUNT),{}};
 std::strcpy(r.id,appIds[scene%APP_ID_COUNT]);if(!valid(r))return false;
 nvs_handle_t h;if(nvs_open(NS,NVS_READWRITE,&h)!=ESP_OK)return false;
 esp_err_t rc=nvs_set_blob(h,KEY,&r,sizeof r);if(rc==ESP_OK)rc=nvs_commit(h);nvs_close(h);
 ResumeRecord check{};bool ok=rc==ESP_OK&&read(check)==ESP_OK&&!memcmp(&r,&check,sizeof r);
 if(ok)Serial.printf("OTA resume staged: id=%s menu=%lu build=%lu slot=0x%lx\n",r.id,(unsigned long)r.menu,(unsigned long)build,(unsigned long)address);
 return ok;
}
int otaResumeBootScene(){
 ResumeRecord r{};esp_err_t rc=read(r);if(rc==ESP_ERR_NVS_NOT_FOUND)return -1;
 const auto* running=esp_ota_get_running_partition();
 if(rc!=ESP_OK||!running||r.build!=ECUBE_BUILD||r.address!=running->address||!otaSafetyResumeEligible()){
  Serial.println("OTA resume: stale or invalid handoff ignored");if(!otaResumeClear())Serial.println("OTA resume: clear failed");return -1;
 }
 int scene=resolveAppScene(r.id,r.menu!=0,appIds,APP_ID_COUNT);
 if(scene<0){Serial.printf("OTA resume: app removed (%s), opening menu\n",r.id);if(!otaResumeClear())Serial.println("OTA resume: clear failed");return APP_ID_COUNT+settingsFirstApp();}
 Serial.printf("OTA resume pending: id=%s menu=%lu\n",r.id,(unsigned long)r.menu);return scene;
}
