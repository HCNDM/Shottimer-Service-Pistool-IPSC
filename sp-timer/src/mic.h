#pragma once
#include <Arduino.h>

void     micBegin(uint8_t sens);         // init ES7210 + I2S, releases I2C afterwards
void     micApplyGain(uint8_t sens);     // 1..10 (briefly uses I2C; call outside timing)
void     micArm(bool on);                // detect shots only when armed
void     micSetEcho(uint16_t ms);
bool     micPopShot(int64_t* ts);        // detected shot timestamps (esp_timer us)
uint16_t micTakePeak();                  // max level since last call (0..32767)
