from pathlib import Path
p=Path(__file__).resolve().parents[1]
s=(p/'ECUBE_Engine/Settings.cpp').read_text()
# Extract actual persistence and migration code into a host harness.
chunks=[s[s.index('struct LegacyConfig'):s.index('Config cfg;')],s[s.index('bool valid(const Config&'):s.index('bool authorized()')],s[s.index('// Old registry IDs:'):s.index('Animation* makeSettings()')]]
header=r'''#include <cassert>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <map>
#include <vector>
#include <string>
using std::size_t;
constexpr int SCENE_COUNT=8, SETTINGS_SCENE=8;
struct Log {template<class... A> void printf(const char*,A...){} void println(const char*){}} Serial;
size_t strlcpy(char* dst,const char* src,size_t n){size_t len=strlen(src);if(n){size_t copy=len<n?len:n-1;memcpy(dst,src,copy);dst[copy]=0;}return len;}
using Blob=std::vector<uint8_t>;
std::map<std::string,std::map<std::string,Blob>> store;
bool failWrites=false;int writes=0;
struct Preferences {
 std::string ns;bool ro=false;
 bool begin(const char* n,bool r){ns=n;ro=r;if(r)return store.count(ns);store[ns];return true;}
 void end(){}
 bool isKey(const char* k){return store[ns].count(k);}
 size_t getBytesLength(const char* k){return isKey(k)?store[ns][k].size():0;}
 size_t getBytes(const char* k,void* out,size_t n){if(!isKey(k)||getBytesLength(k)>n)return 0;const auto& b=store[ns][k];memcpy(out,b.data(),b.size());return b.size();}
 size_t putBytes(const char* k,const void* data,size_t n){if(ro||failWrites)return 0;const uint8_t* b=(const uint8_t*)data;store[ns][k]=Blob(b,b+n);++writes;return n;}
};
struct esp_partition_t {unsigned address,size;};
constexpr int ESP_PARTITION_TYPE_DATA=1, ESP_PARTITION_SUBTYPE_DATA_NVS=2, ESP_OK=0;
const esp_partition_t* esp_partition_find_first(int,int,const char*){static esp_partition_t p{0x9000,0x5000};return &p;}
struct nvs_stats_t {size_t used_entries,free_entries,namespace_count;};
using esp_err_t=int;
int nvs_get_stats(const char*,nvs_stats_t*){return ESP_OK;}
const char* esp_err_to_name(int){return "mock";}
'''
main=r'''
template<class T> void put(const char* ns,const char* key,const T& v){Preferences p;assert(p.begin(ns,false));assert(p.putBytes(key,&v,sizeof v)==sizeof v);p.end();}
void reset(){store.clear();cfg=Config{};autoplayMinutes=0;failWrites=false;writes=0;}
void checkWifi(const char* s,const char* p){assert(!strcmp(cfg.ssid,s));assert(!strcmp(cfg.pass,p));}
int main(){
 reset();assert(!settingsLoad());assert(writes==0);assert(settingsAutoplayMinutes()==0);

 uint8_t obsolete=2;put("ecube","lastapp1",obsolete);int oldWrites=writes;settingsLoad();assert(writes==oldWrites);assert(store["ecube"]["lastapp1"][0]==obsolete);reset();
 Config c{};strcpy(c.ssid,"TestNet");strcpy(c.pass,"testpassword");c.brightness=42;c.lowHeat=1;c.first=3;c.order[0]=3;c.order[3]=0;
 put("ecube","cfg10",c);assert(settingsLoad());checkWifi("TestNet","testpassword");assert(cfg.first==3&&cfg.brightness==42&&cfg.lowHeat==1&&cfg.order[0]==3);
 assert(store[WIFI_NS][WIFI_KEY].size()==102);int before=writes;assert(settingsEnsurePersisted());assert(writes==before);cfg=Config{};assert(settingsLoad());assert(cfg.brightness==42&&cfg.first==3);checkWifi("TestNet","testpassword");assert(writes==before);assert(settingsTrialHealthy());
 uint16_t minutes=3600;assert(persistVerified("ecube","cycle1",minutes));assert(settingsLoad());assert(settingsAutoplayMinutes()==3600);assert(settingsAutoplayNext(3)==4);assert(settingsFirstApp()==0);assert(settingsNext(0,1)==8);assert(settingsNext(8,1)==1);assert(settingsNext(0,-1)==7);assert(settingsTrialHealthy());assert(settingsNext(1,1)==5&&settingsNext(5,1)==2&&settingsNext(6,1)==7);
 minutes=3601;put("ecube","cycle1",minutes);assert(settingsLoad());assert(settingsAutoplayMinutes()==0);
 // Simulated damaged scene order still preserves Wi-Fi and brightness.
 reset();c.order[0]=1;c.order[1]=1;put("ecube","cfg10",c);assert(settingsLoad());checkWifi("TestNet","testpassword");assert(cfg.brightness==42&&cfg.first==0);assert(valid(cfg));
 // Stable Wi-Fi survives missing/corrupt animation blob.
 store["ecube"].erase("cfg10");cfg=Config{};assert(settingsLoad());checkWifi("TestNet","testpassword");
 reset();ConfigV9 v9{};for(int i=0;i<6;++i)v9.order[i]=i;v9.first=0;v9.mask=63;v9.brightness=57;strcpy(v9.ssid,"V9Net");strcpy(v9.pass,"password");put("ecube","cfg9",v9);assert(settingsLoad());assert(cfg.order[6]==6&&cfg.brightness==57);assert(settingsTrialHealthy());assert(settingsEnsurePersisted());assert(store["ecube"]["cfg9"].size()==108);assert(settingsTrialHealthy());
 // Upgrade from five-animation cfg8 without writing during the OTA trial.
 reset();ConfigV8 v8{};for(int i=0;i<5;++i)v8.order[i]=4-i;v8.first=4;v8.mask=31;v8.brightness=42;v8.lowHeat=1;strcpy(v8.ssid,"OldNet");strcpy(v8.pass,"oldpassword");put("ecube","cfg8",v8);assert(settingsLoad());assert(cfg.order[0]==4&&cfg.order[5]==5&&cfg.brightness==42);assert(settingsTrialHealthy());assert(settingsEnsurePersisted());assert(store["ecube"]["cfg8"].size()==107);assert(settingsTrialHealthy());
 // Legacy cfg7 migration and future independent record.
 reset();ConfigV7 old{};old.order[0]=2;old.order[1]=0;old.order[2]=1;old.order[3]=3;old.first=2;old.mask=15;old.brightness=25;old.lowHeat=1;strcpy(old.ssid,"Legacy");strcpy(old.pass,"password");put("ecube","cfg7",old);assert(settingsLoad());checkWifi("Legacy","password");assert(cfg.first==2&&cfg.order[0]==2&&cfg.order[4]==4&&cfg.brightness==25);
 // Corrupted CRC triggers fallback to legacy record.
 store[WIFI_NS][WIFI_KEY][0]^=1;assert(settingsLoad());checkWifi("Legacy","password");WifiRecord r{};assert(readWifi(r,false));
 // Deliberately cleared credentials must never revive older credentials.
 cfg.ssid[0]=cfg.pass[0]=0;assert(save(cfg));cfg=Config{};assert(settingsLoad());checkWifi("","");assert(!settingsEnsurePersisted());
 // Failed write must defer OTA.
 cfg=c;cfg.order[0]=3;cfg.order[1]=1;cfg.order[3]=0;failWrites=true;assert(!settingsEnsurePersisted());
 puts("NVS host persistence/migration tests passed");
}
'''
import subprocess, tempfile, os
with tempfile.TemporaryDirectory() as temp:
    cpp=Path(temp)/'test_settings.cpp'
    exe=Path(temp)/('test_settings.exe' if os.name=='nt' else 'test_settings')
    cpp.write_text('#include "'+(p/'ECUBE_Engine/AutoCycle.h').as_posix()+'"\n'+header+chunks[0]+'\nConfig cfg;\n'+chunks[1]+chunks[2]+main)
    subprocess.run(['g++','-std=c++11','-Wall','-Wextra',str(cpp),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
