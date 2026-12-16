#include "ScriptCatalog.h"
#include <cstring>
// This mock verifies animation-side registry and fallback plumbing only.
// HTTPS, ECDSA and SPIFFS bank transactions are not exercised by it.
bool mockRemoteEnabled=false;
const char* mockRemoteSource=nullptr;
const char* mockPreviousSource=nullptr;
void scriptCatalogLoad(){}
int scriptExtraCount(){return mockRemoteEnabled?1:0;}
const char* scriptExtraId(int i){return mockRemoteEnabled&&i==0?"galaxy":nullptr;}
uint32_t scriptCatalogRevision(){return mockRemoteEnabled?1:0;}
bool scriptBuiltinVisible(int slot){return slot>=0&&slot<5;}
bool scriptRemoteRead(const char* id,bool previous,String& out){if(!mockRemoteEnabled||!id||strcmp(id,"galaxy"))return false;const char* s=previous?mockPreviousSource:mockRemoteSource;if(!s)return false;out=s;return true;}

void scriptRemoteReject(const char*,bool){}
