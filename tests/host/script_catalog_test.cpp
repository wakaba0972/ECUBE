// This file is included by the extraction test runner. Only the HTTP transport,
// filesystem and crypto provider are mocked/substituted; catalog logic is the
// actual production block from OTA.cpp.
#include <cassert>
#include <atomic>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <memory>
#include <fstream>
#include <sstream>
#include <map>
#include <openssl/pem.h>
#include <openssl/sha.h>
#include "Arduino.h"
#include "SPIFFS.h"
#include "ScriptCatalog.h"
#include "LuaAnimation.h"
#include "Version.h"
// Public cJSON ABI, for this host-only test (no ESP headers needed).
extern "C" {
 struct cJSON{cJSON* next,*prev,*child;int type;char* valuestring;int valueint;double valuedouble;char* string;};
 cJSON* cJSON_ParseWithOpts(const char*,const char**,int);void cJSON_Delete(cJSON*);cJSON* cJSON_GetObjectItemCaseSensitive(const cJSON*,const char*);int cJSON_IsString(const cJSON*);int cJSON_IsNumber(const cJSON*);int cJSON_IsArray(const cJSON*);int cJSON_GetArraySize(const cJSON*);cJSON* cJSON_GetArrayItem(const cJSON*,int);
}
FS SPIFFS;
const char* const luaSlotNames[5]={"rain","aquarium","christmas","snow_globe","santa_sleigh"};
bool luaStorageBegin(bool f){return SPIFFS.begin(f,"/spiffs",5,"spiffs");}
void luaStorageRelease(){SPIFFS.end();}
bool luaValidateSource(const String& s){return s.find("INVALID")==String::npos;}
int mbedtls_sha256(const unsigned char* d,size_t n,unsigned char* out,int){return SHA256(d,n,out)?0:-1;}
uint32_t millis(){static uint32_t t=0;return ++t;}
struct Http{Http* h=this;std::string data;size_t pos=0;};
std::map<std::string,std::string> responses;std::map<std::string,int> requests;
bool openGet(Http& h,String url,int64_t& length,int* status){++requests[url];auto it=responses.find(url);if(it==responses.end()){*status=404;return false;}*status=200;h.data=it->second;length=h.data.size();return true;}
int esp_http_client_read(Http* h,char* out,size_t n){n=std::min(n,h->data.size()-h->pos);memcpy(out,h->data.data()+h->pos,n);h->pos+=n;return n;}
bool esp_http_client_is_complete_data_received(Http* h){return h->pos==h->data.size();}
EVP_PKEY* key=nullptr;
#include "catalog_helpers.inc"
bool verify(const char* p,const char* sig){if(!p||!sig)return false;size_t n=strlen(sig);if(n<16||n>160||n%2)return false;uint8_t der[80];if(!hexDecode(sig,der,n/2))return false;EVP_MD_CTX* ctx=EVP_MD_CTX_new();bool ok=ctx&&EVP_DigestVerifyInit(ctx,nullptr,EVP_sha256(),nullptr,key)==1&&EVP_DigestVerify(ctx,der,n/2,(const unsigned char*)p,strlen(p))==1;EVP_MD_CTX_free(ctx);return ok;}
#include "catalog_actual.inc"
std::string read(const std::string& path){std::ifstream f(path,std::ios::binary);assert(f);std::ostringstream ss;ss<<f.rdbuf();return ss.str();}
std::string catalogUrl(){return SCRIPT_INDEX;}
std::string scriptUrl(const std::string& commit,const char* id){return "https://raw.githubusercontent.com/" ECUBE_GITHUB_REPO "/"+commit+"/animations/"+id+".lua";}
void populate(const std::string& folder){responses.clear();requests.clear();std::string raw=read(folder+"/manifest.json"),commit=read(folder+"/commit.txt");responses[catalogUrl()]=raw;ScriptSet data;assert(parseScripts(String(raw),data));for(unsigned i=0;i<data.count;i++)responses[scriptUrl(commit,data.rows[i].id)]=read(folder+"/"+data.rows[i].id+".lua");}
int paused=0;bool prepare(){++paused;return true;}
int main(int argc,char** argv){assert(argc==5);FILE* f=fopen(argv[1],"r");assert(f);key=PEM_read_PUBKEY(f,nullptr,nullptr,nullptr);fclose(f);assert(key);char msg[128];String src;scriptCatalogLoad();assert(scriptCatalogRevision()==0&&scriptBuiltinVisible(0));
 populate(argv[2]);assert(otaSyncScripts(prepare,msg,sizeof msg));scriptCatalogLoad();assert(scriptCatalogRevision()==1&&scriptExtraCount()==1&&scriptBuiltinVisible(0));assert(!strcmp(scriptExtraId(0),"galaxy"));assert(scriptRemoteRead("galaxy",false,src)&&src.find("FIRST")!=String::npos);luaStorageRelease();
 // No network fetch or pause when revision is unchanged.
 int before=paused;assert(otaSyncScripts(prepare,msg,sizeof msg)&&paused==before);
 // Corrupt new asset: old manifest remains authoritative after simulated reboot.
 populate(argv[3]);std::string commit=read(std::string(argv[3])+"/commit.txt");responses[scriptUrl(commit,"galaxy")]+="tampered";assert(!otaSyncScripts(prepare,msg,sizeof msg));scriptCatalogLoad();assert(scriptCatalogRevision()==1&&scriptExtraCount()==1);
 // Signed new revision uses cached unchanged rain; changed galaxy downloaded.
 populate(argv[3]);assert(otaSyncScripts(prepare,msg,sizeof msg));assert(requests[scriptUrl(commit,"rain")]==0);scriptCatalogLoad();assert(scriptCatalogRevision()==2);assert(scriptRemoteRead("galaxy",false,src)&&src.find("SECOND")!=String::npos);assert(scriptRemoteRead("galaxy",true,src)&&src.find("FIRST")!=String::npos);luaStorageRelease();
 // A runtime failure quarantines exactly the rejected content, persists across
 // catalog reload and keeps the previous signed version available.
 scriptRemoteReject("galaxy",false);assert(!scriptRemoteRead("galaxy",false,src));assert(scriptRemoteRead("galaxy",true,src)&&src.find("FIRST")!=String::npos);luaStorageRelease();
 scriptCatalogLoad();assert(scriptCatalogRevision()==2&&!scriptRemoteRead("galaxy",false,src));assert(scriptRemoteRead("rain",false,src));luaStorageRelease();
 populate(argv[3]);assert(!otaSyncScripts(prepare,msg,sizeof msg));assert(strstr(msg,"quarantined"));
 // Failure staging a corrected revision must not erase the previous usable bank.
 populate(argv[4]);SPIFFS.failRename=true;assert(!otaSyncScripts(prepare,msg,sizeof msg));SPIFFS.failRename=false;
 scriptCatalogLoad();assert(scriptCatalogRevision()==1);assert(scriptRemoteRead("galaxy",false,src)&&src.find("FIRST")!=String::npos);luaStorageRelease();
 // Even with the quarantined manifest erased, its recorded revision blocks replay.
 populate(argv[3]);assert(!otaSyncScripts(prepare,msg,sizeof msg));assert(strstr(msg,"Rejected animation revision"));
 // A newer corrected signed catalog can still install after failed staging.
 populate(argv[4]);assert(otaSyncScripts(prepare,msg,sizeof msg));scriptCatalogLoad();assert(scriptCatalogRevision()==3&&scriptExtraCount()==0);
 // Identical source in both signed banks must not be a fallback for itself.
 SPIFFS.files.clear();scriptCatalogLoad();populate(argv[2]);assert(otaSyncScripts(prepare,msg,sizeof msg));scriptCatalogLoad();populate(argv[3]);assert(otaSyncScripts(prepare,msg,sizeof msg));scriptCatalogLoad();
 scriptRemoteReject("rain",false);assert(!scriptRemoteRead("rain",false,src)&&!scriptRemoteRead("rain",true,src));assert(scriptRemoteRead("galaxy",false,src));luaStorageRelease();scriptCatalogLoad();assert(!scriptRemoteRead("rain",true,src));
 // Reinstall the fixture from scratch for independent signature/deletion tests.
 SPIFFS.files.clear();scriptCatalogLoad();populate(argv[2]);assert(otaSyncScripts(prepare,msg,sizeof msg));scriptCatalogLoad();populate(argv[3]);assert(otaSyncScripts(prepare,msg,sizeof msg));scriptCatalogLoad();assert(scriptCatalogRevision()==2);
 // Replay previous signed revision is rejected.
 populate(argv[2]);assert(!otaSyncScripts(prepare,msg,sizeof msg));assert(scriptCatalogRevision()==2);
 // Signature tampering rejected before touching storage.
 populate(argv[4]);responses[catalogUrl()].replace(responses[catalogUrl()].find("signature"),9,"sigbroken");assert(!otaSyncScripts(prepare,msg,sizeof msg));scriptCatalogLoad();assert(scriptCatalogRevision()==2);
 // Remove the remote page; no resurrection from previous signed set.
 populate(argv[4]);assert(otaSyncScripts(prepare,msg,sizeof msg));scriptCatalogLoad();assert(scriptCatalogRevision()==3&&scriptExtraCount()==0);assert(!scriptRemoteRead("galaxy",true,src));assert(scriptBuiltinVisible(0));
 // Corrupt the active manifest/data, verify fallback to last valid complete bank.
 SPIFFS.files[bankFile(activeBank,-1)]="corrupt";scriptCatalogLoad();assert(scriptCatalogRevision()==2&&scriptExtraCount()==1);
 EVP_PKEY_free(key);puts("Actual signed catalog parser, transactional staging, unchanged reuse, addition/removal, rollback rejection, tamper rejection and bank recovery passed (host mock transport/storage)");
}
