#pragma once
#include "Animation.h"
constexpr int SCENE_COUNT=8, SETTINGS_SCENE=SCENE_COUNT;
extern const char* const sceneNames[SCENE_COUNT];
bool settingsLoad();
int settingsFirstApp();
int settingsNext(int current,int delta);
Animation* makeSettings();
bool settingsService(); // true requests next scene
bool settingsFrameDirty();
void settingsRadioOff();
void settingsStop();
void bootLine(const char* text,uint16_t color);
void bootShow();
bool aquariumIMUReady();

void bootSignature();

void settingsApplyPower();
void settingsApplyMenuBrightness();
bool settingsLowHeat();

void settingsBootCheck(bool resumePending=false);

bool settingsNetworkBusy();
bool settingsNavigationLocked();

void settingsDailyCheck(int currentScene);
void settingsSkipNextAutoCheck();
bool settingsInstallRequested();
void settingsInstallReady();

// Verify durable settings before any OTA image installation.
bool settingsEnsurePersisted();

uint16_t settingsAutoplayMinutes();
int settingsAutoplayNext(int current);
bool settingsTrialHealthy(); // read-only NVS verification before confirming OTA
