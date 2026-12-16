#pragma once
#include <Arduino.h>
// Built-in indices 0..4 and settings index 5 never change (NVS cfg8 ABI).
constexpr int SCRIPT_DYNAMIC_FIRST=6, SCRIPT_MAX_EXTRA=5;
constexpr int SCRIPT_MAX_ENTRIES=5+SCRIPT_MAX_EXTRA;
constexpr uint32_t SCRIPT_ENGINE_API=4, SCRIPT_MIN_CATALOG_API=2;
// Main-loop only: reload the last complete, verified SPIFFS bank.
void scriptCatalogLoad();
int scriptExtraCount();
const char* scriptExtraId(int index);
uint32_t scriptCatalogRevision();
bool scriptBuiltinVisible(int slot);
bool scriptRemoteRead(const char* id,bool previous,String& out);
// Called only by the active animation owner; quarantine this signed source
// after a confirmed Lua failure, not after a transport/read failure.
void scriptRemoteReject(const char* id,bool previous);
// Network owner only, after TLS clock verification. Prepare callback pauses Lua
// before SPIFFS writes, validation and bank publication; no firmware reboot.
bool otaSyncScripts(bool (*prepare)(),char* result,size_t cap);
