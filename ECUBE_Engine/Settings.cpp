#include "Settings.h"
#include "LuaAnimation.h"
#include "ScriptCatalog.h"
#include "Config.h"
#include "Version.h"
#include "NetworkCheck.h"
#include "OTA.h"
#include "OtaSchedule.h"
#include <esp_timer.h>
#include <time.h>
#include <esp32-hal-cpu.h>
void displayBacklight(bool on);
void displayBrightness(uint8_t percent);
#include "SmoothGlyph.h"
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <esp_partition.h>
#include <nvs.h>
#include <esp_system.h>
#include <cstring>
#include <atomic>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <cstdio>
const char* const sceneNames[SCENE_COUNT]={"ASCII Rain","ASCII Aquarium V2","ASCII Christmas","ASCII Snow Globe","ASCII Santa Sleigh"};
namespace {
struct LegacyConfig {uint8_t order[5]; uint8_t mask, first; char ssid[33], pass[65];};
constexpr unsigned ALL_MASK=(1u<<SCENE_COUNT)-1;
// Previous six-animation layouts must retain their original byte sizes for NVS migration.
struct ConfigV2 {uint8_t order[6]; uint8_t mask, first; char ssid[33], pass[65];};
struct ConfigV3 : ConfigV2 {uint8_t lowHeat, brightness;};
struct ConfigV4 {uint8_t order[5]; uint8_t mask, first; char ssid[33], pass[65]; uint8_t lowHeat, brightness;};
struct ConfigV5 {uint8_t order[6]; uint8_t mask, first; char ssid[33], pass[65]; uint8_t lowHeat, brightness;};
struct ConfigV6 {uint8_t order[7]; uint8_t mask, first; char ssid[33], pass[65]; uint8_t lowHeat, brightness;};
struct ConfigV7 {uint8_t order[4]; uint8_t mask, first; char ssid[33], pass[65]; uint8_t lowHeat, brightness;};
struct Config {uint8_t order[SCENE_COUNT]={0,1,2,3,4}; uint8_t mask=ALL_MASK, first=0; char ssid[33]={}, pass[65]={}; uint8_t lowHeat=0, brightness=100;};
static_assert(sizeof(ConfigV2)==106 && sizeof(ConfigV3)==108 && sizeof(ConfigV4)==107 && sizeof(ConfigV5)==108 && sizeof(ConfigV6)==109 && sizeof(ConfigV7)==106 && sizeof(Config)==107,"Unexpected settings layout");
int scriptLaunch=-1;
Config cfg;
// Independent ID-based preferences for downloaded pages. Never change cfg8.
struct ExtraPrefs{uint32_t magic=0x45435031;char id[SCRIPT_MAX_EXTRA][21]={};uint8_t disabled[SCRIPT_MAX_EXTRA]={};char first[21]={};};
ExtraPrefs extraPrefs;
bool validExtraId(const char* id){for(size_t i=0;i<21;i++){char c=id[i];if(!c)return true;if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'))return false;}return false;}
bool validExtraPrefs(const ExtraPrefs& p){if(p.magic!=0x45435031||!validExtraId(p.first))return false;for(int i=0;i<SCRIPT_MAX_EXTRA;i++){if(!validExtraId(p.id[i])||p.disabled[i]>1)return false;if(p.id[i][0])for(int j=0;j<i;j++)if(!strcmp(p.id[i],p.id[j]))return false;}return true;}
int extraPrefIndex(const char* id){if(!id)return -1;for(int i=0;i<SCRIPT_MAX_EXTRA;i++)if(extraPrefs.id[i][0]&&!strcmp(extraPrefs.id[i],id))return i;return -1;}
bool extraEnabled(int slot){int i=extraPrefIndex(luaSceneId(slot));return i<0||!extraPrefs.disabled[i];}
int orderedExtras(int* out,bool enabledOnly){int n=0;for(int i=0;i<SCRIPT_MAX_EXTRA;i++){int slot=luaSceneFind(extraPrefs.id[i]);if(slot>=SCRIPT_DYNAMIC_FIRST&&(!enabledOnly||extraEnabled(slot)))out[n++]=slot;}for(int i=0;i<scriptExtraCount();i++){int slot=SCRIPT_DYNAMIC_FIRST+i;bool seen=false;for(int j=0;j<n;j++)if(out[j]==slot)seen=true;if(!seen&&(!enabledOnly||extraEnabled(slot)))out[n++]=slot;}return n;}
bool saveExtraPrefs(const ExtraPrefs& next){if(!validExtraPrefs(next))return false;Preferences p;if(!p.begin("ecube-scripts",false))return false;bool ok=p.putBytes("order1",&next,sizeof next)==sizeof next;ExtraPrefs read;ok=ok&&p.getBytes("order1",&read,sizeof read)==sizeof read&&!memcmp(&next,&read,sizeof next);p.end();if(ok)extraPrefs=next;return ok;}
bool running=false, apOK=false; constexpr char apName[]="ECUBE"; char formToken[17]; constexpr char apPassword[]="12345678"; WebServer* server=nullptr;
bool pageDirty=false, exitRequested=false;
uint32_t idleSince=0, failedSince=0;
bool idleTracking=false, failed=false;
bool cpuReduced=false;
// Main loop owns the Web/scan lifecycle; a single busy-locked OTA job owns
// the radio during its connection and transfer, never concurrently with scans.
bool staPending=false, scanPending=false, reconnectRequested=false, scanRequested=false;
uint32_t staStarted=0;
String scanOptions;
char staMessage[96]="Not connected";
char githubMessage[100]="Not tested";
std::atomic<bool> probeBusy{false};
char probeResult[100];
std::atomic<bool> probeDone{false};
int firmwareJob=0; // 0 diagnostic, 1 manual latest, 2 scheduled latest, 3 scripts only
bool installed=false, jobOK=false, jobKeepAP=false;
std::atomic<bool> installRequested{false}, installReady{false};
OtaSchedule schedule;
int64_t monotonicSeconds(){return esp_timer_get_time()/1000000LL;}
void logOtaSchedule(){
 if(schedule.usesWallClock()){
  time_t t=(time_t)(schedule.deadline()+28800);struct tm local={};char stamp[32]={};
  if(gmtime_r(&t,&local)&&strftime(stamp,sizeof stamp,"%Y-%m-%d %H:%M:%S",&local))Serial.printf("OTA: next check Taiwan %s (UTC+8)\n",stamp);
 }else Serial.printf("OTA: clock unavailable; next check at uptime %lld s\n",(long long)schedule.deadline());
}
char firmwareMessage[120]="Automatic updates enabled; check for latest release";
bool prepareInstall(){
 // The loop owns the scene and DMA; release the animation at a frame boundary.
 if(jobKeepAP)return true;
 installRequested.store(true);
 uint32_t started=millis();
 while(!installReady.load()&&millis()-started<5000)delay(10);
 return installReady.load();
}
void firmwareTask(void*){
 jobOK=false;installed=false;
 bool connected=jobKeepAP&&WiFi.status()==WL_CONNECTED;
 if(!connected&&cfg.ssid[0]){
  WiFi.persistent(false);networkEventsInit();networkResetDiagnostics();
  if(WiFi.mode(jobKeepAP?WIFI_AP_STA:WIFI_STA)){
   WiFi.setTxPower(WIFI_POWER_8_5dBm);WiFi.setAutoReconnect(false);
   WiFi.disconnect(false,false);
   WiFi.begin(cfg.ssid,cfg.pass);uint32_t start=millis();
   while(WiFi.status()!=WL_CONNECTED&&millis()-start<15000)delay(50);
   connected=WiFi.status()==WL_CONNECTED;
  }
 }
 if(connected){
  // Lua may use much more RAM than the old native scenes. Keep playback
  // uninterrupted when Wi-Fi fails; only suspend a connected low-heap scene
  // before allocating TLS buffers. The frame owner joins the worker first.
  bool ready=jobKeepAP||((ESP.getFreeHeap()>=140*1024)&&(ESP.getMaxAllocHeap()>=80*1024))||prepareInstall();
  if(!ready)snprintf(probeResult,sizeof probeResult,"Unable to release scene memory; update deferred");
  else if(otaKeyReady()){
   if(firmwareJob==3){if(networkGitHubProbe(probeResult,sizeof probeResult,false))jobOK=otaSyncScripts(prepareInstall,probeResult,sizeof probeResult);}
   else jobOK=otaUpdateLatest(false,prepareInstall,installed,probeResult,sizeof probeResult);
  }
  else {networkGitHubProbe(probeResult,sizeof probeResult);snprintf(probeResult,sizeof probeResult,"OTA signing key not configured");}
 }else snprintf(probeResult,sizeof probeResult,cfg.ssid[0]?"Router WiFi timeout (15 s)":"No router WiFi configured");
 if(!jobKeepAP){WiFi.disconnect(false,false);settingsRadioOff();}
 else if(!connected)WiFi.disconnect(false,false);
 probeDone.store(true);vTaskDelete(nullptr);
}
bool launchFirmwareJob(int kind){
 firmwareJob=kind;jobKeepAP=server!=nullptr;installed=false;jobOK=false;
 installRequested=false;installReady=false;probeDone=false;probeBusy=true;
 snprintf(firmwareMessage,sizeof firmwareMessage,kind==3?"Checking signed animations...":"Checking latest signed release...");
 if(xTaskCreate(firmwareTask,"firmware-ota",12288,nullptr,1,nullptr)!=pdPASS){
  probeBusy=false;snprintf(firmwareMessage,sizeof firmwareMessage,"Cannot allocate OTA task");return false;
 }
 return true;
}
void startSta(){
 WiFi.disconnect(false,false);networkResetDiagnostics();staPending=false;snprintf(githubMessage,sizeof githubMessage,"Not tested");
 if(!cfg.ssid[0]){snprintf(staMessage,sizeof staMessage,"No router SSID saved");return;}
 Serial.printf("STA: SSID=\"%s\", password length=%u\n",cfg.ssid,(unsigned)strlen(cfg.pass));
 WiFi.begin(cfg.ssid,cfg.pass);staStarted=millis();staPending=true;
 snprintf(staMessage,sizeof staMessage,"Connecting (15 s limit)");
}
void probeTask(void*){networkGitHubProbe(probeResult,sizeof probeResult,true);probeDone.store(true);vTaskDelete(nullptr);}
void applyCpu(){uint32_t target=cfg.lowHeat?160:240;if(getCpuFrequencyMhz()!=target && !setCpuFrequencyMhz(target))Serial.println("CPU frequency change failed");}
void restoreCpu(){if(cpuReduced){applyCpu();cpuReduced=false;}}
// Mirror both the glyph order and glyph shape for the prism.
void line(uint16_t* out,int y,int top,const char* s,uint16_t color,int w=9,int h=15){
 int n=strlen(s); if(!n)return;
 // Keep the original left alignment in the reflected view; fit long status lines.
 while(n*(w+1)-1>LCD_W-16 && w>1)--w;
 int advance=w+1;
 for(int i=0;i<n;++i){int x=LCD_W-8-w-i*advance;smoothglyph::draw(out,y,x,top,w,h,s[i],color,true);}
}
struct TextPage:Animation {char lines[16][40]={}; uint16_t colors[16]={}; int count=0;
 bool begin() override{return true;} void update(float) override{} void snapshot() override{}
 void add(const char* s,uint16_t c){if(count<16){snprintf(lines[count],40,"%s",s);colors[count++]=c;}}
 void renderStrip(uint16_t* out,int y) override{memset(out,0,LCD_W*STRIP*2);int first=count>11?count-11:0;for(int i=first;i<count;++i)line(out,y,8+(i-first)*21,lines[i],colors[i]);}
};
TextPage boot;
String esc(const char* s){String r;for(;*s;++s){switch(*s){case '&':r+="&amp;";break;case '<':r+="&lt;";break;case '>':r+="&gt;";break;case '"':r+="&quot;";break;case '\'':r+="&#39;";break;default:r+=*s;}}return r;}
bool valid(const Config& c){unsigned seen=0;for(int i=0;i<SCENE_COUNT;++i){if(c.order[i]>=SCENE_COUNT||(seen&(1<<c.order[i])))return false;seen|=1<<c.order[i];}return c.lowHeat<=1&&c.brightness<=100&&c.mask&&!(c.mask&~ALL_MASK)&&c.first<SCENE_COUNT&&(c.mask&(1<<c.first))&&memchr(c.ssid,0,sizeof c.ssid)&&memchr(c.pass,0,sizeof c.pass);}
// Stable network record, independent of scene count and legacy config layout.
// An empty SSID is a valid, intentional configuration, not a missing key.
struct WifiRecord {char ssid[33], pass[65]; uint8_t crc[4];};
static_assert(sizeof(WifiRecord)==102,"Unexpected Wi-Fi layout");
constexpr char WIFI_NS[]="ecube-net", WIFI_KEY[]="wifi1";
uint32_t wifiCrc(const WifiRecord& r){
 uint32_t crc=0xffffffffu;const uint8_t* p=reinterpret_cast<const uint8_t*>(&r);
 for(size_t i=0;i<98;++i){crc^=p[i];for(int j=0;j<8;++j)crc=(crc>>1)^((crc&1)?0xedb88320u:0u);}
 return ~crc;
}
bool credentialFields(const char* ssid,const char* pass){return memchr(ssid,0,33)&&memchr(pass,0,65);}
WifiRecord wifiRecord(const Config& c){
 WifiRecord r{};strlcpy(r.ssid,c.ssid,sizeof r.ssid);strlcpy(r.pass,c.pass,sizeof r.pass);
 uint32_t crc=wifiCrc(r);for(int i=0;i<4;++i)r.crc[i]=uint8_t(crc>>(8*i));return r;
}
bool wifiValid(const WifiRecord& r){
 uint32_t crc=0;for(int i=0;i<4;++i)crc|=uint32_t(r.crc[i])<<(8*i);
 return credentialFields(r.ssid,r.pass)&&crc==wifiCrc(r);
}
bool readWifi(WifiRecord& r,bool log){
 Preferences p;if(!p.begin(WIFI_NS,true)){if(log)Serial.println("NVS wifi1: namespace unavailable");return false;}
 size_t len=p.isKey(WIFI_KEY)?p.getBytesLength(WIFI_KEY):0;
 bool read=len==sizeof r&&p.getBytes(WIFI_KEY,&r,sizeof r)==sizeof r;p.end();
 bool ok=read&&wifiValid(r);
 if(log)Serial.printf("NVS wifi1: length=%u expected=%u CRC/fields=%s\n",(unsigned)len,(unsigned)sizeof r,ok?"OK":read?"FAIL":"not checked");
 return ok;
}
// Avoid unnecessary writes; verify by reopening the namespace after commit.
template<class T> bool persistVerified(const char* ns,const char* key,const T& value){
 Preferences p;if(!p.begin(ns,false)){Serial.printf("NVS %s: open failed\n",key);return false;}
 T old{};bool same=p.isKey(key)&&p.getBytesLength(key)==sizeof value&&p.getBytes(key,&old,sizeof old)==sizeof old&&!memcmp(&old,&value,sizeof value);
 bool ok=same||p.putBytes(key,&value,sizeof value)==sizeof value;p.end();
 if(ok&&p.begin(ns,true)){T check{};ok=p.getBytesLength(key)==sizeof value&&p.getBytes(key,&check,sizeof check)==sizeof check&&!memcmp(&value,&check,sizeof value);p.end();}else ok=false;
 Serial.printf("NVS %s: %s (%s, %u bytes)\n",key,ok?"verified":"FAILED",same?"unchanged":"write",(unsigned)sizeof value);return ok;
}
bool save(const Config& c){
 if(!valid(c))return false;
 // Keep cfg8 readable by older releases, but wifi1 is authoritative in new ones.
 WifiRecord r=wifiRecord(c);Config mirror=c;
 memcpy(mirror.ssid,r.ssid,sizeof mirror.ssid);memcpy(mirror.pass,r.pass,sizeof mirror.pass);
 if(!persistVerified("ecube","cfg8",mirror))return false;
 return persistVerified(WIFI_NS,WIFI_KEY,r);
}
bool authorized(){if(server->client().localIP()==WiFi.softAPIP())return true;server->send(403,"text/plain","Connect directly to ECUBE Wi-Fi.");return false;}
String pageHeader(const char* title){
 String h; h.reserve(7600);
 h+=F(R"HTML(<!doctype html><html lang='en'><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><meta name='color-scheme' content='dark'><title>ECUBE settings</title><style>
 :root{color-scheme:dark;--bg:#0b0e13;--card:#141922;--border:#293140;--muted:#a0aec0;--text:#edf2f8;--accent:#80e5c0}*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--text);font:15px/1.5 system-ui,-apple-system,sans-serif}main{max-width:640px;margin:auto;padding:28px 20px 48px}header{display:flex;align-items:center;justify-content:space-between;gap:12px;margin-bottom:26px}.brand{font-size:23px;font-weight:750;letter-spacing:.13em}.badge{font-size:11px;letter-spacing:.08em;color:var(--accent);border:1px solid #31584e;border-radius:20px;padding:5px 10px;background:#14251f}nav{display:flex;gap:5px;padding:5px;background:#111620;border:1px solid var(--border);border-radius:12px;margin-bottom:30px}nav a{flex:1;text-align:center;text-decoration:none;color:var(--muted);padding:10px 8px;border-radius:8px;font-weight:600}nav a[aria-current=page]{color:var(--text);background:#263242}h1{font-size:27px;line-height:1.2;margin:0 0 8px;letter-spacing:-.035em}p{color:var(--muted);margin:0 0 24px}fieldset{min-width:0;margin:0 0 20px;padding:18px;border:1px solid var(--border);background:var(--card);border-radius:14px}legend{padding:0 8px;font-weight:650;color:var(--text)}label{display:block;margin:0 0 15px;color:#c7d1df;font-size:13px;font-weight:550}label:last-child{margin-bottom:0}input:not([type=checkbox]),select{display:block;width:100%;min-width:0;margin-top:7px;padding:12px;border:1px solid #364154;border-radius:9px;background:#0d121a;color:var(--text);font:inherit;font-size:16px;min-height:46px}input::placeholder{color:#8491a4;font-size:13px}input[type=checkbox]{accent-color:var(--accent);width:18px;height:18px;vertical-align:middle;margin:0 7px 0 0}.fixed{display:flex;justify-content:space-between;align-items:center;gap:10px;padding:13px;background:#1b2530;border:1px dashed #3c4b5b;border-radius:9px;margin:0 0 15px;color:#cbd5e1;font-size:13px}.fixed strong{font-size:12px;color:var(--accent)}button{width:100%;min-height:48px;padding:12px 16px;border:0;border-radius:10px;background:var(--accent);color:#09251d;font:inherit;font-weight:750;cursor:pointer}button:hover{background:#a1f2d5}a:focus-visible,input:focus-visible,select:focus-visible,button:focus-visible{outline:2px solid var(--accent);outline-offset:3px}footer{margin-top:26px;text-align:center;color:var(--muted);font-size:12px}@media(max-width:380px){main{padding:20px 12px}fieldset{padding:12px}nav a{font-size:13px}}
 input[type=range]{accent-color:var(--accent);padding:0;border:0;background:transparent;min-height:32px} .rangehead{display:flex;justify-content:space-between;align-items:center} output{color:var(--accent);font-size:16px}
 </style></head><body><main><header><div class='brand'>ECUBE</div><span class='badge'>LOCAL SETTINGS</span></header><nav>)HTML");
 bool wifi=strcmp(title,"System settings")==0; bool firmware=strcmp(title,"Firmware")==0; bool scripts=strcmp(title,"Lua scripts")==0;
 h+=F("<a href='/'");if(!wifi&&!firmware&&!scripts)h+=F(" aria-current='page'");h+=F(">Animation pages</a><a href='/wifi'");if(wifi)h+=F(" aria-current='page'");h+=F(">System settings</a><a href='/firmware'");if(firmware)h+=F(" aria-current='page'");h+=F(">Firmware</a><a href='/scripts'");if(scripts)h+=F(" aria-current='page'");h+=F(">Lua</a></nav><h1>");h+=title;h+=F("</h1>");return h;
}
void formStart(String& h,const char* action){h+="<form method='post' action='";h+=action;h+="'><input type='hidden' name='token' value='";h+=formToken;h+="'>";}
bool checkPost(){if(!authorized())return false;if(server->arg("token")!=formToken){server->send(403,"text/plain","Invalid form token. Reload settings.");return false;}return true;}
void savedPage(const char* path){server->sendHeader("Location",path);server->send(303,"text/plain","Saved");}
int scriptSlot(){String s=server->arg("slot");if(!s.length()||s.length()>2)return -1;for(unsigned i=0;i<s.length();i++)if(s[i]<'0'||s[i]>'9')return -1;int slot=s.toInt();return luaSceneValid(slot)?slot:-1;}
void scriptsPage(){if(!authorized())return;if(probeBusy||scanPending){server->send(409,"text/plain","Network busy; retry");return;}int slot=scriptSlot();if(slot<0)slot=0;String h=pageHeader("Lua scripts");h+=F("<p>Built-in and signed remote Lua animations. Local overrides take priority. Failed scripts are quarantined; playback falls back to the previous local/signed version or embedded script. Publish a corrected revision to recover a failing signed script. Run closes the local Wi-Fi page.</p>");h+=F("<p>Engine API: ");h+=String(SCRIPT_ENGINE_API);h+=F("; signed catalog revision: ");h+=String(scriptCatalogRevision());h+=F("</p><pre>");h+=esc(firmwareMessage);h+=F("</pre>");formStart(h,"/script-sync");h+=F("<button>Sync Animations</button></form><fieldset><legend>Choose animation</legend>");for(int i=0;i<SCRIPT_DYNAMIC_FIRST+scriptExtraCount();i++){if(!luaSceneValid(i))continue;h+=F("<a style='display:block;padding:7px' href='/scripts?slot=");h+=String(i);h+=F("'>");h+=luaSceneId(i);h+=F("</a>");}h+=F("</fieldset>");bool ready=luaStorageBegin();h+=F("<fieldset><legend>Diagnostics</legend><p>Last played scene: ");h+=String(luaLastFPS(),1);h+=F(" FPS; update ");h+=String(luaLastUpdateMs(),2);h+=F(" ms; draw ");h+=String(luaLastDrawMs(),2);h+=F(" ms; Lua VM ");h+=String((unsigned)luaLastVMBytes());h+=F(" bytes.</p>");auto prof=luaLastRenderStats();h+=F("<p>Native calls: ");h+=String(prof.calls);h+=F("; triangles: ");h+=String(prof.triangles);h+=F("; rasterized: ");h+=String(prof.rasterized);h+=F("; LOD: ");h+=String(prof.lod);h+=F("; dropped frames: ");h+=String(prof.dropped);h+=F("; peak VM: ");h+=String((unsigned)prof.peakVM);h+=F(" bytes. Surfaces: ");h+=String(prof.surfaceMs,2);h+=F(" ms; indexed meshes: ");h+=String(prof.indexedMs,2);h+=F(" ms; point clouds: ");h+=String(prof.cloudMs,2);h+=F(" ms; retained groups: ");h+=String(prof.retainedMs,2);h+=F(" ms (ops ");h+=String(prof.retainedOps);h+=F("); screen: ");h+=String(prof.screenMs,2);h+=F(" ms; particles: ");h+=String(prof.particleMs,2);h+=F(" ms; other/VM: ");h+=String(prof.otherMs,2);h+=F(" ms.</p><p>SPIFFS: ");h+=String((unsigned)luaStorageUsed());h+=F(" / ");h+=String((unsigned)luaStorageCapacity());h+=F(" bytes used.</p><p>");h+=esc(luaStorageStatus());h+=F("</p><pre style='white-space:pre-wrap'>");h+=esc(luaLastError());h+=F("</pre></fieldset>");if(!ready){h+=F("<p>Script storage is not mounted. Built-in scripts remain available. Initialize only if no existing scripts need recovery.</p>");formStart(h,"/script-init");h+=F("<button name='retry' value='yes'>Retry mount (keep data)</button></form><br>");formStart(h,"/script-init");h+=F("<label><input name='confirm' type='checkbox' value='yes'> I understand this may erase the SPIFFS script partition (not NVS).</label><button>Initialize script storage</button></form>");}String text;bool overridden=luaReadOverride(slot,text);if(!overridden)luaReadEffective(slot,text);h+=F("<fieldset><legend>");h+=luaSceneId(slot);h+=overridden?" (local override)":" (effective signed / built-in source)";h+=F("</legend>");formStart(h,"/script-save");h+=F("<input type='hidden' name='slot' value='");h+=String(slot);h+=F("'><textarea name='source' maxlength='8192' spellcheck='false' style='width:100%;height:320px;background:#0d121a;color:#edf2f8;font:12px monospace'>");h+=esc(text.c_str());h+=F("</textarea><button>Save script override</button></form><br>");formStart(h,"/script-run");h+=F("<input type='hidden' name='slot' value='");h+=String(slot);h+=F("'><button>Run selected slot</button></form><br>");formStart(h,"/script-remove");h+=F("<input type='hidden' name='slot' value='");h+=String(slot);h+=F("'><button>Delete local override / Restore distributed source</button></form><p><a href='/script-source?slot=");h+=String(slot);h+=F("'>View / download source</a></p></fieldset></main></body></html>");server->send(200,"text/html",h);}
void scriptSource(){if(!authorized())return;if(probeBusy||scanPending){server->send(409,"text/plain","Network busy; retry");return;}int slot=scriptSlot();if(slot<0){server->send(400,"text/plain","Invalid slot");return;}String s;if(!luaReadEffective(slot,s)){server->send(404,"text/plain","Script unavailable");return;}server->sendHeader("Content-Disposition",String("attachment; filename=")+luaSceneId(slot)+".lua");server->send(200,"text/plain; charset=utf-8",s);}
bool scriptPost(){if(!checkPost())return false;if(probeBusy||scanPending||staPending){server->send(409,"text/plain","Network busy; retry");return false;}return true;}
void scriptSync(){if(!scriptPost())return;if(!cfg.ssid[0]||!otaKeyReady()){server->send(409,"text/plain","Router Wi-Fi and signing key required");return;}if(!launchFirmwareJob(3)){server->send(500,"text/plain","Cannot allocate sync task");return;}savedPage("/firmware");}
void scriptInit(){if(!scriptPost())return;luaStorageRetry();if(server->arg("retry")=="yes"){if(!luaStorageBegin()){server->send(500,"text/plain",luaStorageStatus());return;}scriptCatalogLoad();savedPage("/scripts");return;}if(server->arg("confirm")!="yes"){server->send(400,"text/plain","Explicit confirmation required");return;}if(!luaStorageBegin(true)){server->send(500,"text/plain",luaStorageStatus());return;}scriptCatalogLoad();savedPage("/scripts");}
void scriptSave(){if(!scriptPost())return;int slot=scriptSlot();String text=server->arg("source");if(slot<0||!text.length()||text.length()>LUA_SCRIPT_MAX){server->send(400,"text/plain","Invalid slot or script (max 8192 bytes)");return;}if(!luaValidateSource(text)){server->send(400,"text/plain","Script failed validation; previous script retained");return;}if(!luaWriteOverride(slot,text)){server->send(500,"text/plain","Script storage unavailable or write failed");return;}String url=String("/scripts?slot=")+slot;savedPage(url.c_str());}
void scriptRemove(){if(!scriptPost())return;int slot=scriptSlot();if(slot<0||!luaRemoveOverride(slot)){server->send(400,"text/plain","Unable to remove override");return;}String url=String("/scripts?slot=")+slot;savedPage(url.c_str());}
void scriptRun(){if(!scriptPost())return;int slot=scriptSlot();if(slot<0){server->send(400,"text/plain","Invalid slot");return;}server->send(200,"text/plain","Starting animation. Local Wi-Fi will disconnect.");scriptLaunch=slot;}
void root(){if(!authorized())return;String h=pageHeader("Animation pages");formStart(h,"/save-animations");h+=F("<p>Built-in order and boot default are preserved. A published catalog controls which built-ins are visible; hidden built-ins remain recoverable from the Lua tab. Downloaded extras follow the built-ins. Wi-Fi settings is always page 2.</p><fieldset><legend>Page order</legend>");for(int i=0;i<SCENE_COUNT;++i){if(i==1)h+=F("<div class='fixed'><span>Position 2: Wi-Fi settings</span><strong>FIXED</strong></div>");h+="<label>Position ";h+=String(i==0?1:i+2);h+=" <select name='o";h+=String(i);h+="'>";for(int j=0;j<SCENE_COUNT;++j){h+="<option value='";h+=String(j);h+="'";if(cfg.order[i]==j)h+=" selected";h+=">";h+=sceneNames[j];h+="</option>";}h+="</select></label>";}h+=F("</fieldset><label>Boot default <select name='first'>");for(int j=0;j<SCENE_COUNT;++j){h+="<option value='";h+=String(j);h+="'";if(cfg.first==j)h+=" selected";h+=">";h+=sceneNames[j];h+="</option>";}h+=F("</select></label><button>Save animation settings</button></form>");if(scriptExtraCount()){int order[SCRIPT_MAX_EXTRA];int n=orderedExtras(order,false);formStart(h,"/save-extra-pages");h+=F("<fieldset><legend>Downloaded animations</legend><p>These pages follow the built-ins. Disable to hide from navigation; the Lua tab can still run them.</p>");for(int i=0;i<n;i++){h+=F("<label>Downloaded position ");h+=String(i+1);h+=F(" <select name='e");h+=String(i);h+=F("'>");for(int j=0;j<scriptExtraCount();j++){int slot=SCRIPT_DYNAMIC_FIRST+j;h+=F("<option value='");h+=String(slot);h+=F("'");if(slot==order[i])h+=F(" selected");h+=F(">");h+=luaSceneId(slot);h+=F("</option>");}h+=F("</select></label>");}for(int j=0;j<scriptExtraCount();j++){int slot=SCRIPT_DYNAMIC_FIRST+j;h+=F("<label><input type='checkbox' name='d");h+=String(slot);h+=F("'");if(!extraEnabled(slot))h+=F(" checked");h+=F("> Hide ");h+=luaSceneId(slot);h+=F("</label>");}h+=F("<label>Downloaded boot override <select name='extraFirst'><option value='-1'>Use built-in boot default</option>");for(int j=0;j<scriptExtraCount();j++){int slot=SCRIPT_DYNAMIC_FIRST+j;h+=F("<option value='");h+=String(slot);h+=F("'");if(!strcmp(extraPrefs.first,luaSceneId(slot)))h+=F(" selected");h+=F(">");h+=luaSceneId(slot);h+=F("</option>");}h+=F("</select></label></fieldset><button>Save downloaded page settings</button></form>");}h+=F("<footer>ECUBE Engine &middot; Local configuration</footer></main></body></html>");server->send(200,"text/html",h);}
void networkStatus(){if(!authorized())return;String h;
 h+=F("AP: Active\nRouter: ");h+=staMessage;
 h+=F("\nWiFi status: ");h+=String((int)WiFi.status());
 h+=F(" / disconnect reason: ");h+=String(networkDisconnectReason());
 if(WiFi.status()==WL_CONNECTED){h+=F("\nIP: ");h+=WiFi.localIP().toString();h+=F("\nGateway: ");h+=WiFi.gatewayIP().toString();h+=F("\nDNS1: ");h+=WiFi.dnsIP(0).toString();h+=F("\nDNS2: ");h+=WiFi.dnsIP(1).toString();h+=F("\nRSSI: ");h+=String(WiFi.RSSI());h+=F(" dBm");}
 h+=F("\nClock: ");h+=networkClockSource();h+=F("\nGitHub: ");h+=githubMessage;
 server->sendHeader("Cache-Control","no-store");server->send(200,"text/plain; charset=utf-8",h);
}
void syncBrowserClock(){if(!checkPost())return;if(probeBusy||scanPending){server->send(409,"text/plain","Network busy");return;}
 String value=server->arg("epoch");if(value.length()!=10){server->send(400,"text/plain","Invalid timestamp");return;}
 int64_t t=0;for(unsigned i=0;i<value.length();++i){if(value[i]<'0'||value[i]>'9'){server->send(400,"text/plain","Invalid timestamp");return;}t=t*10+value[i]-'0';}
 if(!networkSetBrowserTime(t)){server->send(400,"text/plain","Invalid timestamp");return;}snprintf(githubMessage,sizeof githubMessage,"Clock set; test GitHub HTTPS next");savedPage("/wifi");}
void networkScan(){if(!checkPost())return;if(probeBusy||scanPending){server->send(409,"text/plain","Network busy");return;}scanRequested=true;savedPage("/wifi");}
void networkReconnect(){if(!checkPost())return;if(probeBusy||scanPending){server->send(409,"text/plain","Network busy");return;}reconnectRequested=true;savedPage("/wifi");}
void networkProbe(){if(!checkPost())return;if(probeBusy||scanPending||staPending||WiFi.status()!=WL_CONNECTED){server->send(409,"text/plain","Connect router Wi-Fi first / network busy");return;}
 firmwareJob=0;probeDone=false;probeBusy=true;snprintf(githubMessage,sizeof githubMessage,"Testing HTTPS...");
 if(xTaskCreate(probeTask,"github-test",8192,nullptr,1,nullptr)!=pdPASS){probeBusy=false;snprintf(githubMessage,sizeof githubMessage,"Cannot allocate test task");}
 savedPage("/wifi");
}
void saveDns(){if(!checkPost())return;if(probeBusy||scanPending||staPending){server->send(409,"text/plain","Network busy");return;}
 String mode=server->arg("dns_mode"),a=server->arg("dns1"),b=server->arg("dns2");IPAddress ia,ib;
 if((mode!="0"&&mode!="1"&&mode!="2")||!ia.fromString(a)||!ib.fromString(b)||ia[0]==0||ib[0]==0||ia[0]>=224||ib[0]>=224||ia[0]==127||ib[0]==127){server->send(400,"text/plain","Invalid DNS settings");return;}
 Preferences p;if(!p.begin("ecube",false)){server->send(500,"text/plain","NVS unavailable");return;}
 bool ok=p.putString("dns1",ia.toString())>0&&p.putString("dns2",ib.toString())>0&&p.putUChar("dns_mode",mode.toInt())==1;p.end();
 if(!ok){server->send(500,"text/plain","DNS save failed");return;}reconnectRequested=true;savedPage("/wifi");}
void dnsForm(String& h){Preferences p;uint8_t mode=0;String a="8.8.8.8",b="8.8.4.4";if(p.begin("ecube",true)){mode=p.getUChar("dns_mode",0);a=p.getString("dns1",a);b=p.getString("dns2",b);p.end();}
 formStart(h,"/save-dns");h+=F("<fieldset><legend>DNS settings</legend><label>DNS mode <select name='dns_mode'>");const char* names[]={"Automatic + Google fallback","Automatic (DHCP only)","Manual"};for(int i=0;i<3;i++){h+="<option value='";h+=String(i);h+="'";if(mode==i)h+=" selected";h+=">";h+=names[i];h+="</option>";}h+=F("</select></label><label>Primary DNS (manual) <input name='dns1' maxlength='15' value='");h+=esc(a.c_str());h+=F("'></label><label>Secondary DNS (manual) <input name='dns2' maxlength='15' value='");h+=esc(b.c_str());h+=F("'></label><p>DNS policy is applied during the GitHub test or boot check. IP and gateway remain DHCP-managed.</p><button>Save DNS settings</button></fieldset></form>");}
void wifiPage(){if(!authorized())return;String h=pageHeader("System settings");formStart(h,"/save-wifi");h+=F("<p>Access point: ECUBE. AP and router Wi-Fi operate together. Router connection is optional. Wi-Fi is off during animation playback.</p><fieldset><legend>Router Wi-Fi (2.4 GHz)</legend><label>SSID <input name='ssid' list='networks' maxlength='32' value='");h+=esc(cfg.ssid);h+=F("'><datalist id='networks'>");h+=scanOptions;h+=F("</datalist></label><label>Password <input name='pass' type='password' maxlength='64' placeholder='Blank keeps existing password'></label><label><input type='checkbox' name='clear'> Clear password / open network</label></fieldset><fieldset><legend>Power &amp; display</legend><label>Power mode <select name='power'><option value='0'" );if(!cfg.lowHeat)h+=F(" selected");h+=F(">Performance priority (240 MHz)</option><option value='1'");if(cfg.lowHeat)h+=F(" selected");h+=F(">Low heat (160 MHz / 24 FPS)</option></select></label><label><span class='rangehead'>Screen brightness <output id='level'>");h+=String(cfg.brightness);h+=F("%</output></span><input type='range' name='brightness' min='0' max='100' step='1' value='");h+=String(cfg.brightness);h+=F("' oninput='document.getElementById(&quot;level&quot;).textContent=this.value+&quot;%&quot;'></label><p>0% turns off the animation backlight. The AP screen remains visible for recovery.</p></fieldset><button>Save system settings</button></form>");dnsForm(h);h+=F("<fieldset><legend>Network status</legend><pre id='network' style='white-space:pre-wrap'>Loading...</pre><p>Save credentials before reconnecting. Scan results appear in the SSID suggestions after refreshing this page.</p>");formStart(h,"/scan-networks");h+=F("<button>Scan networks</button></form><br>");formStart(h,"/reconnect");h+=F("<button>Test connection / Reconnect</button></form><br>");formStart(h,"/sync-time");h+=F("<input type='hidden' name='epoch' id='epoch'><button onclick='document.getElementById(&quot;epoch&quot;).value=Math.floor(Date.now()/1000)'>Sync time from browser</button></form><br>");formStart(h,"/test-github");h+=F("<button>Test GitHub HTTPS</button></form><script>async function poll(){try{let r=await fetch('/api/network',{cache:'no-store'});if(r.ok)document.getElementById('network').textContent=await r.text()}catch(e){document.getElementById('network').textContent='Reconnecting to ECUBE...'}}poll();setInterval(poll,1500)</script></fieldset><footer>ECUBE Engine &middot; Local configuration</footer></main></body></html>");server->send(200,"text/html",h);}
void firmwarePage(){if(!authorized())return;String h=pageHeader("Firmware");
 h+=F("<fieldset><legend>Current version</legend><h2>v" ECUBE_VERSION "</h2><p>Signed OTA releases only. Keep power connected while installing.</p><p>Repository: " ECUBE_GITHUB_REPO "</p><p>Signing key: ");h+=(otaKeyReady()?"Configured":"Not configured - see README");h+=F("</p></fieldset>");
 h+=F("<fieldset><legend>Latest version</legend><p>Automatic checks at startup and Taiwan midnight; one retry at 00:05.</p><pre id='fwstatus' style='white-space:pre-wrap'>");h+=esc(firmwareMessage);h+=F("</pre><progress id='fwprogress' max='100' value='0' style='width:100%;display:none'></progress>");
 if(!probeBusy){
  if(otaCount()){h+=F("<p>Latest signed release: v");h+=otaEntry(0).version;h+=F("</p>");}
  formStart(h,"/firmware-install");h+=F("<button>Update to Latest</button></form>");
  if(otaCount()&&otaEntry(0).build<=ECUBE_BUILD)h+=F("<p>Up to date at last check. You can check again.</p>");
 }
 h+=F(R"HTML(<script>async function poll(){try{let r=await fetch('/api/firmware',{cache:'no-store'});if(!r.ok)return;let t=(await r.text()).split('\n');document.getElementById('fwstatus').textContent=t[2];let p=document.getElementById('fwprogress');p.style.display=Number(t[1])>=0?'block':'none';p.value=Math.max(0,Number(t[1]));if(window.wasBusy&&t[0]=='0')location.reload();window.wasBusy=t[0]=='1';}catch(e){document.getElementById('fwstatus').textContent='Connecting to ECUBE...'}}poll();setInterval(poll,1000)</script></fieldset><footer>ECUBE Engine &middot; Signed firmware manager</footer></main></body></html>)HTML");server->send(200,"text/html",h);
}
void firmwareStatus(){if(!authorized())return;String h=String(probeBusy?1:0)+"\n"+String(otaProgress())+"\n"+firmwareMessage;server->sendHeader("Cache-Control","no-store");server->send(200,"text/plain",h);}
void firmwareInstall(){
 if(!checkPost())return;
 if(probeBusy||scanPending||staPending||reconnectRequested||scanRequested){server->send(409,"text/plain","Network busy; try again");return;}
 if(!cfg.ssid[0]){server->send(409,"text/plain","Save router Wi-Fi credentials first");return;}
 if(!otaKeyReady()){server->send(409,"text/plain","OTA signing key not configured; see README");return;}
 if(server->hasArg("build")){server->send(400,"text/plain","Version selection is not supported");return;}
 launchFirmwareJob(1);savedPage("/firmware");
}
void submitExtraPages(){if(!scriptPost())return;ExtraPrefs next;unsigned seen=0;for(int i=0;i<scriptExtraCount();i++){String value=server->arg("e"+String(i));int slot=value.toInt();int idx=slot-SCRIPT_DYNAMIC_FIRST;if(value!=String(slot)||idx<0||idx>=scriptExtraCount()||(seen&(1u<<idx))){server->send(400,"text/plain","Use each downloaded animation once");return;}seen|=1u<<idx;strcpy(next.id[i],luaSceneId(slot));next.disabled[i]=server->hasArg("d"+String(slot));}String f=server->arg("extraFirst");if(f!="-1"){int slot=f.toInt();if(f!=String(slot)||slot<SCRIPT_DYNAMIC_FIRST||!luaSceneValid(slot)||server->hasArg("d"+String(slot))){server->send(400,"text/plain","Choose an enabled downloaded boot page");return;}strcpy(next.first,luaSceneId(slot));}if(!saveExtraPrefs(next)){server->send(500,"text/plain","Downloaded page preferences not saved");return;}savedPage("/");}
void submitAnimations(){if(!checkPost())return;if(probeBusy){server->send(409,"text/plain","Network busy");return;}Config c=cfg;c.mask=ALL_MASK;for(int i=0;i<SCENE_COUNT;++i){String v=server->arg("o"+String(i));if(v.length()!=1||v[0]<'0'||v[0]>='0'+SCENE_COUNT){server->send(400,"text/plain","Invalid order");return;}c.order[i]=v[0]-'0';}String f=server->arg("first");if(f.length()!=1||f[0]<'0'||f[0]>='0'+SCENE_COUNT){server->send(400,"text/plain","Invalid default");return;}c.first=f[0]-'0';if(!valid(c)){server->send(400,"text/plain","Use each animation exactly once.");return;}if(!save(c)){server->send(500,"text/plain","NVS write failed");return;}cfg=c;savedPage("/");}
void submitWifi(){if(!checkPost())return;if(probeBusy||scanPending){server->send(409,"text/plain","Network busy; retry after test");return;}Config c=cfg;String power=server->arg("power"),brightness=server->arg("brightness");if((power!="0"&&power!="1")||brightness.length()==0||brightness.length()>3){server->send(400,"text/plain","Invalid power/display settings");return;}for(unsigned i=0;i<brightness.length();++i){if(brightness[i]<'0'||brightness[i]>'9'){server->send(400,"text/plain","Invalid brightness");return;}}long level=brightness.toInt();if(level>100){server->send(400,"text/plain","Invalid brightness");return;}c.lowHeat=power=="1";c.brightness=uint8_t(level);String s=server->arg("ssid"),p=server->arg("pass");if(s.length()>32||p.length()>64||(p.length()&&p.length()<8)){server->send(400,"text/plain","Invalid Wi-Fi credentials (password 8-64 characters or open network)");return;}if(s!=cfg.ssid)c.pass[0]=0;strlcpy(c.ssid,s.c_str(),sizeof c.ssid);if(server->hasArg("clear"))c.pass[0]=0;else if(p.length())strlcpy(c.pass,p.c_str(),sizeof c.pass);if(!save(c)){server->send(500,"text/plain","NVS write failed");return;}bool changed=strcmp(cfg.ssid,c.ssid)||strcmp(cfg.pass,c.pass);cfg=c;if(changed)reconnectRequested=true;displayBrightness(cfg.brightness?cfg.brightness:15);savedPage("/wifi");}
class SettingsPage:public TextPage {
 uint32_t entered=0;
 bool attempted=false;
 void activate(){
   attempted=true;
   // Main loop owns this call; worker is blocked on its semaphore and DMA has drained.
   displayBacklight(false);
   cpuReduced=true;
   if(getCpuFrequencyMhz()!=80 && !setCpuFrequencyMhz(80))Serial.println("AP: CPU reduction failed");
   Serial.printf("AP: CPU %u MHz, backlight off\n",(unsigned)getCpuFrequencyMhz());
   delay(100);
   snprintf(formToken,sizeof formToken,"%08X%08X",unsigned(esp_random()),unsigned(esp_random()));
   Serial.printf("AP: start heap=%u largest=%u stack=%u\n", (unsigned)ESP.getFreeHeap(), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT), (unsigned)uxTaskGetStackHighWaterMark(nullptr)); Serial.flush();
   WiFi.persistent(false);networkEventsInit();WiFi.setAutoReconnect(false);
   Serial.println("AP: WiFi.mode(WIFI_AP_STA)"); Serial.flush();
   running=WiFi.mode(WIFI_AP_STA);
   if(!running){Serial.println("AP: mode failed"); WiFi.mode(WIFI_OFF); restoreCpu(); displayBacklight(true); return;}
   // Reduce RF power before starting the explicitly configured access point.
   bool powerOK=WiFi.setTxPower(WIFI_POWER_8_5dBm);
   Serial.printf("AP: tx power reduced=%d; softAP\n",powerOK); Serial.flush();
   apOK=WiFi.softAP(apName, apPassword, 1, false, 2);
   Serial.printf("AP: softAP result=%d heap=%u\n",apOK,(unsigned)ESP.getFreeHeap()); Serial.flush();
   if(apOK){Serial.println("AP: starting WebServer"); Serial.flush(); server=new(std::nothrow) WebServer(80);if(server){server->on("/",HTTP_GET,root);server->on("/scripts",HTTP_GET,scriptsPage);server->on("/script-source",HTTP_GET,scriptSource);server->on("/script-init",HTTP_POST,scriptInit);server->on("/script-sync",HTTP_POST,scriptSync);server->on("/script-save",HTTP_POST,scriptSave);server->on("/script-remove",HTTP_POST,scriptRemove);server->on("/script-run",HTTP_POST,scriptRun);server->on("/firmware",HTTP_GET,firmwarePage);server->on("/api/firmware",HTTP_GET,firmwareStatus);server->on("/firmware-install",HTTP_POST,firmwareInstall);server->on("/wifi",HTTP_GET,wifiPage);server->on("/save-animations",HTTP_POST,submitAnimations);server->on("/save-extra-pages",HTTP_POST,submitExtraPages);server->on("/save-wifi",HTTP_POST,submitWifi);server->on("/save-dns",HTTP_POST,saveDns);server->on("/api/network",HTTP_GET,networkStatus);server->on("/scan-networks",HTTP_POST,networkScan);server->on("/reconnect",HTTP_POST,networkReconnect);server->on("/test-github",HTTP_POST,networkProbe);server->on("/sync-time",HTTP_POST,syncBrowserClock);server->begin();Serial.println("AP: WebServer ready"); Serial.flush();}}
   if(!apOK||!server){settingsStop();}
   else {idleSince=millis();idleTracking=true;startSta();}
   displayBacklight(true);
 }
 public:
 bool begin() override{displayBrightness(cfg.brightness?cfg.brightness:15);entered=millis();attempted=false;pageDirty=true;exitRequested=false;failed=false;idleTracking=false;return true;}
 // snapshot runs on the main-loop owner, never the simulation worker.
 void snapshot() override{
   if(!attempted && uint32_t(millis()-entered)>=SETTINGS_AP_START_MS){
     activate();
     count=0;pageDirty=true;
     if(!apOK||!server){displayBrightness(cfg.brightness?cfg.brightness:15);add("WIFI ERROR",rgb(255,100,100));failed=true;failedSince=millis();}
     else {
       char ipLine[24], pwLine[24];
       snprintf(ipLine,sizeof ipLine,"IP: %s",WiFi.softAPIP().toString().c_str());
       snprintf(pwLine,sizeof pwLine,"PW: %s",apPassword);
       add(apName,rgb(100,255,150));add(ipLine,rgb(220,220,220));add(pwLine,rgb(220,220,220));
     }
   } else if(!attempted && count==0){add("Turning on Wi-Fi...",rgb(220,220,220));pageDirty=true;}

 }
 void renderStrip(uint16_t* out,int y) override{
   memset(out,0,LCD_W*STRIP*2);
   int progress=otaProgress();
   if(progress>=0){char text[32];snprintf(text,sizeof text,"%d%%",progress);line(out,y,70,"UPDATING",rgb(100,255,150),20,28);line(out,y,115,text,rgb(220,220,220),18,26);line(out,y,160,"Do not power off",rgb(255,180,70),12,18);return;}
   for(int i=0;i<count;++i){
     int n=strlen(lines[i]);if(!n)continue;
     int w=count==1?17:(i==0?22:16),h=count==1?25:(i==0?32:24);
     const int gap=2;
     while(n*(w+gap)-gap>LCD_W-16 && w>1)--w;
     int advance=w+gap;
     int left=(LCD_W-(n*advance-gap))/2;
     int top=count==1?(LCD_H-h)/2:(i==0?55:i==1?110:160);
     for(int j=0;j<n;++j){int x=LCD_W-left-w-j*advance;smoothglyph::draw(out,y,x,top,w,h,lines[i][j],colors[i],true);}
   }
 }
 ~SettingsPage(){settingsStop();}
};
}
// Old registry IDs: Rain=1, Aquarium=4, Christmas=5, Snow Globe=6.
// cfg2/cfg3 ID 5 was retired before Christmas was introduced.
static int remapScene(unsigned id){
 switch(id){case 1:return 0;case 4:return 1;case 5:return 2;case 6:return 3;default:return -1;}
}
template<class Old> bool migrateOrder(Config& c,const Old& old,int count,int keep=5){
 unsigned seen=0, added=0;int n=0;
 if(old.first>=count)return false;
 for(int i=0;i<count;++i){unsigned id=old.order[i];if(id>=unsigned(count)||(seen&(1u<<id)))return false;seen|=1u<<id;
  int mapped=id<unsigned(keep)?remapScene(id):-1;
  if(mapped>=0){c.order[n++]=mapped;added|=1u<<mapped;}
 }
 for(int i=0;i<SCENE_COUNT;++i)if(!(added&(1u<<i)))c.order[n++]=i;
 int first=old.first<keep?remapScene(old.first):-1;
 c.first=first>=0?first:c.order[0];c.mask=ALL_MASK;
 return valid(c);
}
// Validate each legacy blob independently. Recover Wi-Fi and display settings
// even if its scene registry/order is no longer valid.
template<class T> bool readLegacy(Preferences& p,const char* key,T& value){
 size_t len=p.isKey(key)?p.getBytesLength(key):0;
 bool ok=len==sizeof value&&p.getBytes(key,&value,sizeof value)==sizeof value;
 Serial.printf("NVS %s: length=%u expected=%u read=%s\n",key,(unsigned)len,(unsigned)sizeof value,ok?"OK":"no");return ok;
}
struct Recovery {
 Config config{};bool wifi=false,display=false,order=false;const char* wifiKey=nullptr;const char* orderKey=nullptr;
 template<class T> void credentials(const T& old,const char* key){
  if(!wifi&&credentialFields(old.ssid,old.pass)){strlcpy(config.ssid,old.ssid,sizeof config.ssid);strlcpy(config.pass,old.pass,sizeof config.pass);wifi=true;wifiKey=key;}
 }
 template<class T> void power(const T& old){if(!display&&old.lowHeat<=1&&old.brightness<=100){config.lowHeat=old.lowHeat;config.brightness=old.brightness;display=true;}}
 void scenes(const Config& candidate,const char* key){
  if(order)return;
  Config test=candidate;test.lowHeat=0;test.brightness=100;test.ssid[0]=0;test.pass[0]=0;
  if(!valid(test)){Serial.printf("NVS %s: invalid scene settings\n",key);return;}
  memcpy(config.order,candidate.order,sizeof config.order);config.first=candidate.first;config.mask=ALL_MASK;order=true;orderKey=key;
 }
 template<class T> void legacyScenes(const T& old,int count,int keep,const char* key){
  if(order)return;
  Config test{};if(migrateOrder(test,old,count,keep))scenes(test,key);else Serial.printf("NVS %s: legacy scene migration rejected\n",key);
 }
};
bool settingsLoad(){
 const esp_partition_t* part=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_NVS,"nvs");
 if(part)Serial.printf("NVS partition: offset=0x%lx size=%lu\n",(unsigned long)part->address,(unsigned long)part->size);
 nvs_stats_t stats{};esp_err_t rc=nvs_get_stats(nullptr,&stats);
 if(rc==ESP_OK)Serial.printf("NVS stats: used=%u free=%u namespaces=%u\n",(unsigned)stats.used_entries,(unsigned)stats.free_entries,(unsigned)stats.namespace_count);
 else Serial.printf("NVS stats: %s\n",esp_err_to_name(rc));
 Recovery r;WifiRecord stable{};bool stableOK=readWifi(stable,true);
 if(stableOK){r.credentials(stable,"wifi1");}
 Preferences p;
 if(p.begin("ecube",true)){
  Config c{};if(readLegacy(p,"cfg8",c)){r.credentials(c,"cfg8");r.power(c);r.scenes(c,"cfg8");}
  if(!r.wifi||!r.display||!r.order){ConfigV7 old{};if(readLegacy(p,"cfg7",old)){
   r.credentials(old,"cfg7");r.power(old);Config test{};for(int i=0;i<4;++i)test.order[i]=old.order[i];test.order[4]=4;test.first=old.first;if(old.first<4)r.scenes(test,"cfg7");
  }}
  if(!r.wifi||!r.display||!r.order){ConfigV6 old{};if(readLegacy(p,"cfg6",old)){r.credentials(old,"cfg6");r.power(old);r.legacyScenes(old,7,7,"cfg6");}}
  if(!r.wifi||!r.display||!r.order){ConfigV5 old{};if(readLegacy(p,"cfg5",old)){r.credentials(old,"cfg5");r.power(old);r.legacyScenes(old,6,6,"cfg5");}}
  if(!r.wifi||!r.display||!r.order){ConfigV4 old{};if(readLegacy(p,"cfg4",old)){r.credentials(old,"cfg4");r.power(old);r.legacyScenes(old,5,5,"cfg4");}}
  if(!r.wifi||!r.display||!r.order){ConfigV3 old{};if(readLegacy(p,"cfg3",old)){r.credentials(old,"cfg3");r.power(old);r.legacyScenes(old,6,5,"cfg3");}}
  if(!r.wifi||!r.order){ConfigV2 old{};if(readLegacy(p,"cfg2",old)){r.credentials(old,"cfg2");r.legacyScenes(old,6,5,"cfg2");}}
  if(!r.wifi||!r.order){LegacyConfig old{};if(readLegacy(p,"cfg1",old)){r.credentials(old,"cfg1");r.legacyScenes(old,5,5,"cfg1");}}
  p.end();
 }else Serial.println("NVS ecube: namespace unavailable");
 cfg=r.config;
 Serial.printf("NVS loaded: wifi=%s (%s), display=%s, scenes=%s\n",r.wifi?r.wifiKey:"none",cfg.ssid[0]?"configured":"empty",r.display?"saved":"default",r.order?r.orderKey:"default");
 // Seed only the independent Wi-Fi record when recovering legacy credentials.
 // Never replace the legacy blob with defaults just because reading failed.
 if(r.wifi&&!stableOK){WifiRecord recovered=wifiRecord(cfg);if(!persistVerified(WIFI_NS,WIFI_KEY,recovered))Serial.println("NVS Wi-Fi migration failed; legacy retained");}
 return r.wifi||r.display||r.order;
}
bool settingsEnsurePersisted(){
 // Called only by the exclusive OTA owner, before downloading a newer image.
 // Persist and reopen both records; an unsuccessful verification defers OTA.
 if(!cfg.ssid[0]){Serial.println("NVS OTA preflight: no configured Wi-Fi");return false;}
 bool ok=save(cfg);Serial.printf("NVS OTA preflight: %s\n",ok?"verified":"FAILED; update deferred");return ok;
}
void settingsLoadExtra(){extraPrefs=ExtraPrefs{};Preferences p;if(p.begin("ecube-scripts",true)){ExtraPrefs loaded;if(p.getBytesLength("order1")==sizeof loaded&&p.getBytes("order1",&loaded,sizeof loaded)==sizeof loaded&&validExtraPrefs(loaded))extraPrefs=loaded;p.end();}}
int settingsDefault(){int slot=luaSceneFind(extraPrefs.first);if(slot>=SCRIPT_DYNAMIC_FIRST&&extraEnabled(slot))return slot;if(scriptBuiltinVisible(cfg.first))return cfg.first;for(int i=0;i<SCENE_COUNT;i++)if(scriptBuiltinVisible(cfg.order[i]))return cfg.order[i];int extra[SCRIPT_MAX_EXTRA];return orderedExtras(extra,true)?extra[0]:0;}
int settingsNext(int current,int delta){int pages[SCENE_COUNT+SCRIPT_MAX_EXTRA];int n=0;for(int i=0;i<SCENE_COUNT;i++)if(scriptBuiltinVisible(cfg.order[i]))pages[n++]=cfg.order[i];n+=orderedExtras(pages+n,true);if(!n)pages[n++]=0;int slots[SCENE_COUNT+SCRIPT_MAX_EXTRA+1];slots[0]=pages[0];slots[1]=SETTINGS_SCENE;for(int i=1;i<n;i++)slots[i+1]=pages[i];n++;int pos=-1;for(int i=0;i<n;i++)if(slots[i]==current)pos=i;if(pos<0)return settingsDefault();return slots[(pos+(delta<0?-1:1)+n)%n];}
Animation* makeSettings(){return new(std::nothrow) SettingsPage;}
void settingsRadioOff(){WiFi.persistent(false);WiFi.mode(WIFI_OFF);}
bool settingsFrameDirty(){static int last=-1;int p=otaProgress();bool dirty=pageDirty||p!=last;last=p;pageDirty=false;return dirty;}
bool settingsService(){
 if(probeDone.exchange(false)){
  if(firmwareJob){
   if(!installed)scriptCatalogLoad();
   snprintf(firmwareMessage,sizeof firmwareMessage,"%s",probeResult);Serial.println(firmwareMessage);
   if(firmwareJob==2){schedule.finish(jobOK,networkClockUsable(),time(nullptr),monotonicSeconds());logOtaSchedule();}
   if(jobKeepAP)snprintf(staMessage,sizeof staMessage,"%s",WiFi.status()==WL_CONNECTED?"Connected":"Not connected");
   if(installed){delay(500);ESP.restart();}
  }else snprintf(githubMessage,sizeof githubMessage,"%s",probeResult);
  installRequested=false;installReady=false;probeBusy=false;pageDirty=true;
 }
 if(server){
   server->handleClient();
   uint32_t now=millis();
   if(reconnectRequested&&!probeBusy&&!scanPending){reconnectRequested=false;startSta();}
   if(scanRequested&&!probeBusy&&!scanPending){scanRequested=false;WiFi.disconnect(false,false);staPending=false;WiFi.scanDelete();scanOptions="";int r=WiFi.scanNetworks(true);scanPending=r==WIFI_SCAN_RUNNING;if(!scanPending){snprintf(staMessage,sizeof staMessage,"Scan failed (%d)",r);reconnectRequested=true;}else snprintf(staMessage,sizeof staMessage,"Scanning...");}
   if(scanPending){int n=WiFi.scanComplete();if(n!=WIFI_SCAN_RUNNING){scanPending=false;scanOptions="";for(int i=0;i<n&&i<30;++i){scanOptions+="<option value='";scanOptions+=esc(WiFi.SSID(i).c_str());scanOptions+="'>";scanOptions+=String(WiFi.RSSI(i));scanOptions+=" dBm</option>";}WiFi.scanDelete();Serial.printf("Scan complete: %d networks\n",n);startSta();}}
   now=millis();
   if(staPending&&WiFi.status()==WL_CONNECTED){staPending=false;snprintf(staMessage,sizeof staMessage,"Connected");Serial.printf("STA: IP=%s RSSI=%d dBm\n",WiFi.localIP().toString().c_str(),WiFi.RSSI());networkPrintRoute();}
   else if(staPending&&uint32_t(now-staStarted)>=15000){staPending=false;snprintf(staMessage,sizeof staMessage,"Timeout (reason %d, associated %d)",networkDisconnectReason(),networkAssociated());Serial.println(staMessage);WiFi.disconnect(false,false);}
   else if(!staPending&&!scanPending&&WiFi.status()!=WL_CONNECTED&&strcmp(staMessage,"Connected")==0)snprintf(staMessage,sizeof staMessage,"Disconnected (reason %d)",networkDisconnectReason());
   if(probeBusy||scanPending||staPending){idleTracking=false;return false;}
   if(WiFi.softAPgetStationNum()>0)idleTracking=false;
   else if(!idleTracking){idleTracking=true;idleSince=now;}
   else if(uint32_t(now-idleSince)>=SETTINGS_AP_IDLE_MS){Serial.println("AP: idle timeout");exitRequested=true;}
 }
 if(failed && uint32_t(millis()-failedSince)>=SETTINGS_AP_ERROR_MS)exitRequested=true;
 return exitRequested;
}
bool settingsNetworkBusy(){return probeBusy||scanPending;}
void settingsStop(){
 luaStorageRelease();
 staPending=false;scanPending=false;reconnectRequested=false;scanRequested=false;scanOptions="";WiFi.scanDelete();snprintf(githubMessage,sizeof githubMessage,"Not tested");
 if(server){server->stop();delete server;server=nullptr;}
 if(running){WiFi.softAPdisconnect(true);WiFi.mode(WIFI_OFF);}
 running=false;apOK=false;idleTracking=false;failed=false;exitRequested=false;
 restoreCpu();displayBrightness(cfg.brightness);displayBacklight(true);
}
void displayFrame(Animation&);
void bootLine(const char* s,uint16_t c){boot.add(s,c);displayFrame(boot);Serial.println(s);}
void bootShow(){displayFrame(boot);}

// Boot-only title animation, before the first scene starts.
void bootSignature(){
  struct SignaturePage : Animation {
    int shown=0;
    uint8_t brightness=255;
    bool begin() override{return true;}
    void update(float) override{}
    void snapshot() override{}
    void renderStrip(uint16_t* out,int y) override{
      memset(out,0,LCD_W*STRIP*2);
      const char* rows[]={"ECUBE","by  rika2045p"};
      const uint16_t titleColor=rgb(235*brightness/255,245*brightness/255,245*brightness/255);
      const uint16_t creditColor=rgb(140*brightness/255,220*brightness/255,190*brightness/255);
      const int widths[]={26,13}, heights[]={38,20}, tops[]={77,133};
      int offset=0;
      for(int r=0;r<2;++r){
        const int n=strlen(rows[r]),w=widths[r],gap=2;
        const int left=(LCD_W-(n*(w+gap)-gap))/2;
        for(int j=0;j<n;++j){
          if(offset+j>=shown)break;
          smoothglyph::draw(out,y,LCD_W-left-w-j*(w+gap),tops[r],w,heights[r],rows[r][j],r==0?titleColor:creditColor,true);
        }
        offset+=n;
      }
    }
  } page;
  displayFrame(page);
  for(int i=1;i<=18;++i){
    page.shown=i;
    displayFrame(page);
    delay(i==5?350:125);
  }
  delay(1000);
  // Fade both text rows together to black, using elapsed time rather than frame count.
  constexpr uint32_t fadeMs=2200;
  const uint32_t start=millis();
  while(true){
    const uint32_t elapsed=millis()-start;
    if(elapsed>=fadeMs)break;
    const float t=elapsed/float(fadeMs);
    const float smooth=t*t*(3.0f-2.0f*t);
    page.brightness=uint8_t(255.0f*(1.0f-smooth)+0.5f);
    displayFrame(page);
    delay(1);
  }
  page.brightness=0;
  displayFrame(page);
  delay(150);
}

void settingsApplyPower(){applyCpu();displayBrightness(cfg.brightness);}
bool settingsLowHeat(){return cfg.lowHeat!=0;}

void settingsBootCheck(){
 int64_t started=monotonicSeconds();bool ok=firmwareBootCheck(cfg.ssid,cfg.pass);
 schedule.boot(ok,networkClockUsable(),time(nullptr),started);
 logOtaSchedule();
 if(ok)snprintf(firmwareMessage,sizeof firmwareMessage,"Firmware v%s; animation revision %lu",ECUBE_VERSION,(unsigned long)scriptCatalogRevision());
 else snprintf(firmwareMessage,sizeof firmwareMessage,"%s",firmwareCheckStatus());
}
void settingsDailyCheck(bool settingsScene){
 // Do not race AP startup/teardown, scans, diagnostics or manual updates.
 if(!cfg.ssid[0]||probeBusy||scanPending||staPending||reconnectRequested||scanRequested||(settingsScene&&!server))return;
 bool valid=networkClockUsable();int64_t now=time(nullptr),mono=monotonicSeconds();
 bool wasWall=schedule.usesWallClock();int64_t oldDue=schedule.deadline();
 bool due=schedule.ready(valid,now,mono);
 if(wasWall!=schedule.usesWallClock()||oldDue!=schedule.deadline())logOtaSchedule();
 if(!due)return;
 schedule.start(now,mono);
 Serial.println("OTA: scheduled check");
 if(!launchFirmwareJob(2)){schedule.finish(false,valid,now,mono);logOtaSchedule();}
}
bool settingsInstallRequested(){return installRequested.load();}
void settingsInstallReady(){installReady.store(true);}


void otaBootProgress(int percent){
 TextPage page;
 char value[32];snprintf(value,sizeof value,"Downloading %d%%",percent);
 if(percent<0){page.add("CHECKING UPDATES",rgb(100,255,150));page.add("Checking firmware / Lua",rgb(220,220,220));}
 else{page.add("UPDATING FIRMWARE",rgb(100,255,150));page.add(value,rgb(220,220,220));}
 page.add("Do not power off",rgb(255,180,70));
 displayFrame(page);
}

int settingsTakeScriptLaunch(){int s=scriptLaunch;scriptLaunch=-1;return s;}
