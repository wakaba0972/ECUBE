#pragma once
#include <stddef.h>
#include <stdint.h>
bool firmwareBootCheck(const char* ssid,const char* password);
bool networkSyncHttpClock();
bool networkClockUsable();
const char* firmwareCheckStatus();
void networkEventsInit();
void networkResetDiagnostics();
int networkDisconnectReason();
bool networkAssociated();
bool networkGitHubProbe(char* result,size_t capacity,bool extraHosts=false);

const char* networkClockSource();
bool networkSetBrowserTime(int64_t t);

void networkPrintRoute();
