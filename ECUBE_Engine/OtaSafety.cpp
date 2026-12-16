#include "OtaSafety.h"
#include "OtaTrialPolicy.h"
#include "Version.h"
#include "Settings.h"
#include <esp_ota_ops.h>
#include <esp_timer.h>
#include <esp_system.h>
#include <nvs.h>
#include <cstring>
#include <atomic>
#include <sdkconfig.h>
// Arduino-ESP32 3.3.12 otherwise confirms PENDING_VERIFY before setup().
extern "C" bool verifyRollbackLater(void){return true;}
namespace {
using namespace ota_trial;
constexpr char NS[]="ecube-ota", KEY[]="trial1";
std::atomic<bool> trial{false}, recovery{false};
uint32_t started=0, frames=0;
bool nativePending=false, journalTrial=false;
esp_timer_handle_t deadline=nullptr;
bool read(Record& r){
 r=Record{};nvs_handle_t h;esp_err_t rc=nvs_open(NS,NVS_READONLY,&h);
 if(rc==ESP_ERR_NVS_NOT_FOUND)return true;
 if(rc!=ESP_OK)return false;
 size_t n=sizeof r;rc=nvs_get_blob(h,KEY,&r,&n);nvs_close(h);
 if(rc==ESP_ERR_NVS_NOT_FOUND){r=Record{};return true;}
 return rc==ESP_OK&&n==sizeof r&&valid(r);
}
bool write(const Record& r){
 if(!valid(r))return false;
 nvs_handle_t h;if(nvs_open(NS,NVS_READWRITE,&h)!=ESP_OK)return false;
 esp_err_t rc=nvs_set_blob(h,KEY,&r,sizeof r);if(rc==ESP_OK)rc=nvs_commit(h);nvs_close(h);
 Record check;return rc==ESP_OK&&read(check)&&!memcmp(&check,&r,sizeof r);
}
const esp_partition_t* findSlot(uint32_t address){
 if(!slot(address))return nullptr;
 auto* p=esp_partition_find_first(ESP_PARTITION_TYPE_APP,address==SLOT_A?ESP_PARTITION_SUBTYPE_APP_OTA_0:ESP_PARTITION_SUBTYPE_APP_OTA_1,nullptr);
 return p&&p->address==address&&p->size==0x1e0000?p:nullptr;
}
uint32_t runningAddress(){auto* p=esp_ota_get_running_partition();return p?p->address:0;}
bool previousIntact(const Record& r){
 const auto* p=findSlot(r.previous);uint8_t digest[32];
 return p&&p->address!=runningAddress()&&esp_partition_get_sha256(p,digest)==ESP_OK&&!memcmp(digest,r.previousDigest,32);
}
// Persist the rejected build before switching slots. Never boot an unverified arbitrary address.
bool selectPrevious(Record r){
 if(!previousIntact(r))return false;
 reject(r);if(!write(r))return false;
 if(nativePending&&esp_ota_check_rollback_is_possible()){esp_err_t native=esp_ota_mark_app_invalid_rollback_and_reboot();Serial.printf("OTA native rollback returned %s; trying verified slot\n",esp_err_to_name(native));}
 esp_err_t rc=esp_ota_set_boot_partition(findSlot(r.previous));
 if(rc!=ESP_OK){Serial.printf("OTA recovery: boot select failed %s\n",esp_err_to_name(rc));return false;}
 Serial.printf("OTA recovery: selected build %lu; rejected through %lu\n",(unsigned long)r.previousBuild,(unsigned long)r.rejected);return true;
}
void stopDeadline(){if(deadline){esp_timer_stop(deadline);esp_timer_delete(deadline);deadline=nullptr;}}
void deadlineCallback(void*){if(trial.load())esp_restart();}
bool armDeadline(){esp_timer_create_args_t args={};args.callback=deadlineCallback;args.name="ota-health";
 if(esp_timer_create(&args,&deadline)!=ESP_OK)return false;
 if(esp_timer_start_once(deadline,uint64_t(DEADLINE_MS)*1000)!=ESP_OK){stopDeadline();return false;}return true;}
void enterRecovery(const char* why){trial=false;stopDeadline();recovery=true;Serial.printf("OTA SAFE MODE: %s; automatic OTA disabled for this boot\n",why);}
void failTrial(const char* why){
 Serial.printf("OTA trial failed: %s\n",why);trial=false;stopDeadline();
 Record r;if(journalTrial&&read(r)&&r.target==runningAddress()&&r.targetBuild==ECUBE_BUILD&&selectPrevious(r)){esp_restart();return;}
 if(!journalTrial&&nativePending&&esp_ota_check_rollback_is_possible()){
  // Native-only trial (e.g. installed by a legacy updater) may not have a journal.
  // Record the failed build when possible, but do not invent a previous image identity.
  Record old;if(read(old)&&old.phase==Idle){if(old.rejected<ECUBE_BUILD)old.rejected=ECUBE_BUILD;write(old);}
  esp_err_t rc=esp_ota_mark_app_invalid_rollback_and_reboot();Serial.printf("Native rollback failed: %s\n",esp_err_to_name(rc));
 }
 enterRecovery("no verified rollback target; use USB if necessary");
}
}
void otaSafetyBoot(){
 const auto* running=esp_ota_get_running_partition();esp_ota_img_states_t state=ESP_OTA_IMG_UNDEFINED;
 nativePending=running&&esp_ota_get_state_partition(running,&state)==ESP_OK&&state==ESP_OTA_IMG_PENDING_VERIFY;
 #if defined(CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE) || defined(CONFIG_APP_ROLLBACK_ENABLE)
 Serial.println("OTA safety: SDK rollback support compiled in; actual image state follows");
 #else
 Serial.println("OTA safety: SDK rollback config not enabled; journal fallback only");
 #endif
 Serial.printf("OTA safety: image state=%d native pending=%d\n",int(state),int(nativePending));
 Record r;if(!read(r)){enterRecovery("journal unreadable");return;}
 uint32_t addr=runningAddress();
 if(r.phase==Pending&&addr==r.previous&&ECUBE_BUILD==r.previousBuild){
  // Power cut before selecting candidate OR native bootloader already rolled it back.
  esp_ota_img_states_t targetState=ESP_OTA_IMG_UNDEFINED;auto* target=findSlot(r.target);
  bool aborted=target&&esp_ota_get_state_partition(target,&targetState)==ESP_OK&&(targetState==ESP_OTA_IMG_ABORTED||targetState==ESP_OTA_IMG_INVALID);
  if(r.attempts||aborted){reject(r);if(!write(r)){enterRecovery("cannot persist failed build");return;}Serial.println("OTA safety: previous firmware restored");}
  else if(!write(idle(r.rejected,Interrupted,r.targetBuild))){enterRecovery("cannot clear interrupted install");return;}
 }
 if(r.phase==Pending&&addr==r.target&&ECUBE_BUILD==r.targetBuild){
  journalTrial=true;
  if(r.attempts>=MAX_ATTEMPTS){failTrial("repeated unconfirmed boots");return;}
  ++r.attempts;if(!write(r)){failTrial("cannot persist boot attempt");return;}
  Serial.printf("OTA trial: build %u attempt %u/%u\n",ECUBE_BUILD,(unsigned)r.attempts,(unsigned)MAX_ATTEMPTS);
 }else if(r.phase==Pending&&(addr!=r.previous||ECUBE_BUILD!=r.previousBuild)){enterRecovery("journal does not match running firmware");return;}
 else if(r.phase==RolledBack&&addr==r.target&&ECUBE_BUILD==r.targetBuild){
  // A power cut between recording rejection and switching to the previous slot.
  if(selectPrevious(r)){esp_restart();return;}enterRecovery("rejected firmware still running");return;
 }
 if(journalTrial||nativePending){trial=true;started=0;frames=0;if(!armDeadline())failTrial("cannot arm health timer");}
}
bool otaSafetyTrial(){return trial.load();}
bool otaSafetyRecovery(){return recovery.load();}
uint32_t otaSafetyElapsed(){return trial&&frames?uint32_t(millis()-started):0;}
uint32_t otaSafetyFrames(){return trial?frames:0;}
void otaSafetyFrame(){
 if(!trial)return;
 if(!frames)started=millis();
 ++frames;
 // Confirmation only after actual frames completed, not after setup() returns.
 if(!ready(uint32_t(millis()-started),frames))return;
 if(!settingsTrialHealthy()){failTrial("NVS settings failed health check");return;}
 if(nativePending){esp_err_t rc=esp_ota_mark_app_valid_cancel_rollback();if(rc!=ESP_OK){failTrial("native confirmation failed");return;}nativePending=false;}
 if(journalTrial){Record r;if(!read(r)||r.phase!=Pending||r.target!=runningAddress()||r.targetBuild!=ECUBE_BUILD){failTrial("trial journal mismatch");return;}r.phase=Confirmed;r.event=Healthy;r.eventBuild=r.targetBuild;if(!write(r)){failTrial("cannot persist confirmation");return;}}
 trial=false;stopDeadline();Serial.printf("OTA trial confirmed: build %u, %lu frames\n",ECUBE_BUILD,(unsigned long)frames);
}
bool otaSafetyAllows(uint32_t build){Record r;return !trial&&!recovery&&read(r)&&allowed(r,build);}
bool otaSafetyBeforeWrite(uint32_t build){Record r;if(trial||recovery||!read(r)||!allowed(r,build)||build<=ECUBE_BUILD)return false;
 // Inactive slot is about to be overwritten; invalidate old rollback metadata before writing any bytes.
 return write(idle(r.rejected,Downloading,build));}
void otaSafetyTransferFailed(){Record r;if(read(r)&&r.phase==Idle&&r.event==Downloading){r.event=TransferFailed;write(r);}}
bool otaSafetyStage(const esp_partition_t* previous,const esp_partition_t* target,uint32_t build){
 Record old;if(!previous||!target||!read(old)||!allowed(old,build)||build<=ECUBE_BUILD)return false;
 Record r=idle(old.rejected);r.phase=Pending;r.previous=previous->address;r.target=target->address;r.previousBuild=ECUBE_BUILD;r.targetBuild=build;r.event=Staged;r.eventBuild=build;
 if(!valid(r)||esp_partition_get_sha256(previous,r.previousDigest)!=ESP_OK)return false;
 if(!write(r))return false;
 Serial.printf("OTA trial staged: %u -> %lu\n",ECUBE_BUILD,(unsigned long)build);return true;
}
void otaSafetyCancelStage(){Record r;if(read(r)&&r.phase==Pending&&r.previous==runningAddress()&&r.previousBuild==ECUBE_BUILD&&!r.attempts)write(idle(r.rejected,TransferFailed,r.targetBuild));}
bool otaSafetyCanRollback(){Record r;return !trial&&read(r)&&r.phase==Confirmed&&r.target==runningAddress()&&r.targetBuild==ECUBE_BUILD&&findSlot(r.previous);}
bool otaSafetyManualRollback(){Record r;return otaSafetyCanRollback()&&read(r)&&selectPrevious(r);}
String otaSafetyStatus(){Record r;if(!read(r))return "OTA journal unavailable";String out=trial?"Trial boot":recovery?"Safe mode":r.phase==Confirmed?"Health confirmed":r.phase==RolledBack?"Previous firmware restored":"Normal boot";
 if(r.event){const char* labels[]={"","Transfer started / interrupted if rebooted","Transfer failed","Trial staged","Health confirmed","Rejected / rolled back","Install interrupted"};out+="; last: ";out+=labels[r.event];out+=" (build ";out+=String(r.eventBuild);out+=")";}
 if(r.rejected){out+="; blocked through build ";out+=String(r.rejected);}if(r.phase==Confirmed&&r.target==runningAddress()&&r.targetBuild==ECUBE_BUILD){out+="; previous build ";out+=String(r.previousBuild);}return out;}

bool otaSafetyResumeEligible(){Record r;return !recovery&&read(r)&&(r.phase==Pending||r.phase==Confirmed)&&r.target==runningAddress()&&r.targetBuild==ECUBE_BUILD;}
