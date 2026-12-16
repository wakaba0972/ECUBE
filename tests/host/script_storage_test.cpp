#include "LuaAnimation.h"
#include "SPIFFS.h"
#include "esp_partition.h"
#include <cassert>
FS SPIFFS;
int64_t mockTimerAdvance=0,mockTimerOffset=0;
esp_partition_t mockPartition{0x3d0000,0x20000};bool mockPartitionPresent=true,mockPartitionBlank=false,mockPartitionReadOK=true;
int main(){
 SPIFFS.available=false;SPIFFS.files["/old.lua"]="old";
 assert(!luaStorageBegin()&&SPIFFS.formatAttempts==0&&SPIFFS.files.count("/old.lua"));
 int attempts=SPIFFS.mountAttempts;assert(!luaStorageBegin()&&SPIFFS.mountAttempts==attempts);
 SPIFFS.available=true;luaStorageRetry();assert(luaStorageBegin()&&SPIFFS.files.count("/old.lua"));luaStorageRelease();
 SPIFFS.available=false;mockPartition.address=0x9000;assert(!luaStorageBegin(true)&&SPIFFS.formatAttempts==0);mockPartition.address=0x3d0000;
 mockPartitionReadOK=false;assert(!luaStorageBegin(true)&&SPIFFS.formatAttempts==0);mockPartitionReadOK=true;
 assert(luaStorageBegin(true)&&SPIFFS.formatAttempts==1&&SPIFFS.files.empty());luaStorageRelease();
 SPIFFS.available=false;mockPartitionBlank=true;luaStorageRetry();assert(luaStorageBegin()&&SPIFFS.formatAttempts==2);luaStorageRelease();
 puts("SPIFFS mount policy: preserve nonblank, cooldown, retry, refuse unexpected partition/read error, confirmed format, blank auto-provision passed (mock)");
}
