#include "NetworkCheck.h"
#include "OTA.h"
#include "Version.h"
#include "Settings.h"
#include "GitHubRoots.h"
#include <WiFi.h>
#include <NetworkClientSecure.h>
#include <HTTPClient.h>
#include <esp_ota_ops.h>
#include <esp_netif.h>
#include <esp_crt_bundle.h>
#include <esp_http_client.h>
#include <esp_system.h>
#include <mbedtls/x509_crt.h>
#include <strings.h>
#include <time.h>
#include <sys/time.h>
#include <Preferences.h>
#include "HttpDate.h"
#include <atomic>
#include <cstring>
void displayBacklight(bool on);
namespace {
char status[64]="Not checked";
std::atomic<int> reason{0};
std::atomic<bool> associated{false};
// Clock sources are references, not authorization to install firmware.
enum ClockSource { NoClock, NtpClock, HttpClock, BrowserClock, SavedClock, TlsClock, RunningClock };
std::atomic<int> clockSource{NoClock};
constexpr int64_t MIN_TIME=1704067200LL, MAX_TIME=4102444800LL;
bool plausible(int64_t t){return t>=MIN_TIME && t<MAX_TIME;}
int64_t savedTime(){Preferences p;if(!p.begin("ecube",true))return 0;int64_t t=p.getLong64("ota_time",0);p.end();return plausible(t)?t:0;}
bool applyTime(int64_t t,ClockSource source){
 if(!plausible(t))return false;
 timeval tv={};tv.tv_sec=(time_t)t;if(settimeofday(&tv,nullptr)!=0)return false;
 clockSource=source;Serial.printf("Clock: source=%d epoch=%lld\n",(int)source,(long long)t);return true;
}
void saveTlsTime(int64_t t){
 if(!plausible(t))return;int64_t old=savedTime();if(old && t<old+86400)return;
 Preferences p;if(p.begin("ecube",false)){p.putLong64("ota_time",t);p.end();}
}
constexpr char RAW_HOST[]="raw.githubusercontent.com";
// DNS policy is stored separately from cfg4 to preserve old settings.
int dnsMode=0; // 0: DHCP + fallback, 1: DHCP only, 2: manual
IPAddress manual1(8,8,8,8),manual2(8,8,4,4);
bool validIP(const IPAddress& ip){return ip!=IPAddress(0,0,0,0)&&ip!=IPAddress(255,255,255,255)&&ip[0]!=0&&ip[0]!=127&&ip[0]<224;}
bool resolveRaw(IPAddress& ip){
 ip=IPAddress(0,0,0,0);int rc=WiFi.hostByName(RAW_HOST,ip);
 Serial.printf("DNS: host=%s rc=%d ip=%s\n",RAW_HOST,rc,ip.toString().c_str());
 return rc==1&&validIP(ip);
}
bool setDnsPair(const IPAddress& a,const IPAddress& b){
 esp_netif_t* sta=esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
 if(!sta)return false;
 esp_netif_dns_info_t d1={},d2={};
 d1.ip.type=ESP_IPADDR_TYPE_V4;d1.ip.u_addr.ip4.addr=(uint32_t)a;
 d2.ip.type=ESP_IPADDR_TYPE_V4;d2.ip.u_addr.ip4.addr=(uint32_t)b;
 bool ok1=esp_netif_set_dns_info(sta,ESP_NETIF_DNS_MAIN,&d1)==ESP_OK;
 bool ok2=esp_netif_set_dns_info(sta,ESP_NETIF_DNS_BACKUP,&d2)==ESP_OK;
 Serial.printf("DNS: set primary=%s (%d) secondary=%s (%d)\n",a.toString().c_str(),ok1,b.toString().c_str(),ok2);
 return ok1&&ok2;
}
bool tcpProbe(const IPAddress& ip){
 WiFiClient tcp;bool ok=tcp.connect(ip,443,4000);tcp.stop();
 Serial.printf("TCP: %s:443 %s\n",ip.toString().c_str(),ok?"OK":"FAILED");return ok;
}
void loadDnsPolicy(){
 Preferences p;if(!p.begin("ecube",true))return;
 dnsMode=p.getUChar("dns_mode",0);if(dnsMode>2)dnsMode=0;
 IPAddress a,b;if(a.fromString(p.getString("dns1","8.8.8.8"))&&validIP(a))manual1=a;
 if(b.fromString(p.getString("dns2","8.8.4.4"))&&validIP(b))manual2=b;p.end();
}
bool prepareDns(IPAddress& ip){
 loadDnsPolicy();networkPrintRoute();
 // Prefer STA for outbound traffic; AP stays available for local clients.
 esp_netif_t* sta=esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
 if(sta){esp_err_t err=esp_netif_set_default_netif(sta);Serial.printf("STA default route: %s\n",esp_err_to_name(err));}
 if(dnsMode==2){if(!setDnsPair(manual1,manual2))return false;return resolveRaw(ip);}
 if(resolveRaw(ip))return true;
 if(dnsMode==1)return false;
 Serial.println("DNS: DHCP resolution failed; trying Google DNS");
 if(setDnsPair(IPAddress(8,8,8,8),IPAddress(8,8,4,4))&&resolveRaw(ip))return true;
 Serial.println("DNS: retry with secondary first");
 return setDnsPair(IPAddress(8,8,4,4),IPAddress(8,8,8,8))&&resolveRaw(ip);
}
int64_t httpTime(const char* url){
 WiFiClient client;HTTPClient http;http.setConnectTimeout(3000);http.setTimeout(3000);http.setReuse(false);
 http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
 if(!http.begin(client,url))return 0;
 const char* keys[]={"Date"};http.collectHeaders(keys,1);http.addHeader("Cache-Control","no-cache");
 int code=http.sendRequest("HEAD");String date=http.header("Date");http.end();client.stop();
 Serial.printf("HTTP time: %s status=%d Date=%s\n",url,code,date.c_str());
 if(code<200||code>=400)return 0;return ecubeHttpDate(date.c_str());
}
bool syncClock(){
 if(plausible(time(nullptr))){if(clockSource==NoClock)clockSource=RunningClock;return true;}
 // HTTP Date was attempted first. Keep short NTP as a fallback only when
 // no plausible running clock exists, then try the previous TLS time.
 configTime(0,0,"time.google.com","time.cloudflare.com","pool.ntp.org");
 uint32_t started=millis();while(!plausible(time(nullptr))&&millis()-started<3000)delay(50);
 if(plausible(time(nullptr))){clockSource=NtpClock;return true;}
 return applyTime(savedTime(),SavedClock);
}
struct HeadResult { int code=-1; char date[96]={}; };
esp_err_t headEvent(esp_http_client_event_t* e){
 if(e->event_id==HTTP_EVENT_ON_HEADER && e->user_data && e->header_key && e->header_value && strcasecmp(e->header_key,"Date")==0){
  auto* r=static_cast<HeadResult*>(e->user_data);snprintf(r->date,sizeof r->date,"%s",e->header_value);
 }
 return ESP_OK;
}
HeadResult verifiedHeadOnce(const char* url,const char* pem){
 HeadResult r;
 esp_http_client_config_t cfg={};
 cfg.url=url;cfg.method=HTTP_METHOD_HEAD;cfg.timeout_ms=8000;cfg.disable_auto_redirect=true;
 cfg.event_handler=headEvent;cfg.user_data=&r;cfg.user_agent="ECUBE-Engine/" ECUBE_VERSION;
 cfg.skip_cert_common_name_check=false;
 if(pem)cfg.cert_pem=pem;
 else {
#if defined(CONFIG_MBEDTLS_CERTIFICATE_BUNDLE) && CONFIG_MBEDTLS_CERTIFICATE_BUNDLE
  cfg.crt_bundle_attach=esp_crt_bundle_attach;
#else
  return r;
#endif
 }
 esp_http_client_handle_t h=esp_http_client_init(&cfg);
 if(!h){Serial.println("TLS: HTTP client init failed");return r;}
 esp_err_t err=esp_http_client_perform(h);
 if(err==ESP_OK)r.code=esp_http_client_get_status_code(h);
 else {
  int tls=0,flags=0;esp_err_t detail=esp_http_client_get_and_clear_last_tls_error(h,&tls,&flags);
  Serial.printf("TLS: HTTP error=%s detail=%s mbedTLS=%d verify_flags=0x%08x\n",esp_err_to_name(err),esp_err_to_name(detail),tls,(unsigned)flags);
  if(flags){char info[384]={};mbedtls_x509_crt_verify_info(info,sizeof info,"  ",(uint32_t)flags);Serial.print(info);}
 }
 esp_http_client_cleanup(h);return r;
}
HeadResult verifiedHead(const char* url){
 Serial.printf("TLS: SDK=%s endpoint=%s\n",esp_get_idf_version(),url);
#if defined(CONFIG_MBEDTLS_CERTIFICATE_BUNDLE) && CONFIG_MBEDTLS_CERTIFICATE_BUNDLE
 Serial.println("TLS: SDK built-in CA bundle (no custom binary)");
 HeadResult r=verifiedHeadOnce(url,nullptr);if(r.code>0)return r;
#else
 Serial.println("TLS: SDK bundle not enabled; using PEM roots");
 HeadResult r;
#endif
 for(size_t i=0;i<sizeof ECUBE_PEM_GROUPS/sizeof ECUBE_PEM_GROUPS[0];++i){
  Serial.printf("TLS: PEM fallback group=%u roots=%u heap=%u\n",(unsigned)(i+1),ECUBE_PEM_GROUPS[i].count,(unsigned)ESP.getFreeHeap());
  r=verifiedHeadOnce(url,ECUBE_PEM_GROUPS[i].pem);if(r.code>0)return r;
 }
 return r;
}
void report(const char* text,bool ok){snprintf(status,sizeof status,"%s",text);bootLine(text,ok?rgb(100,255,150):rgb(255,180,70));}
struct RadioGuard {~RadioGuard(){WiFi.disconnect(false,false);settingsRadioOff();displayBacklight(true);}};
}
void networkPrintRoute(){
 Serial.printf("STA route: IP=%s mask=%s gateway=%s DNS1=%s DNS2=%s\n",WiFi.localIP().toString().c_str(),WiFi.subnetMask().toString().c_str(),WiFi.gatewayIP().toString().c_str(),WiFi.dnsIP(0).toString().c_str(),WiFi.dnsIP(1).toString().c_str());
}
void networkEventsInit(){
 static bool initialized=false;if(initialized)return;initialized=true;
 WiFi.onEvent([](WiFiEvent_t event, WiFiEventInfo_t info){
  switch(event){
   case ARDUINO_EVENT_WIFI_STA_CONNECTED: associated=true;reason=0;Serial.println("STA: associated; waiting for IP");break;
   case ARDUINO_EVENT_WIFI_STA_GOT_IP: Serial.println("STA: got IP");break;
   case ARDUINO_EVENT_WIFI_STA_DISCONNECTED: associated=false;reason=info.wifi_sta_disconnected.reason;Serial.printf("STA: disconnected reason=%d\n",reason.load());break;
   case ARDUINO_EVENT_WIFI_STA_STOP: associated=false;break;
   default:break;
  }
 });
}
void networkResetDiagnostics(){reason=0;associated=false;}
int networkDisconnectReason(){return reason.load();}
bool networkAssociated(){return associated.load();}
const char* firmwareCheckStatus(){return status;}
// Does not change radio mode. Used by boot and manual Web diagnostic.
const char* networkClockSource(){
 switch(clockSource.load()){case NtpClock:return "NTP";case HttpClock:return "HTTP Date (approximate)";case BrowserClock:return "Browser (approximate)";case SavedClock:return "Saved time (approximate)";case TlsClock:return "GitHub HTTPS Date";case RunningClock:return "Running clock";default:return "Not synchronized";}
}
bool networkSetBrowserTime(int64_t t){return applyTime(t,BrowserClock);}
bool networkSyncHttpClock(){
 const char* urls[]={"http://www.google.com/","http://www.cloudflare.com/"};
 for(const char* url:urls){int64_t t=httpTime(url);if(applyTime(t,HttpClock))return true;}
 return false;
}
bool networkClockUsable(){
 int source=clockSource.load();
 return plausible(time(nullptr))&&(source==HttpClock||source==TlsClock||source==BrowserClock||source==NtpClock);
}
bool networkGitHubProbe(char* result,size_t capacity,bool extraHosts){
 if(WiFi.status()!=WL_CONNECTED){snprintf(result,capacity,"Router WiFi not connected");return false;}
 IPAddress ip;
 bool dnsOK=prepareDns(ip);
 // Apply saved DNS policy and STA route before attempting HTTP Date.
 networkSyncHttpClock();
 if(!dnsOK){
  // Sample IP from the user's nslookup: diagnostic only, never used for TLS/OTA.
  bool reachable=tcpProbe(IPAddress(185,199,108,133));
  snprintf(result,capacity,reachable?"DNS failed; direct TCP 443 OK":"DNS failed; sample IP TCP 443 failed");return false;
 }
 if(!tcpProbe(ip)){snprintf(result,capacity,"DNS OK; TCP 443 failed");return false;}
 if(!syncClock()){snprintf(result,capacity,"Time sync failed (HTTP/NTP); use browser sync");return false;}
 Serial.printf("Clock: %s epoch=%lld\n",networkClockSource(),(long long)time(nullptr));
 Serial.printf("GitHub DNS: %s\n",ip.toString().c_str());
 String url="https://raw.githubusercontent.com/" ECUBE_GITHUB_REPO "/main/ota/latest.json";
 HeadResult raw=verifiedHead(url.c_str());int code=raw.code;
 if(code>0)Serial.println("TLS: verified HTTPS response received");
 Serial.printf("GitHub Raw HTTPS status=%d heap=%u largest=%u\n",code,(unsigned)ESP.getFreeHeap(),(unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
 if(code==200||code==404){int64_t t=ecubeHttpDate(raw.date);if(applyTime(t,TlsClock))saveTlsTime(t);
  snprintf(result,capacity,code==200?"GitHub HTTPS OK (index found)":"GitHub HTTPS OK (no index yet / 404)");
  if(extraHosts){
   // Independent fresh clients: never reuse TLS state across different hosts.
   const char* urls[]={"https://github.com/" ECUBE_GITHUB_REPO "/releases","https://release-assets.githubusercontent.com/"};
   bool allVerified=true;
   for(const char* target:urls){
    int response=verifiedHead(target).code;
    if(response<=0)allVerified=false;
    Serial.printf("TLS endpoint: %s HTTP=%d %s\n",target,response,response>0?"verified":"FAILED");
   }
   if(!allVerified)snprintf(result,capacity,"Raw HTTPS OK; release host check failed (see Serial)");
  }
  return true;}
 if(code<0)snprintf(result,capacity,"TLS/HTTPS failed; see Serial verify_flags");
 else snprintf(result,capacity,"GitHub HTTP %d",code);
 return false;
}
bool firmwareBootCheck(const char* ssid,const char* password){
 const esp_partition_t* current=esp_ota_get_running_partition();
 const esp_partition_t* next=esp_ota_get_next_update_partition(nullptr);
 Serial.printf("OTA partition: current=%s size=%u next=%s size=%u\n",current?current->label:"none",current?(unsigned)current->size:0,next?next->label:"none",next?(unsigned)next->size:0);
 if(!current||!next||current==next||current->size!=0x1e0000||next->size!=0x1e0000){report("[WARN] OTA partition mismatch",false);return false;}
 bootLine("[ OK ] OTA partitions",rgb(100,255,150));
 if(!ssid||!*ssid){report("[SKIP] No router WiFi",true);return false;}
 RadioGuard cleanup;networkEventsInit();networkResetDiagnostics();
 WiFi.persistent(false);displayBacklight(false);delay(100);
 if(!WiFi.mode(WIFI_STA)){displayBacklight(true);report("[WARN] STA mode failed",false);return false;}
 WiFi.setTxPower(WIFI_POWER_8_5dBm);displayBacklight(true);WiFi.setAutoReconnect(false);
 Serial.printf("STA: SSID=\"%s\", password length=%u\n",ssid,(unsigned)strlen(password));
 WiFi.begin(ssid,password);
 uint32_t started=millis();while(WiFi.status()!=WL_CONNECTED && millis()-started<15000)delay(50);
 if(WiFi.status()!=WL_CONNECTED){Serial.printf("STA timeout: status=%d reason=%d associated=%d\n",(int)WiFi.status(),networkDisconnectReason(),networkAssociated());report("[WARN] WiFi timeout",false);return false;}
 Serial.printf("STA: IP=%s RSSI=%d dBm\n",WiFi.localIP().toString().c_str(),WiFi.RSSI());
 networkPrintRoute();
 bootLine("[ OK ] Router WiFi",rgb(100,255,150));
 if(otaKeyReady()){bool ok=otaBootUpdate();snprintf(status,sizeof status,"%s",ok?"Firmware check complete":"OTA check failed (see Serial)");return ok;}
 char result[100];bool ok=networkGitHubProbe(result,sizeof result);Serial.println(result);report(ok?"[ OK ] GitHub HTTPS":"[WARN] GitHub HTTPS failed",ok);bootLine("[INFO] OTA key not configured",rgb(255,180,70));snprintf(status,sizeof status,"OTA signing key not configured");return false;
}
