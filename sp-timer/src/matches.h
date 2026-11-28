#pragma once
#include <Arduino.h>

#define MATCH_MAX 50

struct MatchRec {
  uint32_t seq;           // 0 = empty
  uint32_t epoch;
  char     name[20];
  uint8_t  n;             // series
  uint8_t  pad[3];
  uint16_t score[8];
  uint16_t total;
  uint16_t pad2;
};

void     matchBegin();
int      matchCount();
bool     matchGet(int i, MatchRec& out);     // 0 = newest
void     matchAdd(const char* name, uint8_t n, const uint16_t* scores);
bool     matchDelete(uint32_t seq);
void     matchClear();
