#pragma once
// Boot-only connectivity diagnostic. Never downloads/writes firmware.
void firmwareBootCheck(const char* ssid,const char* password,bool enabled);
const char* firmwareCheckStatus();
