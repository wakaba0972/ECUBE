#pragma once
#include "Animation.h"
constexpr int SCENE_COUNT=5, SETTINGS_SCENE=SCENE_COUNT;
extern const char* const sceneNames[SCENE_COUNT];
bool settingsLoad();
int settingsDefault();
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
bool settingsLowHeat();

void settingsBootCheck();

bool settingsNetworkBusy();

void settingsDailyCheck(bool settingsScene);
bool settingsInstallRequested();
void settingsInstallReady();

// Verify durable settings before any OTA image installation.
bool settingsEnsurePersisted();

uint16_t settingsAutoplayMinutes();
int settingsAutoplayNext(int current);
bool settingsTrialHealthy(); // read-only NVS verification before confirming OTA
