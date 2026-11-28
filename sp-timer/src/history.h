#pragma once
#include <Arduino.h>
#include "config.h"

struct HistRec {
  uint32_t seq;          // 0 = empty slot
  uint32_t epoch;        // 0 if clock unknown
  char     name[14];
  uint8_t  n;
  uint8_t  flags;        // bit0 = listen mode (first shot = t0)
  uint16_t points;       // Comstock points, 0 = not scored
  uint32_t t[MAX_SHOTS]; // ms from start beep
};

void     histBegin();
int      histCount();
bool     histGet(int i, HistRec& out);   // 0 = newest
void     histAdd(const char* name, uint8_t n, const uint32_t* t, uint16_t points, uint8_t flags = 0);
bool     histDelete(uint32_t seq);
void     histClear();
uint32_t histVersion();
