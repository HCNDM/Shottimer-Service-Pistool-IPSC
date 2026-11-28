#pragma once
#include <Arduino.h>

void ledsBegin();
void ledsSetLevel(uint8_t level);               // 1..10
void ledsSet(uint8_t r, uint8_t g, uint8_t b);  // whole ring
