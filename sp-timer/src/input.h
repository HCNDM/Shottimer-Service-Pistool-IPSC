#pragma once
#include <Arduino.h>

enum class BtnEv : uint8_t { None, Short, Long, VeryLong };

void    inputBegin();
int32_t inputTakeDetents();              // encoder clicks since last call (+ = clockwise)
BtnEv   inputPollButton(uint32_t nowMs); // call every ms
