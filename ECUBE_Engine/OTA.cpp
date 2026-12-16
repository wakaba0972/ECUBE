#include "OTA.h"
#include "OtaPublicKey.h"
#include "Version.h"
#include "NetworkCheck.h"
#include "Settings.h"
#include "LuaAnimation.h"
#include "ScriptCatalog.h"
#include <SPIFFS.h>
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
bool allowed(const String& u){
 const char* prefix="https://raw.githubusercontent.com/" ECUBE_GITHUB_REPO "/";size_t n=strlen(prefix);const char* v=u.c_str();if(!strncmp(v,prefix,n)&&strlen(v+n)>52){const char* h=v+n;bool valid=true;for(int i=0;i<40;i++)if(!((h[i]>='0'&&h[i]<='9')||(h[i]>='a'&&h[i]<='f')))valid=false;if(valid&&!strncmp(h+40,"/animations/",12))return true;}
 return u.startsWith("https://raw.githubusercontent.com/" ECUBE_GITHUB_REPO "/main/ota/")||u.startsWith("https://github.com/" ECUBE_GITHUB_REPO "/releases/download/")||u.startsWith("https://release-assets.githubusercontent.com/")||u.startsWith("https://objects.githubusercontent.com/");}
// New verified TLS session at each redirect; never accept arbitrary HTTP or host.
bool openGet(Http& c,String url,int64_t& length,int* response=nullptr){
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
  length=esp_http_client_fetch_headers(c.h);int code=esp_http_client_get_status_code(c.h);if(response)*response=code;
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
 esp_err_t rc=esp_ota_set_boot_partition(target);
 if(rc!=ESP_OK){Serial.printf("OTA boot select: %s\n",esp_err_to_name(rc));return false;}
 progress=100;if(bootDisplay)otaBootProgress(100);snprintf(result,cap,"Installed v%s; rebooting",e.version);Serial.println(result);return true;
}
bool otaUpdateLatest(bool bootDisplay,bool (*prepareInstall)(),bool& installed,char* result,size_t cap){
 installed=false;
 if(!otaRefresh(result,cap))return false;
 const FirmwareEntry latest=entries[0];
 if(latest.build<=ECUBE_BUILD){Serial.printf("Firmware up to date (v%s)\n",ECUBE_VERSION);bool ok=otaSyncScripts(prepareInstall,result,cap);if(bootDisplay)bootLine(ok?"[ OK ] Animation sync":"[WARN] Animation sync failed",ok?rgb(100,255,150):rgb(255,180,70));return ok;}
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

// Signed, independent animation distribution. Two SPIFFS banks; the manifest is
// committed LAST, so a failed download or a power cut never publishes half a set.
namespace {
constexpr size_t SCRIPT_INDEX_LIMIT=4096, SCRIPT_TOTAL_LIMIT=40*1024;
constexpr char SCRIPT_INDEX[]="https://raw.githubusercontent.com/" ECUBE_GITHUB_REPO "/main/ota/animations.json";
struct ScriptEntry{char id[21];char sha[65];uint32_t size;};
struct ScriptSet{uint32_t revision=0;char commit[41]={};unsigned count=0;ScriptEntry rows[SCRIPT_MAX_ENTRIES]={};};
ScriptSet banks[2];int activeBank=-1,previousBank=-1;
// A per-row rejection record binds the failure to a signed digest, not an ID
// alone. Atomic masks permit the network task to inspect them before pausing.
std::atomic<unsigned> rejected[2]{};
uint32_t rejectedRevision=0;
char extraIds[SCRIPT_MAX_EXTRA][21];int extras=0;
bool safeId(const char* s){if(!s||!strlen(s)||strlen(s)>20)return false;for(;*s;s++)if(!((*s>='a'&&*s<='z')||(*s>='0'&&*s<='9')||*s=='_'))return false;return true;}
bool builtInId(const char* id){for(int i=0;i<5;i++)if(!strcmp(id,luaSlotNames[i]))return true;return false;}
int findScript(const ScriptSet& a,const char* id){for(unsigned i=0;i<a.count;i++)if(!strcmp(a.rows[i].id,id))return i;return -1;}
String bankFile(int b,int index){char p[24];if(index<0)snprintf(p,sizeof p,"/s%d.cat",b);else snprintf(p,sizeof p,"/s%d_%02d.lua",b,index);return String(p);}
String rejectFile(int b,int i){char p[24];snprintf(p,sizeof p,"/s%d_%02d.bad",b,i);return String(p);}
bool readScriptFile(const String& path,size_t max,String& out){File f=SPIFFS.open(path,"r");if(!f)return false;size_t n=f.size();if(!n||n>max)return false;out="";if(!out.reserve(n))return false;char chunk[256];for(size_t used=0;used<n;){size_t got=f.read((uint8_t*)chunk,min(sizeof chunk,n-used));if(!got||memchr(chunk,0,got)||!out.concat(chunk,got))return false;used+=got;}return out.length()==n;}
bool writeScriptFile(const String& p,const String& s){File f=SPIFFS.open(p,"w");if(!f)return false;size_t n=f.write((const uint8_t*)s.c_str(),s.length());f.flush();f.close();return n==s.length();}
bool scriptDigest(const String& s,const ScriptEntry& row){uint8_t actual[32],expected[32];return s.length()==row.size&&hexDecode(row.sha,expected,32)&&!mbedtls_sha256((const uint8_t*)s.c_str(),s.length(),actual,0)&&!memcmp(actual,expected,32);}
bool parseScripts(const String& s,ScriptSet& set){
 Json e(cJSON_ParseWithOpts(s.c_str(),nullptr,1),cJSON_Delete);if(!e)return false;const char* payload=str(e.get(),"payload"),*sig=str(e.get(),"signature");if(!verify(payload,sig))return false;
 Json d(cJSON_ParseWithOpts(payload,nullptr,1),cJSON_Delete);if(!d)return false;uint32_t protocol,api;ScriptSet tmp;
 if(!number(d.get(),"protocol",protocol)||protocol!=1||!number(d.get(),"engine_api",api)||(api<SCRIPT_MIN_CATALOG_API||api>SCRIPT_ENGINE_API)||!eq(str(d.get(),"hardware"),ECUBE_HARDWARE)||!number(d.get(),"revision",tmp.revision)||!tmp.revision)return false;
 const char* commit=str(d.get(),"commit");uint8_t gitHash[20];if(!hexDecode(commit,gitHash,20))return false;strcpy(tmp.commit,commit);
 cJSON* list=cJSON_GetObjectItemCaseSensitive(d.get(),"animations");if(!cJSON_IsArray(list))return false;unsigned n=cJSON_GetArraySize(list);if(n>SCRIPT_MAX_ENTRIES)return false;size_t total=0;unsigned extra=0;
 for(unsigned i=0;i<n;i++){auto* row=cJSON_GetArrayItem(list,i);auto& out=tmp.rows[i];const char* id=str(row,"id"),*sha=str(row,"sha256");uint8_t h[32];if(!safeId(id)||!hexDecode(sha,h,32)||!number(row,"size",out.size)||!out.size||out.size>LUA_SCRIPT_MAX||findScript(tmp,id)>=0)return false;strcpy(out.id,id);strcpy(out.sha,sha);++tmp.count;total+=out.size;if(!builtInId(id))++extra;}
 if(total>SCRIPT_TOTAL_LIMIT||extra>SCRIPT_MAX_EXTRA)return false;set=tmp;return true;
}
bool bankValid(int b,ScriptSet& out){String raw;if(!readScriptFile(bankFile(b,-1),SCRIPT_INDEX_LIMIT,raw)||!parseScripts(raw,out))return false;for(unsigned i=0;i<out.count;i++){String body;if(!readScriptFile(bankFile(b,i),LUA_SCRIPT_MAX,body)||!scriptDigest(body,out.rows[i]))return false;}return true;}
// Rejection records are small local recovery hints, not authorization to run
// code. Every runnable script still requires a verified catalog and SHA-256.
bool readRejection(int b,int i,uint32_t& revision,char sha[65]){
 String raw;if(!readScriptFile(rejectFile(b,i),80,raw))return false;
 const char* p=raw.c_str();char* end=nullptr;unsigned long r=strtoul(p,&end,10);
 uint8_t hash[32];if(end==p||*end!=':'||!r||r>2147483647UL||!hexDecode(end+1,hash,32))return false;
 revision=uint32_t(r);memcpy(sha,end+1,65);return true;
}
bool digestRejected(const char* sha){for(int b=0;b<2;b++){unsigned mask=rejected[b].load();for(unsigned i=0;i<banks[b].count;i++)if((mask&(1u<<i))&&!strcmp(sha,banks[b].rows[i].sha))return true;}return false;}
bool bankRead(int b,const char* id,String& out){if(b<0)return false;int i=findScript(banks[b],id);return i>=0&&readScriptFile(bankFile(b,i),LUA_SCRIPT_MAX,out)&&scriptDigest(out,banks[b].rows[i]);}
bool fetchScriptText(const String& url,size_t limit,String& out,int& status){Http c;int64_t len=0;if(!openGet(c,url,len,&status)||len>int64_t(limit))return false;out="";if(!out.reserve(len>0?size_t(len):limit))return false;char buf[512];uint32_t start=millis();size_t used=0;while(len<=0||used<size_t(len)){if(millis()-start>45000)return false;size_t want=min(sizeof buf,limit-used);if(len>0)want=min(want,size_t(len)-used);if(!want)return false;int n=esp_http_client_read(c.h,buf,want);if(n<0)return false;if(!n){if(esp_http_client_is_complete_data_received(c.h))break;return false;}if(memchr(buf,0,n)||!out.concat(buf,n))return false;used+=n;}return used>0&&(len<=0||used==size_t(len))&&esp_http_client_is_complete_data_received(c.h);}
struct ScriptFsGuard {~ScriptFsGuard(){luaStorageRelease();}};
}
void scriptCatalogLoad(){
 activeBank=previousBank=-1;extras=0;banks[0]=ScriptSet{};banks[1]=ScriptSet{};rejected[0]=0;rejected[1]=0;rejectedRevision=0;
 if(!luaStorageBegin())return;ScriptFsGuard guard;
 bool a=bankValid(0,banks[0]),b=bankValid(1,banks[1]);
 if(!a)banks[0]=ScriptSet{};if(!b)banks[1]=ScriptSet{};
 for(int k=0;k<2;k++)for(int i=0;i<SCRIPT_MAX_ENTRIES;i++){uint32_t revision;char sha[65];if(!readRejection(k,i,revision,sha))continue;if(revision>rejectedRevision)rejectedRevision=revision;
  // Match the digest regardless of row order, including across bank revisions.
  for(int j=0;j<2;j++)for(unsigned n=0;n<banks[j].count;n++)if(!strcmp(sha,banks[j].rows[n].sha))rejected[j].fetch_or(1u<<n);
 }
 if(a&&b){activeBank=banks[1].revision>banks[0].revision?1:0;previousBank=1-activeBank;}else if(a)activeBank=0;else if(b)activeBank=1;
 if(activeBank>=0){for(unsigned i=0;i<banks[activeBank].count;i++){const char* id=banks[activeBank].rows[i].id;if(!builtInId(id)&&extras<SCRIPT_MAX_EXTRA)strcpy(extraIds[extras++],id);}Serial.printf("Scripts: verified revision=%lu extras=%d\n",(unsigned long)banks[activeBank].revision,extras);if(rejected[activeBank].load())Serial.printf("Scripts: quarantined rows mask=0x%x\n",rejected[activeBank].load());}
}
int scriptExtraCount(){return extras;}
const char* scriptExtraId(int i){return i>=0&&i<extras?extraIds[i]:nullptr;}
uint32_t scriptCatalogRevision(){return activeBank>=0?banks[activeBank].revision:0;}
bool scriptBuiltinVisible(int slot){return slot>=0&&slot<5&&(activeBank<0||findScript(banks[activeBank],luaSlotNames[slot])>=0);}
bool scriptRemoteRead(const char* id,bool previous,String& out){
 if(!safeId(id)||activeBank<0||findScript(banks[activeBank],id)<0)return false;
 int b=previous?previousBank:activeBank;if(b<0)return false;int i=findScript(banks[b],id);
 if(i<0||digestRejected(banks[b].rows[i].sha)||!luaStorageBegin())return false;
 return bankRead(b,id,out);
}
void scriptRemoteReject(const char* id,bool previous){
 int b=previous?previousBank:activeBank;if(b<0||!safeId(id))return;int i=findScript(banks[b],id);if(i<0)return;
 const char* sha=banks[b].rows[i].sha;rejected[b].fetch_or(1u<<i);
 // Equal source in the other bank must not be tried again.
 for(int k=0;k<2;k++)for(unsigned j=0;j<banks[k].count;j++)if(!strcmp(sha,banks[k].rows[j].sha))rejected[k].fetch_or(1u<<j);
 char record[80];snprintf(record,sizeof record,"%lu:%s",(unsigned long)banks[b].revision,sha);
 bool saved=false;if(luaStorageBegin()){ScriptFsGuard guard;String p=rejectFile(b,i);uint32_t rev;char check[65];saved=writeScriptFile(p,String(record))&&readRejection(b,i,rev,check)&&rev==banks[b].revision&&!strcmp(check,sha);}
 Serial.printf("Scripts: quarantined %s revision=%lu (%s)\n",id,(unsigned long)banks[b].revision,saved?"persisted":"RAM only; storage write failed");
}
bool otaSyncScripts(bool (*prepare)(),char* result,size_t cap){
 String raw;int status=0;snprintf(result,cap,"Animation sync failed; previous scripts retained");
 if(!fetchScriptText(SCRIPT_INDEX,SCRIPT_INDEX_LIMIT,raw,status)){if(status==404&&!scriptCatalogRevision()){snprintf(result,cap,"No signed animation catalog published yet");return true;}return false;}
 ScriptSet next;if(!parseScripts(raw,next))return false;uint32_t installed=scriptCatalogRevision();if(next.revision<installed||next.revision<rejectedRevision){snprintf(result,cap,"Animation catalog rollback rejected");return false;}if(next.revision==installed){if(activeBank>=0&&rejected[activeBank].load()){snprintf(result,cap,"Revision %lu has quarantined scripts; publish a corrected revision",(unsigned long)installed);return false;}snprintf(result,cap,"Animations up to date (revision %lu)",(unsigned long)installed);return true;}
 // All writes and Lua validation take place after the active scene is released.
 if(prepare&&!prepare())return false;if(!luaStorageBegin()){snprintf(result,cap,"Script storage unavailable; initialize via Lua page");return false;}ScriptFsGuard guard;
 // Check again after joining the animation worker, which may have rejected
 // a source while the manifest was downloading. Never overwrite the only
 // prior usable bank just to stage a replacement for a quarantined catalog.
 if(next.revision<=rejectedRevision){snprintf(result,cap,"Rejected animation revision; publish a newer revision");return false;}
 for(unsigned i=0;i<next.count;i++)if(digestRejected(next.rows[i].sha)){snprintf(result,cap,"Known failing script %s; publish corrected source",next.rows[i].id);return false;}
 int base=activeBank,target=activeBank==0?1:0;
 if(activeBank>=0&&previousBank>=0&&rejected[activeBank].load()){
  target=activeBank;base=previousBank;Serial.println("Scripts: preserving previous bank during recovery update");
 }
 String manifest=bankFile(target,-1),temp=manifest+".tmp";
 if(SPIFFS.exists(manifest)&&!SPIFFS.remove(manifest))return false;
 SPIFFS.remove(temp);for(int i=0;i<SCRIPT_MAX_ENTRIES;i++){String p=bankFile(target,i);if(SPIFFS.exists(p)&&!SPIFFS.remove(p))return false;}
 for(unsigned i=0;i<next.count;i++){
  const auto& row=next.rows[i];String body;bool copied=bankRead(base,row.id,body)&&scriptDigest(body,row);
  if(!copied){String url="https://raw.githubusercontent.com/" ECUBE_GITHUB_REPO "/";url+=next.commit;url+="/animations/";url+=row.id;url+=".lua";if(!fetchScriptText(url,LUA_SCRIPT_MAX,body,status)||!scriptDigest(body,row))return false;}
  if(!luaValidateSource(body)){Serial.printf("Scripts: validation failed for %s\n",row.id);return false;}
  String p=bankFile(target,i);if(!writeScriptFile(p,body))return false;body="";if(!readScriptFile(p,LUA_SCRIPT_MAX,body)||!scriptDigest(body,row))return false;
  Serial.printf("Scripts: %s %s\n",row.id,copied?"reused":"downloaded");
 }
 if(!writeScriptFile(temp,raw))return false;String check;if(!readScriptFile(temp,SCRIPT_INDEX_LIMIT,check)||check!=raw||!SPIFFS.rename(temp,manifest))return false;
 // Confirm the committed bank as a whole before reporting success. A failure
 // leaves the preserved bank authoritative on the next catalog reload.
 uint32_t revision=next.revision;if(!bankValid(target,next)||next.revision!=revision){SPIFFS.remove(manifest);return false;}
 // Publication is a manifest-last transaction. Main loop reloads after task exits.
 snprintf(result,cap,"Animations installed (revision %lu)",(unsigned long)next.revision);Serial.println(result);return true;
}
