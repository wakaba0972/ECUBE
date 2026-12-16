#pragma once
#include "Arduino.h"
#include <map>
// In-memory FS mock. Real flash durability, power loss and SPIFFS drivers require hardware.
struct File {
 std::string* data=nullptr;size_t pos=0;
 explicit operator bool()const{return data!=nullptr;}
 size_t size(){return data?data->size():0;}
 size_t read(uint8_t* dst,size_t n){if(!data)return 0;n=std::min(n,data->size()-pos);memcpy(dst,data->data()+pos,n);pos+=n;return n;}
 size_t write(const uint8_t* src,size_t n){if(!data)return 0;data->append((const char*)src,n);pos+=n;return n;}
 void flush(){}void close(){data=nullptr;}
};
struct FS {
 std::map<std::string,std::string> files;bool available=true;bool mounted=false;
 int mountAttempts=0,formatAttempts=0;bool formatAllowed=true;bool failRename=false;int renameBudget=-1;
 bool begin(bool format,const char*,int,const char*){++mountAttempts;if(!available&&format){++formatAttempts;if(formatAllowed){available=true;files.clear();}}mounted=available;return mounted;}
 size_t totalBytes(){return 131072;}size_t usedBytes(){size_t n=0;for(const auto& f:files)n+=f.second.size();return n;}
 void end(){mounted=false;}
 File open(const String& path,const char* mode){File f;if(!mounted)return f;if(mode[0]=='w'){files[path].clear();f.data=&files[path];}else if(files.count(path))f.data=&files[path];return f;}
 bool exists(const String& path){return mounted&&files.count(path);}
 bool remove(const String& path){return mounted&&files.erase(path);}
 bool rename(const String& a,const String& b){if(failRename||renameBudget==0||!mounted||!files.count(a)||files.count(b))return false;if(renameBudget>0)--renameBudget;files[b]=files[a];files.erase(a);return true;}
};
extern FS SPIFFS;
