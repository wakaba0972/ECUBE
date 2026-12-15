#include "NetworkCheck.h"
#include "Version.h"
#include "Settings.h"
#include "GitHubRoots.h"
#include <WiFi.h>
#include <NetworkClientSecure.h>
#include <HTTPClient.h>
#include <esp_ota_ops.h>
#include <time.h>
#include <cstring>
void displayBacklight(bool on);
namespace {
char status[64]="Not checked";
void report(const char* text,bool ok){snprintf(status,sizeof status,"%s",text);bootLine(text,ok?rgb(100,255,150):rgb(255,180,70));}
struct RadioGuard {
 ~RadioGuard(){WiFi.disconnect(false,false);settingsRadioOff();displayBacklight(true);}
};
}
const char* firmwareCheckStatus(){return status;}
void firmwareBootCheck(const char* ssid,const char* password,bool enabled){
 const esp_partition_t* current=esp_ota_get_running_partition();
 const esp_partition_t* next=esp_ota_get_next_update_partition(nullptr);
 Serial.printf("OTA partition: current=%s size=%u next=%s size=%u\n",current?current->label:"none",current?(unsigned)current->size:0,next?next->label:"none",next?(unsigned)next->size:0);
 if(!current||!next||current==next||current->size!=0x1e0000||next->size!=0x1e0000){report("[WARN] OTA partition mismatch",false);return;}
 bootLine("[ OK ] OTA partitions",rgb(100,255,150));
 if(!enabled){report("[SKIP] Auto check disabled",true);return;}
 if(!ssid||!*ssid){report("[SKIP] No router WiFi",true);return;}
 RadioGuard cleanup;
 WiFi.persistent(false);
 displayBacklight(false);delay(100);
 if(!WiFi.mode(WIFI_STA)){displayBacklight(true);report("[WARN] STA mode failed",false);return;}
 WiFi.setTxPower(WIFI_POWER_8_5dBm);
 displayBacklight(true);
 WiFi.setAutoReconnect(false);
 WiFi.begin(ssid,password);
 uint32_t started=millis();
 while(WiFi.status()!=WL_CONNECTED && millis()-started<5000)delay(50);
 if(WiFi.status()!=WL_CONNECTED){report("[WARN] WiFi timeout",false);return;}
 bootLine("[ OK ] Router WiFi",rgb(100,255,150));
 // TLS requires a plausible clock. Do not bypass certificate validation.
 configTime(0,0,"time.cloudflare.com","pool.ntp.org");
 started=millis();while(time(nullptr)<1704067200 && millis()-started<4000)delay(50);
 if(time(nullptr)<1704067200){report("[WARN] NTP timeout",false);return;}
 NetworkClientSecure client;
 client.setCACert(GITHUB_ROOTS);
 client.setHandshakeTimeout(5);
 HTTPClient http;
 http.setConnectTimeout(5000);http.setTimeout(5000);http.setReuse(false);
 String url="https://api.github.com/rate_limit";
 if(strlen(ECUBE_GITHUB_REPO))url=String("https://api.github.com/repos/")+ECUBE_GITHUB_REPO+"/releases/latest";
 if(!http.begin(client,url)){report("[WARN] HTTPS setup failed",false);return;}
 http.setUserAgent("ECUBE-Engine/" ECUBE_VERSION);
 http.addHeader("Accept","application/vnd.github+json");
 int code=http.GET();
 Serial.printf("GitHub HTTPS status=%d heap=%u largest=%u\n",code,(unsigned)ESP.getFreeHeap(),(unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
 http.end();client.stop();
 if(code==200)report("[ OK ] GitHub HTTPS",true);
 else if(code==404 && strlen(ECUBE_GITHUB_REPO))report("[WARN] No public release",false);
 else {char msg[40];snprintf(msg,sizeof msg,"[WARN] GitHub HTTP %d",code);report(msg,false);}
}
