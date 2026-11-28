#pragma once
#include <Arduino.h>
#include "config.h"

// All user settings, stored as one blob in NVS.
// Keep the field order: new fields go at the END so older saved settings still load.
struct Settings {
  // general
  uint8_t  volume      = 8;     // 0..10
  uint8_t  ledLevel    = 6;     // 1..10
  bool     buzzerOn    = false; // external piezo via Grove
  uint8_t  buzzerPin   = PIN_IIC_SCL;  // 8 (Grove yellow) or 18 (Grove white)
  uint8_t  wifiMode    = 0;     // 0 uit, 1 thuisnetwerk, 2 hotspot
  // service pistol (v2 - only used to seed the discipline file once)
  uint8_t  spLoadSec   = 60;
  uint8_t  spAttSec    = 3;
  uint8_t  spRecoverSec= 3;
  bool     spAttTone   = true;
  // shot timer
  uint8_t  stStartMode = 2;     // 0 direct, 1 vast, 2 willekeurig
  uint8_t  stDelayMin  = 20;    // 0.1 s units
  uint8_t  stDelayMax  = 40;
  uint8_t  stSens      = 6;     // 1..10
  uint8_t  stEchoMs10  = 8;     // echo filter in 10 ms units
  uint8_t  stReps      = 1;
  uint8_t  stRestSec   = 10;
  uint8_t  stAutoStop  = 4;
  bool     stComstock  = false;
  uint8_t  stDrill     = 0;
  uint8_t  parCount    = 1;     // "Eigen par"
  uint16_t par[MAX_PARS] = {200, 400, 600, 800};  // 10 ms units
  // v2.1
  uint8_t  autoOffMin  = 10;    // 0 = never
  // v3
  uint16_t dryParMin   = 100;   // dry-fire trainer, 10 ms units
  uint16_t dryParMax   = 200;
  uint8_t  dryReps     = 10;
  uint8_t  dryRestSec  = 5;
  // v3.2 IPSC examen
  uint8_t  ipDelayMin  = 20;    // 0.1 s units
  uint8_t  ipDelayMax  = 40;
  uint8_t  ipPauseSec  = 8;     // pause between windows (stage 2 and 6)
  bool     ipRecord    = true;  // record shots with the microphone
  bool     ipScoring   = false; // enter points per stage in the full exam
};

extern Settings G;
void settingsLoad();
void settingsSave();
