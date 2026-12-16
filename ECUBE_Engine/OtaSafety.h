#pragma once
#include <Arduino.h>
#include <esp_partition.h>
// Application-level trial journal; native ESP-IDF rollback when bootloader supports it.
void otaSafetyBoot();
bool otaSafetyTrial();
bool otaSafetyRecovery();
void otaSafetyFrame();
bool otaSafetyAllows(uint32_t build);
bool otaSafetyBeforeWrite(uint32_t build);
void otaSafetyTransferFailed();
bool otaSafetyStage(const esp_partition_t* previous,const esp_partition_t* target,uint32_t build);
void otaSafetyCancelStage();
bool otaSafetyCanRollback();
bool otaSafetyManualRollback(); // selects previous slot; caller responds then restarts
String otaSafetyStatus();

bool otaSafetyResumeEligible(); // target is the pending/confirmed verified OTA journal image

uint32_t otaSafetyElapsed();
uint32_t otaSafetyFrames();
