#include "OTA.h"
#include "OtaSafety.h"
#include "OtaResume.h"
#include "OtaPublicKey.h"
#include "Version.h"
#include "NetworkCheck.h"
#include "Settings.h"
#include <esp_http_client.h>
#include <esp_crt_bundle.h>
#include <esp_ota_ops.h>
#include <mbedtls/pk.h>
#include <mbedtls/sha256.h>
#include <cJSON.h>
#include <atomic>
#include <memory>
#include <cstring>
#include <cmath>
#include <strings.h>
void otaBootProgress(int percent);
namespace {
constexpr unsigned MAX_VERSIONS=20, MAX_INDEX=16384, SLOT=0x1e0000;
constexpr int HTTP_RX=8192, HTTP_TX=8192;
constexpr size_t MAX_REDIRECT_URL=4096;
FirmwareEntry entries[MAX_VERSIONS]; unsigned count=0;
std::atomic<int> progress{-1};
constexpr char INDEX[]="https://raw.githubusercontent.com/" ECUBE_GITHUB_REPO "/main/ota/versions.json";
struct Http { esp_http_client_handle_t h=nullptr; String location; bool badLocation=false;
 ~Http(){close();} void close(){if(h){esp_http_client_close(h);esp_http_client_cleanup(h);h=nullptr;}}
};
esp_err_t header(esp_http_client_event_t* e){
 if(e->event_id==HTTP_EVENT_ON_HEADER && e->header_key && e->header_value && !strcasecmp(e->header_key,"Location")){
  auto* h=static_cast<Http*>(e->user_data);size_t n=strlen(e->header_value);
  if(n>MAX_REDIRECT_URL)h->badLocation=true;else {h->location=e->header_value;if(h->location.length()!=n)h->badLocation=true;}
 }return ESP_OK;
}
bool allowed(const String& u){return u.startsWith("https://raw.githubusercontent.com/" ECUBE_GITHUB_REPO "/main/ota/")||u.startsWith("https://github.com/" ECUBE_GITHUB_REPO "/releases/download/")||u.startsWith("https://release-assets.githubusercontent.com/")||u.startsWith("https://objects.githubusercontent.com/");}
// New verified TLS session at each redirect; never accept arbitrary HTTP or host.
bool openGet(Http& c,String url,int64_t& length){
 for(int r=0;r<4;r++){
  if(url.length()>MAX_REDIRECT_URL||!allowed(url)){Serial.println("OTA GET: rejected URL");return false;}
  c.close();c.location="";c.badLocation=false;
  esp_http_client_config_t cfg={};cfg.url=url.c_str();cfg.method=HTTP_METHOD_GET;cfg.timeout_ms=12000;cfg.disable_auto_redirect=true;cfg.event_handler=header;cfg.user_data=&c;cfg.user_agent="ECUBE-Engine/" ECUBE_VERSION;cfg.buffer_size=HTTP_RX;cfg.buffer_size_tx=HTTP_TX;cfg.skip_cert_common_name_check=false;
#if defined(CONFIG_MBEDTLS_CERTIFICATE_BUNDLE) && CONFIG_MBEDTLS_CERTIFICATE_BUNDLE
  cfg.crt_bundle_attach=esp_crt_bundle_attach;
#else
  return false;
#endif
  Serial.printf("OTA GET: hop=%d URL length=%u RX=%d TX=%d heap=%u largest=%u\n",r,(unsigned)url.length(),HTTP_RX,HTTP_TX,(unsigned)ESP.getFreeHeap(),(unsigned)ESP.getMaxAllocHeap());
  c.h=esp_http_client_init(&cfg);if(!c.h){Serial.println("OTA GET: client init failed");return false;}
  esp_err_t rc=esp_http_client_set_header(c.h,"Accept-Encoding","identity");
  if(rc==ESP_OK)rc=esp_http_client_set_header(c.h,"Cache-Control","no-cache");
  if(rc==ESP_OK)rc=esp_http_client_open(c.h,0);
  if(rc!=ESP_OK){Serial.printf("OTA GET: request/open failed: %s\n",esp_err_to_name(rc));return false;}
  length=esp_http_client_fetch_headers(c.h);int code=esp_http_client_get_status_code(c.h);
  Serial.printf("OTA GET: HTTP=%d length=%lld\n",code,(long long)length);
  if(code==200)return length>=0;
  if(code==301||code==302||code==303||code==307||code==308){
   Serial.printf("OTA GET: redirect Location length=%u rejected=%d\n",(unsigned)c.location.length(),c.badLocation||!allowed(c.location));
   if(!c.badLocation&&allowed(c.location)){url=c.location;continue;}
  }
  Serial.println("OTA GET: unexpected response or rejected redirect");return false;
 }Serial.println("OTA GET: redirect limit reached");return false;
}
int nibble(char x){if(x>='0'&&x<='9')return x-'0';if(x>='a'&&x<='f')return x-'a'+10;return -1;}
bool hexDecode(const char* s,uint8_t* out,size_t n){if(!s||strlen(s)!=n*2)return false;for(size_t i=0;i<n;i++){int a=nibble(s[2*i]),b=nibble(s[2*i+1]);if(a<0||b<0)return false;out[i]=(a<<4)|b;}return true;}
const char* str(cJSON* x,const char* k){cJSON* v=cJSON_GetObjectItemCaseSensitive(x,k);return cJSON_IsString(v)?v->valuestring:nullptr;}
bool number(cJSON* x,const char* k,uint32_t& n){cJSON* v=cJSON_GetObjectItemCaseSensitive(x,k);if(!cJSON_IsNumber(v)||!std::isfinite(v->valuedouble)||v->valuedouble<0||v->valuedouble>2147483647||floor(v->valuedouble)!=v->valuedouble)return false;n=(uint32_t)v->valuedouble;return true;}
bool eq(const char* a,const char* b){return a&&strcmp(a,b)==0;}
bool versionValid(const char* s,uint32_t build){char expected[24];snprintf(expected,sizeof expected,"%lu.%lu",(unsigned long)(build/100),(unsigned long)(build%100));return eq(s,expected);}
using Json=std::unique_ptr<cJSON,decltype(&cJSON_Delete)>;
bool verify(const char* payload,const char* signature){
 if(!otaKeyReady()||!payload||!signature)return false;
 size_t len=strlen(signature);if(len<16||len>160||len%2)return false;uint8_t sig[80],hash[32];if(!hexDecode(signature,sig,len/2))return false;
 if(mbedtls_sha256((const unsigned char*)payload,strlen(payload),hash,0)!=0)return false;
 mbedtls_pk_context pk;mbedtls_pk_init(&pk);
 int rc=mbedtls_pk_parse_public_key(&pk,(const unsigned char*)ECUBE_OTA_PUBLIC_KEY,strlen(ECUBE_OTA_PUBLIC_KEY)+1);
 if(!rc)rc=mbedtls_pk_verify(&pk,MBEDTLS_MD_SHA256,hash,sizeof hash,sig,len/2);
 mbedtls_pk_free(&pk);Serial.printf("OTA catalog signature: %d\n",rc);return rc==0;
}
bool parseIndex(const char* data){
 Json envelope(cJSON_ParseWithOpts(data,nullptr,1),cJSON_Delete);if(!envelope)return false;
 const char* payload=str(envelope.get(),"payload"),*sig=str(envelope.get(),"signature");if(!verify(payload,sig))return false;
 Json doc(cJSON_ParseWithOpts(payload,nullptr,1),cJSON_Delete);if(!doc)return false;
 uint32_t protocol;if(!number(doc.get(),"protocol",protocol)||protocol!=1||!eq(str(doc.get(),"hardware"),ECUBE_HARDWARE)||!eq(str(doc.get(),"partition"),ECUBE_PARTITION))return false;
 cJSON* list=cJSON_GetObjectItemCaseSensitive(doc.get(),"versions");if(!cJSON_IsArray(list))return false;
 unsigned n=cJSON_GetArraySize(list);if(!n||n>MAX_VERSIONS)return false;
 FirmwareEntry tmp[MAX_VERSIONS]={};uint32_t previous=UINT32_MAX;
 for(unsigned i=0;i<n;i++){
  cJSON* row=cJSON_GetArrayItem(list,i);auto& e=tmp[i];const char* version=str(row,"version"),*sha=str(row,"sha256");uint8_t digest[32];
  if(!number(row,"build",e.build)||e.build<65||e.build>=previous||!versionValid(version,e.build)||!number(row,"size",e.size)||!e.size||e.size>SLOT||!hexDecode(sha,digest,32))return false;
  previous=e.build;strlcpy(e.version,version,sizeof e.version);strlcpy(e.sha256,sha,sizeof e.sha256);
 }
 memcpy(entries,tmp,n*sizeof(FirmwareEntry));count=n;return true;
}
bool readIndex(){
 std::unique_ptr<char[]> data(new(std::nothrow) char[MAX_INDEX+1]);if(!data)return false;
 {Http c;int64_t len;if(!openGet(c,INDEX,len)||len>MAX_INDEX)return false;unsigned used=0;uint32_t start=millis();
  while(len<=0 || used<(uint64_t)len){
   if(used==MAX_INDEX||millis()-start>45000)return false;
   size_t want=MAX_INDEX-used;if(len>0&&want>(uint64_t)len-used)want=(uint64_t)len-used;
   int n=esp_http_client_read(c.h,data.get()+used,want);if(n<0)return false;if(!n){if(esp_http_client_is_complete_data_received(c.h))break;return false;}used+=n;
  }
  if(!esp_http_client_is_complete_data_received(c.h))return false;
  if(!used||(len>0&&used!=(uint64_t)len)||memchr(data.get(),0,used))return false;data[used]=0;
 }
 return parseIndex(data.get());
}
struct ProgressGuard{~ProgressGuard(){progress=-1;}};
struct TransferGuard{bool success=false;~TransferGuard(){if(!success)otaSafetyTransferFailed();}};
struct Writer{esp_ota_handle_t handle=0;bool active=false;~Writer(){if(active)esp_ota_abort(handle);}};
struct Hash{mbedtls_sha256_context ctx;Hash(){mbedtls_sha256_init(&ctx);}~Hash(){mbedtls_sha256_free(&ctx);}};
}
bool otaKeyReady(){return strlen(ECUBE_OTA_PUBLIC_KEY)>0;}
unsigned otaCount(){return count;}
FirmwareEntry otaEntry(unsigned i){return i<count?entries[i]:FirmwareEntry{};}
int otaProgress(){return progress.load();}
bool otaRefresh(char* result,size_t cap){
 count=0;if(!otaKeyReady()){snprintf(result,cap,"OTA signing key not configured (see README)");return false;}
 if(!networkGitHubProbe(result,cap,false))return false;
 if(!readIndex()){snprintf(result,cap,"No valid signed catalog (missing or invalid)");return false;}
 snprintf(result,cap,"%u verified versions; latest v%s",count,entries[0].version);return true;
}
static bool installLatest(const FirmwareEntry& e,bool bootDisplay,char* result,size_t cap){
 if(e.build<=ECUBE_BUILD){snprintf(result,cap,"Version not eligible");return false;}
 const esp_partition_t* running=esp_ota_get_running_partition();const esp_partition_t* target=esp_ota_get_next_update_partition(nullptr);
 if(!running||!target||running==target||running->size!=SLOT||target->size!=SLOT||e.size>target->size){snprintf(result,cap,"OTA partition mismatch");return false;}
 ProgressGuard pg;progress=0;
 snprintf(result,cap,"Download or verification failed; current firmware retained");
 String url="https://github.com/" ECUBE_GITHUB_REPO "/releases/download/v";url+=e.version;url+="/firmware.bin";
 Http c;int64_t len;if(!openGet(c,url,len)||(len>0&&len!=e.size))return false;
 if(!otaSafetyBeforeWrite(e.build)){snprintf(result,cap,"OTA recovery journal unavailable; update deferred");return false;}
 TransferGuard transfer;
 Writer w;if(esp_ota_begin(target,e.size,&w.handle)!=ESP_OK)return false;w.active=true;
 Hash sha;if(mbedtls_sha256_starts(&sha.ctx,0)!=0)return false;
 std::unique_ptr<uint8_t[]> buffer(new(std::nothrow) uint8_t[4096]);if(!buffer)return false;
 int lastLcdProgress=-1;uint32_t used=0,start=millis();
 while(used<e.size){
  if(millis()-start>300000){Serial.println("OTA stream: deadline exceeded");return false;}
  int n=esp_http_client_read(c.h,(char*)buffer.get(),min((uint32_t)4096,e.size-used));if(n<=0){Serial.printf("OTA stream: read=%d at %lu/%lu\n",n,(unsigned long)used,(unsigned long)e.size);return false;}
  if(mbedtls_sha256_update(&sha.ctx,buffer.get(),n)!=0||esp_ota_write(w.handle,buffer.get(),n)!=ESP_OK)return false;
  used+=n;int p=used*99/e.size;if(p!=progress.load()){progress=p;if(bootDisplay && p/5!=lastLcdProgress){lastLcdProgress=p/5;otaBootProgress(p);}Serial.printf("OTA %d%% (%lu/%lu) heap=%u\n",p,(unsigned long)used,(unsigned long)e.size,(unsigned)ESP.getFreeHeap());}delay(1);
 }
 // For chunked transfers, require end-of-message and no trailing bytes.
 if(!esp_http_client_is_complete_data_received(c.h)){char extra;int n=esp_http_client_read(c.h,&extra,1);if(n!=0||!esp_http_client_is_complete_data_received(c.h))return false;}
 c.close();uint8_t hash[32],expected[32];if(mbedtls_sha256_finish(&sha.ctx,hash)!=0||!hexDecode(e.sha256,expected,32)||memcmp(hash,expected,32))return false;
 esp_err_t end=esp_ota_end(w.handle);w.active=false;if(end!=ESP_OK){Serial.printf("OTA image invalid: %s\n",esp_err_to_name(end));return false;}
 if(!otaSafetyStage(running,target,e.build)){snprintf(result,cap,"Cannot persist OTA trial; current firmware retained");return false;}
 if(!otaResumeStage(e.build,target->address)){otaSafetyCancelStage();otaResumeClear();snprintf(result,cap,"Cannot persist OTA scene handoff; current firmware retained");return false;}
 esp_err_t rc=esp_ota_set_boot_partition(target);
 if(rc!=ESP_OK){Serial.printf("OTA boot select: %s\n",esp_err_to_name(rc));otaSafetyCancelStage();otaResumeClear();return false;}
 transfer.success=true;
 progress=100;snprintf(result,cap,"Installed v%s; rebooting",e.version);Serial.println(result);return true;
}
bool otaUpdateLatest(bool bootDisplay,bool (*prepareInstall)(),bool& installed,char* result,size_t cap){
 installed=false;
 if(!otaRefresh(result,cap))return false;
 const FirmwareEntry latest=entries[0];
 if(latest.build<=ECUBE_BUILD){snprintf(result,cap,latest.build==ECUBE_BUILD?"Firmware up to date (v%s)":"No newer signed release (current v%s)",ECUBE_VERSION);return true;}
 if(!otaSafetyAllows(latest.build)){snprintf(result,cap,"OTA blocked by safety journal; publish a newer build");return false;}
 if(!settingsEnsurePersisted()){snprintf(result,cap,"NVS settings verification failed; update deferred");return false;}
 if(prepareInstall&&!prepareInstall()){snprintf(result,cap,"Cannot safely pause animation; update deferred");return false;}
 if(bootDisplay)bootLine("[INFO] Downloading firmware",rgb(100,255,150));
 installed=installLatest(latest,bootDisplay,result,cap);
 return installed;
}
bool otaBootUpdate(){
 char msg[120];bool installed=false;
 bool ok=otaUpdateLatest(true,nullptr,installed,msg,sizeof msg);
 Serial.println(msg);
 if(installed){bootLine("[ OK ] OTA installed",rgb(100,255,150));delay(500);ESP.restart();}
 bootLine(ok?"[ OK ] Firmware up to date":"[WARN] OTA check failed",ok?rgb(100,255,150):rgb(255,180,70));
 return ok;
}
