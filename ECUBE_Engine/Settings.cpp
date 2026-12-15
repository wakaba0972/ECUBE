#include "Settings.h"
#include "Config.h"
#include "Version.h"
#include "NetworkCheck.h"
#include <esp32-hal-cpu.h>
void displayBacklight(bool on);
void displayBrightness(uint8_t percent);
#include "SmoothGlyph.h"
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <esp_system.h>
#include <cstring>
#include <cstdio>
const char* const sceneNames[SCENE_COUNT]={"Lenia Gyrorbium","ASCII Rain","3D Perlin Flyover","ASCII 3D Cross","ASCII Aquarium V2"};
namespace {
struct LegacyConfig {uint8_t order[5]; uint8_t mask, first; char ssid[33], pass[65];};
constexpr unsigned ALL_MASK=(1u<<SCENE_COUNT)-1;
// Previous six-animation layouts must retain their original byte sizes for NVS migration.
struct ConfigV2 {uint8_t order[6]; uint8_t mask, first; char ssid[33], pass[65];};
struct ConfigV3 : ConfigV2 {uint8_t lowHeat, brightness;};
struct Config {uint8_t order[SCENE_COUNT]={0,1,2,3,4}; uint8_t mask=ALL_MASK, first=0; char ssid[33]={}, pass[65]={}; uint8_t lowHeat=0, brightness=100;};
static_assert(sizeof(ConfigV2)==106 && sizeof(ConfigV3)==108 && sizeof(Config)==107,"Unexpected settings layout");
Config cfg; bool otaAuto=true; bool running=false, apOK=false; constexpr char apName[]="ECUBE"; char formToken[17]; WebServer* server=nullptr;
bool pageDirty=false, exitRequested=false;
uint32_t idleSince=0, failedSince=0;
bool idleTracking=false, failed=false;
bool cpuReduced=false;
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
bool save(const Config& c){Preferences p;if(!p.begin("ecube",false))return false;bool ok=p.putBytes("cfg4",&c,sizeof c)==sizeof c;p.end();return ok;}
bool authorized(){if(server->client().localIP()==WiFi.softAPIP())return true;server->send(403,"text/plain","Connect directly to ECUBE Wi-Fi.");return false;}
String pageHeader(const char* title){
 String h; h.reserve(7600);
 h+=F(R"HTML(<!doctype html><html lang='en'><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><meta name='color-scheme' content='dark'><title>ECUBE settings</title><style>
 :root{color-scheme:dark;--bg:#0b0e13;--card:#141922;--border:#293140;--muted:#a0aec0;--text:#edf2f8;--accent:#80e5c0}*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--text);font:15px/1.5 system-ui,-apple-system,sans-serif}main{max-width:640px;margin:auto;padding:28px 20px 48px}header{display:flex;align-items:center;justify-content:space-between;gap:12px;margin-bottom:26px}.brand{font-size:23px;font-weight:750;letter-spacing:.13em}.badge{font-size:11px;letter-spacing:.08em;color:var(--accent);border:1px solid #31584e;border-radius:20px;padding:5px 10px;background:#14251f}nav{display:flex;gap:5px;padding:5px;background:#111620;border:1px solid var(--border);border-radius:12px;margin-bottom:30px}nav a{flex:1;text-align:center;text-decoration:none;color:var(--muted);padding:10px 8px;border-radius:8px;font-weight:600}nav a[aria-current=page]{color:var(--text);background:#263242}h1{font-size:27px;line-height:1.2;margin:0 0 8px;letter-spacing:-.035em}p{color:var(--muted);margin:0 0 24px}fieldset{min-width:0;margin:0 0 20px;padding:18px;border:1px solid var(--border);background:var(--card);border-radius:14px}legend{padding:0 8px;font-weight:650;color:var(--text)}label{display:block;margin:0 0 15px;color:#c7d1df;font-size:13px;font-weight:550}label:last-child{margin-bottom:0}input:not([type=checkbox]),select{display:block;width:100%;min-width:0;margin-top:7px;padding:12px;border:1px solid #364154;border-radius:9px;background:#0d121a;color:var(--text);font:inherit;font-size:16px;min-height:46px}input::placeholder{color:#8491a4;font-size:13px}input[type=checkbox]{accent-color:var(--accent);width:18px;height:18px;vertical-align:middle;margin:0 7px 0 0}.fixed{display:flex;justify-content:space-between;align-items:center;gap:10px;padding:13px;background:#1b2530;border:1px dashed #3c4b5b;border-radius:9px;margin:0 0 15px;color:#cbd5e1;font-size:13px}.fixed strong{font-size:12px;color:var(--accent)}button{width:100%;min-height:48px;padding:12px 16px;border:0;border-radius:10px;background:var(--accent);color:#09251d;font:inherit;font-weight:750;cursor:pointer}button:hover{background:#a1f2d5}a:focus-visible,input:focus-visible,select:focus-visible,button:focus-visible{outline:2px solid var(--accent);outline-offset:3px}footer{margin-top:26px;text-align:center;color:var(--muted);font-size:12px}@media(max-width:380px){main{padding:20px 12px}fieldset{padding:12px}nav a{font-size:13px}}
 input[type=range]{accent-color:var(--accent);padding:0;border:0;background:transparent;min-height:32px} .rangehead{display:flex;justify-content:space-between;align-items:center} output{color:var(--accent);font-size:16px}
 </style></head><body><main><header><div class='brand'>ECUBE</div><span class='badge'>LOCAL SETTINGS</span></header><nav>)HTML");
 bool wifi=strcmp(title,"System settings")==0; bool firmware=strcmp(title,"Firmware")==0;
 h+=F("<a href='/'");if(!wifi&&!firmware)h+=F(" aria-current='page'");h+=F(">Animation pages</a><a href='/wifi'");if(wifi)h+=F(" aria-current='page'");h+=F(">System settings</a><a href='/firmware'");if(firmware)h+=F(" aria-current='page'");h+=F(">Firmware</a></nav><h1>");h+=title;h+=F("</h1>");return h;
}
void formStart(String& h,const char* action){h+="<form method='post' action='";h+=action;h+="'><input type='hidden' name='token' value='";h+=formToken;h+="'>";}
bool checkPost(){if(!authorized())return false;if(server->arg("token")!=formToken){server->send(403,"text/plain","Invalid form token. Reload settings.");return false;}return true;}
void savedPage(const char* path){server->sendHeader("Location",path);server->send(303,"text/plain","Saved");}
void root(){if(!authorized())return;String h=pageHeader("Animation pages");formStart(h,"/save-animations");h+=F("<p>All animations are enabled. Wi-Fi settings is always page 2.</p><fieldset><legend>Page order</legend>");for(int i=0;i<SCENE_COUNT;++i){if(i==1)h+=F("<div class='fixed'><span>Position 2: Wi-Fi settings</span><strong>FIXED</strong></div>");h+="<label>Position ";h+=String(i==0?1:i+2);h+=" <select name='o";h+=String(i);h+="'>";for(int j=0;j<SCENE_COUNT;++j){h+="<option value='";h+=String(j);h+="'";if(cfg.order[i]==j)h+=" selected";h+=">";h+=sceneNames[j];h+="</option>";}h+="</select></label>";}h+=F("</fieldset><label>Boot default <select name='first'>");for(int j=0;j<SCENE_COUNT;++j){h+="<option value='";h+=String(j);h+="'";if(cfg.first==j)h+=" selected";h+=">";h+=sceneNames[j];h+="</option>";}h+=F("</select></label><button>Save animation settings</button></form><footer>ECUBE Engine &middot; Local configuration</footer></main></body></html>");server->send(200,"text/html",h);}
void wifiPage(){if(!authorized())return;String h=pageHeader("System settings");formStart(h,"/save-wifi");h+=F("<p>Access point: ECUBE. Router credentials are used for the boot-time GitHub connectivity check. Wi-Fi is off during animation playback.</p><fieldset><legend>Router Wi-Fi (2.4 GHz)</legend><label>SSID <input name='ssid' maxlength='32' value='");h+=esc(cfg.ssid);h+=F("'></label><label>Password <input name='pass' type='password' maxlength='64' placeholder='Blank keeps existing password'></label><label><input type='checkbox' name='clear'> Clear password / open network</label></fieldset><fieldset><legend>Power &amp; display</legend><label>Power mode <select name='power'><option value='0'" );if(!cfg.lowHeat)h+=F(" selected");h+=F(">Performance priority (240 MHz)</option><option value='1'");if(cfg.lowHeat)h+=F(" selected");h+=F(">Low heat (160 MHz / 24 FPS)</option></select></label><label><span class='rangehead'>Screen brightness <output id='level'>");h+=String(cfg.brightness);h+=F("%</output></span><input type='range' name='brightness' min='0' max='100' step='1' value='");h+=String(cfg.brightness);h+=F("' oninput='document.getElementById(&quot;level&quot;).textContent=this.value+&quot;%&quot;'></label><p>0% turns off the animation backlight. The AP screen remains visible for recovery.</p></fieldset><button>Save system settings</button></form><footer>ECUBE Engine &middot; Local configuration</footer></main></body></html>");server->send(200,"text/html",h);}
void firmwarePage(){if(!authorized())return;String h=pageHeader("Firmware");h+=F("<fieldset><legend>Current version</legend><h2>v" ECUBE_VERSION "</h2><p>OTA preparation / diagnostics only. Firmware installation is not enabled in this build.</p><p>Last boot check: ");h+=esc(firmwareCheckStatus());h+=F("</p><p>Repository: ");h+=strlen(ECUBE_GITHUB_REPO)?esc(ECUBE_GITHUB_REPO):String("Not configured (GitHub connectivity probe)");h+=F("</p></fieldset>");formStart(h,"/save-firmware");h+=F("<fieldset><legend>Automatic updates</legend><label><input type='checkbox' name='auto' value='1'");if(otaAuto)h+=F(" checked");h+=F("> Enable automatic updates</label><p>In this diagnostic build the preference controls the boot connectivity check only. No firmware is downloaded or installed.</p></fieldset><button>Save preferences</button></form><footer>ECUBE Engine &middot; OTA preparation</footer></main></body></html>");server->send(200,"text/html",h);}
void submitFirmware(){if(!checkPost())return;bool value=server->hasArg("auto");Preferences p;if(!p.begin("ecube",false)){server->send(500,"text/plain","NVS unavailable");return;}bool ok=p.putBool("ota_auto",value)==1;p.end();if(!ok){server->send(500,"text/plain","NVS write failed");return;}otaAuto=value;savedPage("/firmware");}
void submitAnimations(){if(!checkPost())return;Config c=cfg;c.mask=ALL_MASK;for(int i=0;i<SCENE_COUNT;++i){String v=server->arg("o"+String(i));if(v.length()!=1||v[0]<'0'||v[0]>='0'+SCENE_COUNT){server->send(400,"text/plain","Invalid order");return;}c.order[i]=v[0]-'0';}String f=server->arg("first");if(f.length()!=1||f[0]<'0'||f[0]>='0'+SCENE_COUNT){server->send(400,"text/plain","Invalid default");return;}c.first=f[0]-'0';if(!valid(c)){server->send(400,"text/plain","Use each animation exactly once.");return;}if(!save(c)){server->send(500,"text/plain","NVS write failed");return;}cfg=c;savedPage("/");}
void submitWifi(){if(!checkPost())return;Config c=cfg;String power=server->arg("power"),brightness=server->arg("brightness");if((power!="0"&&power!="1")||brightness.length()==0||brightness.length()>3){server->send(400,"text/plain","Invalid power/display settings");return;}for(unsigned i=0;i<brightness.length();++i){if(brightness[i]<'0'||brightness[i]>'9'){server->send(400,"text/plain","Invalid brightness");return;}}long level=brightness.toInt();if(level>100){server->send(400,"text/plain","Invalid brightness");return;}c.lowHeat=power=="1";c.brightness=uint8_t(level);String s=server->arg("ssid"),p=server->arg("pass");if(s.length()>32||p.length()>64||(p.length()&&p.length()<8)){server->send(400,"text/plain","Invalid Wi-Fi credentials (password 8-64 characters or open network)");return;}if(s!=cfg.ssid)c.pass[0]=0;strlcpy(c.ssid,s.c_str(),sizeof c.ssid);if(server->hasArg("clear"))c.pass[0]=0;else if(p.length())strlcpy(c.pass,p.c_str(),sizeof c.pass);if(!save(c)){server->send(500,"text/plain","NVS write failed");return;}cfg=c;displayBrightness(cfg.brightness?cfg.brightness:15);savedPage("/wifi");}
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
   WiFi.persistent(false);
   Serial.println("AP: WiFi.mode(WIFI_AP)"); Serial.flush();
   running=WiFi.mode(WIFI_AP);
   if(!running){Serial.println("AP: mode failed"); WiFi.mode(WIFI_OFF); restoreCpu(); displayBacklight(true); return;}
   // Reduce RF power before starting the explicitly configured access point.
   bool powerOK=WiFi.setTxPower(WIFI_POWER_8_5dBm);
   Serial.printf("AP: tx power reduced=%d; softAP\n",powerOK); Serial.flush();
   apOK=WiFi.softAP(apName, nullptr, 1, false, 2);
   Serial.printf("AP: softAP result=%d heap=%u\n",apOK,(unsigned)ESP.getFreeHeap()); Serial.flush();
   if(apOK){Serial.println("AP: starting WebServer"); Serial.flush(); server=new(std::nothrow) WebServer(80);if(server){server->on("/",HTTP_GET,root);server->on("/firmware",HTTP_GET,firmwarePage);server->on("/save-firmware",HTTP_POST,submitFirmware);server->on("/wifi",HTTP_GET,wifiPage);server->on("/save-animations",HTTP_POST,submitAnimations);server->on("/save-wifi",HTTP_POST,submitWifi);server->begin();Serial.println("AP: WebServer ready"); Serial.flush();}}
   if(!apOK||!server){settingsStop();}
   else {idleSince=millis();idleTracking=true;}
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
     else {add(apName,rgb(100,255,150));add(WiFi.softAPIP().toString().c_str(),rgb(220,220,220));}
   } else if(!attempted && count==0){add("RUNNING...",rgb(220,220,220));pageDirty=true;}

 }
 void renderStrip(uint16_t* out,int y) override{
   memset(out,0,LCD_W*STRIP*2);
   for(int i=0;i<count;++i){
     int n=strlen(lines[i]);if(!n)continue;
     int w=count==1?17:(i==0?22:16),h=count==1?25:(i==0?32:24);
     const int gap=2;
     while(n*(w+gap)-gap>LCD_W-16 && w>1)--w;
     int advance=w+gap;
     int left=(LCD_W-(n*advance-gap))/2;
     int top=count==1?(LCD_H-h)/2:(i==0?80:132);
     for(int j=0;j<n;++j){int x=LCD_W-left-w-j*advance;smoothglyph::draw(out,y,x,top,w,h,lines[i][j],colors[i],true);}
   }
 }
 ~SettingsPage(){settingsStop();}
};
}
// Filter the retired animation (ID 5), retaining relative order and settings.
template<class Old> bool migrateOrder(Config& c,const Old& old,int count){
 unsigned seen=0;int n=0;
 if(old.first>=count)return false;
 for(int i=0;i<count;++i){unsigned id=old.order[i];if(id>=unsigned(count)||(seen&(1u<<id)))return false;seen|=1u<<id;if(id<SCENE_COUNT)c.order[n++]=id;}
 if(n!=SCENE_COUNT)return false;
 c.first=old.first<SCENE_COUNT?old.first:c.order[0];c.mask=ALL_MASK;
 memcpy(c.ssid,old.ssid,sizeof c.ssid);memcpy(c.pass,old.pass,sizeof c.pass);
 return valid(c);
}
bool settingsLoad(){
 Preferences p;if(!p.begin("ecube",true))return false;
 otaAuto=p.getBool("ota_auto",true);
 Config c;bool ok=p.getBytesLength("cfg4")==sizeof c&&p.getBytes("cfg4",&c,sizeof c)==sizeof c&&valid(c);
 bool migrated=false;
 if(!ok){c=Config{};ConfigV3 old{};if(p.getBytesLength("cfg3")==sizeof old&&p.getBytes("cfg3",&old,sizeof old)==sizeof old){c.lowHeat=old.lowHeat;c.brightness=old.brightness;ok=migrateOrder(c,old,6);migrated=ok;}}
 if(!ok){c=Config{};ConfigV2 old{};if(p.getBytesLength("cfg2")==sizeof old&&p.getBytes("cfg2",&old,sizeof old)==sizeof old){ok=migrateOrder(c,old,6);migrated=ok;}}
 if(!ok){c=Config{};LegacyConfig old{};if(p.getBytesLength("cfg1")==sizeof old&&p.getBytes("cfg1",&old,sizeof old)==sizeof old){ok=migrateOrder(c,old,5);migrated=ok;}}
 p.end();if(ok){c.mask=ALL_MASK;cfg=c;if(migrated&&!save(c))Serial.println("NVS migration save failed");}return ok;
}
int settingsDefault(){return cfg.first;}
int settingsNext(int current,int delta){int slots[SCENE_COUNT+1];slots[0]=cfg.order[0];slots[1]=SETTINGS_SCENE;for(int i=1;i<SCENE_COUNT;++i)slots[i+1]=cfg.order[i];int pos=0;for(int i=0;i<=SCENE_COUNT;++i)if(slots[i]==current)pos=i;return slots[(pos+(delta<0?-1:1)+SCENE_COUNT+1)%(SCENE_COUNT+1)];}
Animation* makeSettings(){return new(std::nothrow) SettingsPage;}
void settingsRadioOff(){WiFi.persistent(false);WiFi.mode(WIFI_OFF);}
bool settingsFrameDirty(){bool dirty=pageDirty;pageDirty=false;return dirty;}
bool settingsService(){
 if(server){
   server->handleClient();
   uint32_t now=millis();
   if(WiFi.softAPgetStationNum()>0)idleTracking=false;
   else if(!idleTracking){idleTracking=true;idleSince=now;}
   else if(uint32_t(now-idleSince)>=SETTINGS_AP_IDLE_MS){Serial.println("AP: idle timeout");exitRequested=true;}
 }
 if(failed && uint32_t(millis()-failedSince)>=SETTINGS_AP_ERROR_MS)exitRequested=true;
 return exitRequested;
}
void settingsStop(){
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

void settingsBootCheck(){firmwareBootCheck(cfg.ssid,cfg.pass,otaAuto);}
