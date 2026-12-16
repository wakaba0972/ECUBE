"""Host tests for the actual OTA scene handoff, Settings trigger and loop restore.
NVS and running partition are mocked; this is not an ESP32 bootloader test.
"""
from pathlib import Path
import subprocess, tempfile
root=Path(__file__).resolve().parents[1]
engine=root/'ECUBE_Engine'
resume='\n'.join(line for line in (engine/'OtaResume.cpp').read_text().splitlines() if not line.startswith('#include'))
mock=r'''
#include <cassert>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <vector>
constexpr int SETTINGS_SCENE=6;
int settingsFirstApp(){return 1;}
unsigned buildNow=79;
#define ECUBE_BUILD buildNow
using esp_err_t=int;
using nvs_handle_t=int;
constexpr int ESP_OK=0,ESP_FAIL=-1,ESP_ERR_NVS_NOT_FOUND=1,NVS_READONLY=0,NVS_READWRITE=1;
std::vector<uint8_t> durable,staged;
bool failWrite=false,failCommit=false,failRead=false,eligible=true;
int writes=0;
int nvs_open(const char*,int mode,nvs_handle_t* h){*h=mode;if(mode==NVS_READWRITE)staged=durable;return ESP_OK;}
int nvs_get_blob(nvs_handle_t,const char*,void* dst,size_t* n){if(failRead)return ESP_FAIL;if(durable.empty())return ESP_ERR_NVS_NOT_FOUND;if(*n<durable.size())return ESP_FAIL;*n=durable.size();memcpy(dst,durable.data(),*n);return ESP_OK;}
void nvs_close(nvs_handle_t){}
int nvs_set_blob(nvs_handle_t,const char*,const void* src,size_t n){if(failWrite)return ESP_FAIL;auto* p=(const uint8_t*)src;staged.assign(p,p+n);return ESP_OK;}
int nvs_erase_key(nvs_handle_t,const char*){if(failWrite)return ESP_FAIL;if(staged.empty())return ESP_ERR_NVS_NOT_FOUND;staged.clear();return ESP_OK;}
int nvs_commit(nvs_handle_t){if(failCommit)return ESP_FAIL;durable=staged;++writes;return ESP_OK;}
struct esp_partition_t{uint32_t address;};
esp_partition_t partition{0x10000};
const esp_partition_t* esp_ota_get_running_partition(){return &partition;}
bool otaSafetyResumeEligible(){return eligible;}
struct Log{template<class... T> void printf(const char*,T...){} void println(const char*){}} Serial;
'''
main=r'''
int main(){
 assert(otaResumeBootScene()==-1&&writes==0);
 for(int scene=0;scene<=2*SETTINGS_SCENE+1;++scene){
   otaResumeSetScene(scene);assert(otaResumeStage(80,0x1f0000));
   // Reboot loses RAM; the record survives and remains until health/restore completes.
   otaResumeSetScene(-1);buildNow=80;partition.address=0x1f0000;
   assert(otaResumeBootScene()==scene);assert(otaResumeBootScene()==scene);
   assert(otaResumeClear());assert(otaResumeBootScene()==-1);
 }
 // Interrupted staging, rollback, unrelated firmware, wrong slot or unverified journal.
 otaResumeSetScene(3);assert(otaResumeStage(81,0x10000));assert(otaResumeBootScene()==-1&&durable.empty());
 assert(otaResumeStage(80,0x10000));assert(otaResumeBootScene()==-1&&durable.empty());
 assert(otaResumeStage(80,0x1f0000));eligible=false;assert(otaResumeBootScene()==-1&&durable.empty());eligible=true;
 assert(otaResumeStage(80,0x1f0000));durable[0]^=1;assert(otaResumeBootScene()==-1&&durable.empty());
 // Reject an invalid target and failed persistence; boot selector must not be called by the integration path.
 assert(!otaResumeStage(80,0x20000));assert(!otaResumeStage(0,0x1f0000));
 failWrite=true;assert(!otaResumeStage(80,0x1f0000));failWrite=false;
 failCommit=true;assert(!otaResumeStage(80,0x1f0000));failCommit=false;
 assert(otaResumeStage(80,0x1f0000));failWrite=true;assert(!otaResumeClear());failWrite=false;
 assert(otaResumeBootScene()==3);assert(otaResumeClear());
 // Boot-time OTA has no previous scene; ordinary reboot uses default, not stale handoff.
 otaResumeSetScene(2);assert(otaResumeStage(80,0x1f0000));otaResumeSetScene(-1);assert(otaResumeStage(81,0x10000));assert(durable.empty());
 otaResumeSetScene(99);assert(otaResumeStage(81,0x10000));assert(durable.empty());
 // Stable ID lookup against a reordered, reduced destination registry.
 const char* changed[]={"wifi_settings","christmas","rain"};
 assert(resolveAppScene("christmas",false,changed,3)==1);
 assert(resolveAppScene("christmas",true,changed,3)==4);
 assert(resolveAppScene("aquarium",false,changed,3)==-1);
 assert(findAppId("gift_cat",appIds,APP_ID_COUNT)==-1);
 assert(findAppId("gift_dog",appIds,APP_ID_COUNT)==5);
 for(int i=0;i<APP_ID_COUNT;++i)assert(findAppId(appIds[i],appIds,APP_ID_COUNT)==i);
 otaResumeSetScene(2);assert(otaResumeStage(80,0x1f0000));
 ResumeRecord record{};memcpy(&record,durable.data(),sizeof record);
 assert(strcmp(record.id,"christmas")==0&&record.menu==0);
 strcpy(record.id,"removed_app");memcpy(durable.data(),&record,sizeof record);
 assert(otaResumeBootScene()==APP_ID_COUNT+settingsFirstApp()&&durable.empty());
 // Old numeric record must never be interpreted using a new registry.
 uint32_t legacy[]={0x45435231u,80,0x1f0000,2};
 auto* bytes=reinterpret_cast<uint8_t*>(legacy);durable.assign(bytes,bytes+sizeof legacy);
 assert(otaResumeBootScene()==-1&&durable.empty());
 puts("OTA scene handoff tests passed");
}
'''
settings=(engine/'Settings.cpp').read_text()
ino=(engine/'ECUBE_Engine.ino').read_text()
ota=(engine/'OTA.cpp').read_text()
# Compile the actual auto-check block with controllable network conditions.
start=settings.index('   // One automatic check per Settings visit')
end=settings.index('   if(probeBusy||scanPending||staPending)',start)
trigger=settings[start:end]
trigger_mock=r'''
#include <cassert>
#include <cstdint>
#include <cstdio>
constexpr int SETTINGS_SCENE=6,WL_CONNECTED=3;
bool autoChecked=false,probeBusy=false,scanPending=false,staPending=false,reconnectRequested=false,scanRequested=false,trial=false,recovery=false,key=true;
struct Wifi{int state=0;uint32_t ip=0;int status(){return state;}uint32_t localIP(){return ip;}} WiFi;
bool otaSafetyTrial(){return trial;} bool otaSafetyRecovery(){return recovery;} bool otaKeyReady(){return key;}
struct Log{void println(const char*){}} Serial;
int jobs=0;bool launchFirmwareJob(int kind,int scene){assert(kind==3&&scene==SETTINGS_SCENE);++jobs;probeBusy=true;return true;}
void service(){
'''+trigger+r'''
}
int main(){
 service();assert(!jobs);WiFi.state=WL_CONNECTED;service();assert(!jobs);
 WiFi.ip=1;staPending=true;service();assert(!jobs);staPending=false;
 scanPending=true;service();assert(!jobs);scanPending=false;
 reconnectRequested=true;service();assert(!jobs);reconnectRequested=false;
 scanRequested=true;service();assert(!jobs);scanRequested=false;
 probeBusy=true;service();assert(!jobs);probeBusy=false;
 trial=true;service();assert(!jobs);trial=false;recovery=true;service();assert(!jobs);recovery=false;
 key=false;service();assert(!jobs);key=true;
 service();assert(jobs==1&&autoChecked);probeBusy=false;service();assert(jobs==1);
 WiFi.state=0;service();WiFi.state=WL_CONNECTED;service();assert(jobs==1);
 autoChecked=false;service();assert(jobs==2);probeBusy=false;
 // Restored Settings sets autoChecked=true to suppress the just-completed OTA check.
 autoChecked=true;service();assert(jobs==2);
 puts("WiFi Settings auto OTA trigger tests passed");
}
'''
# Compile the actual boot and post-trial restore blocks (without ESP32 display/RTOS).
start=ino.index('  // Settings does not produce normal animation frames;')
end=ino.index('\n}\nvoid loop()',start)
boot=ino[start:end]
start=ino.index(' // Consume the handoff only after')
end=ino.index(' bool leave=settingsService();',start)
loop=ino[start:end]
restore_mock=r'''
#include <cassert>
#include <cstdio>
constexpr int SETTINGS_SCENE=6;
bool trial=false,recovery=false,skip=false;
constexpr int COUNT=7; bool menuOpen=false;
int resumeScene=-1,indexNow=-1,clears=0,firstApp=1;
bool otaSafetyTrial(){return trial;}bool otaSafetyRecovery(){return recovery;}
int settingsFirstApp(){return firstApp;}void settingsSkipNextAutoCheck(){skip=true;}
void restoreScreen(int i){menuOpen=i>=COUNT;indexNow=menuOpen?i-COUNT:i;}bool otaResumeClear(){++clears;return true;}
struct Log{void println(const char*){} template<class... T> void printf(const char*,T...){} } Serial;
void boot(){
'''+boot+r'''
}
void loop(){
'''+loop+r'''
}
int main(){
 boot();assert(menuOpen&&indexNow==1&&clears==0);
 firstApp=3;boot();assert(menuOpen&&indexNow==3);firstApp=1;boot();assert(menuOpen&&indexNow==1);
 trial=true;boot();assert(!menuOpen&&indexNow==1&&resumeScene==8);trial=false;loop();assert(menuOpen&&indexNow==1&&resumeScene==-1);clears=0;
 resumeScene=4;trial=true;boot();assert(indexNow==4&&clears==0);loop();assert(clears==0);trial=false;loop();assert(indexNow==4&&clears==1&&resumeScene==-1);
 resumeScene=6;trial=true;boot();assert(indexNow==1&&!skip&&clears==1);loop();assert(indexNow==1);trial=false;loop();assert(indexNow==6&&skip&&clears==2&&resumeScene==-1);
 skip=false;resumeScene=6;boot();assert(indexNow==6&&skip&&clears==3);
 skip=false;resumeScene=6;trial=true;boot();trial=false;recovery=true;loop();assert(indexNow==1&&!skip&&clears==4);
 recovery=false;resumeScene=10;trial=true;boot();assert(!menuOpen&&indexNow==1);trial=false;loop();assert(menuOpen&&indexNow==3&&resumeScene==-1);
 resumeScene=12;boot();assert(menuOpen&&indexNow==5&&resumeScene==-1);
 puts("Post-OTA scene restoration tests passed");
}
'''
# The web page no longer exposes or requires a boot-default field.
root_page=settings[settings.index('void root(){'):settings.index('void root(){')+settings[settings.index('void root(){'):].index('server->send(200,"text/html",h);}')]
submit=settings[settings.index('void submitAnimations(){'):settings.index('void submitAnimations(){')+settings[settings.index('void submitAnimations(){'):].index('savedPage("/");}')]
assert "name='first'" not in root_page and 'server->arg("first")' not in submit
assert 'int settingsFirstApp(){return cfg.order[0];}' in settings
# Wiring checks: persist before selecting next boot partition; bind scheduled scene and settings jobs.
assert ota.index('otaSafetyStage(running,target,e.build)')<ota.index('otaResumeStage(e.build,target->address)')<ota.index('esp_ota_set_boot_partition(target)')
assert 'otaSafetyCancelStage();otaResumeClear();' in ota
assert 'otaResumeSetScene(scene);' in settings and 'launchFirmwareJob(2,currentScene)' in settings and 'launchFirmwareJob(1,SETTINGS_SCENE)' in settings
assert 'settingsDailyCheck(menuOpen?COUNT+indexNow:indexNow);' in ino and 'autoChecked=skipNextAutoCheck;skipNextAutoCheck=false;' in settings
assert 'settingsBootCheck(resumeScene>=0)' in ino
# Startup screens must run unconditionally before selecting a default/restored
# scene or letting the loop resume Settings after a health trial.
setup=ino[ino.index('void setup(){'):ino.index('\nvoid loop(){')]
intro=setup.index('bootSignature();')
assert setup.count('bootSignature();')==1
assert setup.index('bootLine("ECUBE Engine v"')<setup.index('delay(3000);')<intro<setup.index('restoreScreen(initial);')
assert setup.index('Startup: ECUBE title animation complete')<setup.index('restoreScreen(initial);')
# The signature itself renders all characters, holds, and fades to black.
signature=settings[settings.index('void bootSignature(){'):settings.index('void settingsApplyPower(){')]
assert 'for(int i=1;i<=18;++i)' in signature and 'delay(1000);' in signature
assert 'page.brightness=0;' in signature and 'delay(150);' in signature
print('Startup screen ordering checks passed')
with tempfile.TemporaryDirectory() as d:
    for name,code in [('handoff',mock+"\n"+(engine/"AppIds.h").read_text().replace("#pragma once","")+resume+main),('trigger',trigger_mock),('restore',restore_mock)]:
        cpp=Path(d)/(name+'.cpp');exe=Path(d)/(name+'.exe');cpp.write_text(code)
        subprocess.run(['g++','-std=c++11','-Wall','-Wextra','-Werror',str(cpp),'-o',str(exe)],check=True)
        subprocess.run([str(exe)],check=True)

# The Settings screen must stay locked until initial connection/check settles.
snapshot=settings[settings.index(' void snapshot() override{',settings.index('class SettingsPage')):settings.index(' void renderStrip',settings.index('class SettingsPage'))]
assert 'statusLine("RUNNING...")' in snapshot
assert 'if(probeBusy&&firmwareJob!=0)statusLine("CHECKING OTA...");' in snapshot
assert 'else if(pageStarting)statusLine("RUNNING...");' in snapshot
assert 'else refreshAddresses();' in snapshot
assert 'bool settingsNavigationLocked(){return pageStarting||settingsNetworkBusy();}' in settings
assert 'if(settingsNavigationLocked()||otaSafetyTrial()){gestures.reset();event=Gesture::None;}' in ino
assert 'settingsLastApp' not in ino and 'settingsRememberApp' not in settings
print('Settings startup/OTA screen and menu-only startup checks passed')
