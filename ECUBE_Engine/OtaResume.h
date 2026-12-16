#pragma once
#include <stdint.h>
// A one-shot, target-bound scene handoff for OTA. -1 means normal menu startup.
void otaResumeSetScene(int scene);
bool otaResumeStage(uint32_t build,uint32_t address);
int otaResumeBootScene();
bool otaResumeClear();
