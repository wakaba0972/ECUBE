"""Compile actual application journal/recovery code with deterministic IDF/NVS fakes.
This models state transitions, not bootloader execution or physical flash behavior.
"""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
source=(root/'ECUBE_Engine/OtaSafety.cpp').read_text()
source='\n'.join(line for line in source.splitlines() if not line.startswith('#include'))
header=r'''
#include <cassert>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <string>
#include <vector>
#include "OtaTrialPolicy.h"
using ota_trial::Record;
uint32_t buildNow=76;
#define ECUBE_BUILD buildNow
using esp_err_t=int;
constexpr int ESP_OK=0, ESP_ERR_NVS_NOT_FOUND=1, ERROR=2;
using nvs_handle_t=int;
constexpr int NVS_READONLY=0,NVS_READWRITE=1;
std::vector<uint8_t> durable, staged;
bool failWrite=false, failRead=false;
int nvs_open(const char*,int mode,nvs_handle_t* h){*h=mode;return failRead?ERROR:mode==NVS_READONLY&&durable.empty()?ESP_ERR_NVS_NOT_FOUND:ESP_OK;}
int nvs_get_blob(nvs_handle_t,const char*,void* dst,size_t* n){if(durable.empty())return ESP_ERR_NVS_NOT_FOUND;if(*n<durable.size())return ERROR;*n=durable.size();memcpy(dst,durable.data(),*n);return ESP_OK;}
void nvs_close(nvs_handle_t){}
int nvs_set_blob(nvs_handle_t,const char*,const void* src,size_t n){if(failWrite)return ERROR;auto* p=(const uint8_t*)src;staged.assign(p,p+n);return ESP_OK;}
int nvs_commit(nvs_handle_t){if(failWrite)return ERROR;durable=staged;return ESP_OK;}
struct esp_partition_t{uint32_t address,size;};
constexpr int ESP_PARTITION_TYPE_APP=0, ESP_PARTITION_SUBTYPE_APP_OTA_0=0, ESP_PARTITION_SUBTYPE_APP_OTA_1=1;
esp_partition_t slots[2]={{0x10000,0x1e0000},{0x1f0000,0x1e0000}};
int running=0,boot=0;bool changedImage=false, failSelect=false, settingsOK=true;
enum esp_ota_img_states_t{ESP_OTA_IMG_UNDEFINED,ESP_OTA_IMG_PENDING_VERIFY,ESP_OTA_IMG_VALID,ESP_OTA_IMG_ABORTED,ESP_OTA_IMG_INVALID};
esp_ota_img_states_t states[2]={ESP_OTA_IMG_UNDEFINED,ESP_OTA_IMG_UNDEFINED};
const esp_partition_t* esp_partition_find_first(int,int sub,const char*){return &slots[sub];}
const esp_partition_t* esp_ota_get_running_partition(){return &slots[running];}
int esp_partition_get_sha256(const esp_partition_t* p,uint8_t* d){memset(d,p==&slots[0]?(changedImage?9:1):2,32);return ESP_OK;}
int esp_ota_get_state_partition(const esp_partition_t* p,esp_ota_img_states_t* s){*s=states[p==&slots[0]?0:1];return ESP_OK;}
int esp_ota_set_boot_partition(const esp_partition_t* p){if(failSelect)return ERROR;boot=p==&slots[0]?0:1;return ESP_OK;}
bool esp_ota_check_rollback_is_possible(){return true;}
struct Restart{};int restarts=0;
void esp_restart(){++restarts;throw Restart{};}
int esp_ota_mark_app_invalid_rollback_and_reboot(){states[running]=ESP_OTA_IMG_INVALID;boot=1-running;esp_restart();return ERROR;}
int esp_ota_mark_app_valid_cancel_rollback(){states[running]=ESP_OTA_IMG_VALID;return ESP_OK;}
const char* esp_err_to_name(int){return "mock";}
struct Log {template<class... T> void printf(const char*,T...){} void println(const char*){}} Serial;
struct String {std::string value;String(const char* s):value(s){}String(uint32_t n):value(std::to_string(n)){}String& operator+=(const char* s){value+=s;return *this;}String& operator+=(const String& s){value+=s.value;return *this;}};
uint32_t ticks=0;uint32_t millis(){return ticks;}
using esp_timer_handle_t=void*;
struct esp_timer_create_args_t{void(*callback)(void*);const char* name;};
void(*timerCallback)(void*)=nullptr;
int esp_timer_create(const esp_timer_create_args_t* a,esp_timer_handle_t* h){timerCallback=a->callback;*h=(void*)1;return ESP_OK;}
int esp_timer_start_once(esp_timer_handle_t,uint64_t){return ESP_OK;}
int esp_timer_stop(esp_timer_handle_t){return ESP_OK;}
int esp_timer_delete(esp_timer_handle_t){timerCallback=nullptr;return ESP_OK;}
bool settingsTrialHealthy(){return settingsOK;}
'''
main=r'''
void resetRAM(){trial=false;recovery=false;nativePending=journalTrial=false;started=frames=0;deadline=nullptr;timerCallback=nullptr;ticks=0;}
void resetAll(){resetRAM();durable.clear();staged.clear();buildNow=76;running=boot=0;states[0]=states[1]=ESP_OTA_IMG_UNDEFINED;failWrite=failRead=failSelect=changedImage=false;settingsOK=true;restarts=0;}
void stage(){assert(otaSafetyAllows(77));assert(otaSafetyBeforeWrite(77));assert(otaSafetyStage(&slots[0],&slots[1],77));}
void candidate(bool native=false){resetRAM();running=boot=1;buildNow=77;states[1]=native?ESP_OTA_IMG_PENDING_VERIFY:ESP_OTA_IMG_UNDEFINED;}
void previous(){resetRAM();running=boot=0;buildNow=76;}
Record journal(){Record r;assert(read(r));return r;}
void play(){otaSafetyFrame();for(int i=0;i<60;i++){ticks+=500;otaSafetyFrame();}}
int main(){
 assert(ota_trial::HEALTH_MS==10000);assert(!ota_trial::ready(10000,59));assert(!ota_trial::ready(9999,60));assert(ota_trial::ready(10000,60));assert(ota_trial::progress(5000,60)==50);assert(ota_trial::progress(10000,30)==50);assert(ota_trial::progress(10000,60)==99);
 resetAll();otaSafetyBoot();assert(!otaSafetyTrial());assert(!otaSafetyResumeEligible());assert(otaSafetyAllows(77));stage();assert(!otaSafetyAllows(78));assert(!otaSafetyResumeEligible());
 // Power cut after staging but before selecting the target.
 previous();otaSafetyBoot();assert(journal().phase==ota_trial::Idle&&otaSafetyAllows(77));
 // Successful app trial; no confirmation until real frame time and frame count.
 stage();candidate();otaSafetyBoot();assert(otaSafetyTrial()&&journal().attempts==1);assert(otaSafetyResumeEligible());assert(!otaSafetyAllows(78));
 ticks=50000;otaSafetyFrame();assert(otaSafetyTrial());for(int i=0;i<59;++i)otaSafetyFrame();assert(otaSafetyTrial());ticks=59999;otaSafetyFrame();assert(otaSafetyTrial());ticks=60000;otaSafetyFrame();assert(!otaSafetyTrial()&&journal().phase==ota_trial::Confirmed);assert(otaSafetyResumeEligible());
 assert(otaSafetyCanRollback());assert(otaSafetyManualRollback());assert(boot==0&&journal().rejected==77);previous();otaSafetyBoot();assert(!otaSafetyResumeEligible());assert(!otaSafetyAllows(77)&&otaSafetyAllows(78));
 // App-level fallback after three unsuccessful starts.
 resetAll();stage();for(int i=1;i<=3;i++){candidate();otaSafetyBoot();assert(otaSafetyTrial()&&journal().attempts==unsigned(i));}
 candidate();try{otaSafetyBoot();assert(false);}catch(Restart&){}assert(boot==0&&journal().phase==ota_trial::RolledBack);
 // Native bootloader rolls back before the new app can execute setup().
 resetAll();stage();states[1]=ESP_OTA_IMG_ABORTED;previous();otaSafetyBoot();assert(journal().rejected==77&&!otaSafetyAllows(77));
 // Native confirmation is deferred until playback and settings pass.
 resetAll();stage();candidate(true);otaSafetyBoot();assert(verifyRollbackLater()&&states[1]==ESP_OTA_IMG_PENDING_VERIFY);play();assert(states[1]==ESP_OTA_IMG_VALID&&journal().phase==ota_trial::Confirmed);
 // Native-only trial from an earlier updater (no staged journal).
 resetAll();candidate(true);otaSafetyBoot();assert(otaSafetyTrial());play();assert(!otaSafetyTrial()&&states[1]==ESP_OTA_IMG_VALID&&!otaSafetyCanRollback());
 // Failed NVS health selects previous verified slot, not just a reset loop.
 resetAll();stage();candidate();otaSafetyBoot();settingsOK=false;try{play();assert(false);}catch(Restart&){}assert(boot==0&&journal().rejected==77);
 // Reject tampered/overwritten fallback and enter safe mode; do not switch it.
 resetAll();stage();candidate();otaSafetyBoot();changedImage=true;settingsOK=false;play();assert(otaSafetyRecovery()&&boot==1&&!otaSafetyAllows(78));assert(!otaSafetyResumeEligible());
 // Recovery after power loss between durable rejection and boot partition switch.
 resetAll();stage();candidate();otaSafetyBoot();play();failSelect=true;assert(!otaSafetyManualRollback()&&journal().phase==ota_trial::RolledBack);failSelect=false;candidate();try{otaSafetyBoot();assert(false);}catch(Restart&){}assert(boot==0);
 // Refuse to overwrite inactive slot when durable journal cannot be invalidated.
 resetAll();stage();candidate();otaSafetyBoot();play();failWrite=true;assert(!otaSafetyBeforeWrite(78));failWrite=false;assert(otaSafetyBeforeWrite(78)&&!otaSafetyCanRollback());
 // Corrupt NVS record fails closed; a failed stage cannot select a boot partition.
 resetAll();durable={1,2,3};otaSafetyBoot();assert(otaSafetyRecovery()&&!otaSafetyAllows(77));resetAll();failWrite=true;assert(!otaSafetyStage(&slots[0],&slots[1],77)&&boot==0);
 // Record interrupted transfer and transfer failures durably.
 resetAll();assert(otaSafetyBeforeWrite(77));assert(journal().event==ota_trial::Downloading);otaSafetyTransferFailed();assert(journal().event==ota_trial::TransferFailed);previous();otaSafetyBoot();assert(journal().event==ota_trial::TransferFailed);
 // Deadline triggers reset while still pending; host does not model IDF scheduling.
 resetAll();stage();candidate();otaSafetyBoot();assert(timerCallback);try{timerCallback(nullptr);assert(false);}catch(Restart&){}assert(journal().phase==ota_trial::Pending);
 puts("OTA journal host tests passed (stage, power cut, native/app trial, confirmation, rollback, quarantine, failures)");
}
'''
with tempfile.TemporaryDirectory() as d:
    cpp=Path(d)/'test.cpp';exe=Path(d)/'test';cpp.write_text(header+source+'\n'+main)
    subprocess.run(['g++','-std=c++11','-Wall','-Wextra','-I',str(root/'ECUBE_Engine'),str(cpp),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
