#pragma once
#include <Arduino.h>

void        battBegin();
void        battUpdate();          // call often (rate-limited internally)
const char* battText();            // "85%", "LADEN", "VOL", "USB"
bool        battCharging();
int         battMilliVolts();      // calibrated, smoothed
void        battCalibrateFull();   // current reading := 4.20 V (use when full on USB)
float       battCalFactor();
