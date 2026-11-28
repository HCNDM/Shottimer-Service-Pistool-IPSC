#pragma once
#include <Arduino.h>

#define MAX_DISC    8
#define MAX_SERIES  8

struct SeriesCfg {
  char     label[12];     // "25 m"
  char     info[28];      // "Linker schijf - 6 schoten"
  uint8_t  windows;       // fire windows (Service Pistol serie 3 = 3)
  uint16_t fireDs;        // fire time per window, 0.1 s units
};

struct Discipline {
  char     name[20];
  uint8_t  loadSec;       // WAPENS LADEN
  uint8_t  attSec;        // ATTENTIE -> start
  uint8_t  recSec;        // pause between windows
  uint8_t  attTone;       // low tone on ATTENTIE
  uint8_t  scoring;       // enter a score after each series (full match)
  uint8_t  nSeries;
  SeriesCfg s[MAX_SERIES];
};

void discBegin();                            // loads /disc.bin (creates Service Pistol)
int  discCount();
bool discGet(int i, Discipline& out);
bool discSet(int i, const Discipline& d);    // i == discCount() appends
bool discDelete(int i);                      // index 0 (Service Pistol) can't be deleted
void discDefaultServicePistol(Discipline& d);
uint32_t discVersion();                      // changes on every edit
