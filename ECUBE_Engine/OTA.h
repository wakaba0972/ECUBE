#pragma once
#include <Arduino.h>
// Only one network job may own this module. UI reads catalog after job completion.
struct FirmwareEntry { uint32_t build, size; char version[24]; char sha256[65]; };
bool otaKeyReady();
bool otaRefresh(char* result, size_t cap);
unsigned otaCount();
FirmwareEntry otaEntry(unsigned i);
bool otaUpdateLatest(bool bootDisplay, bool (*prepareInstall)(), bool& installed, char* result, size_t cap);
int otaProgress(); // -1 idle, 0..100 download and validation
bool otaBootUpdate();
