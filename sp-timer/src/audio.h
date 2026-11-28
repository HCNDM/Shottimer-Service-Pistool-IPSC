#pragma once
#include <Arduino.h>

enum class Snd : uint8_t { Load, Attention, Start, Stop, NotReady, Click, Test, Par, StopShort };

void    audioBegin();
void    audioPlay(Snd s);                 // preempts whatever is playing
void    audioSetVolume(uint8_t v);        // 0..10
void    audioSetBuzzer(bool on, uint8_t pin);  // external piezo on Grove
int64_t audioLastOnsetUs();               // when the last Start/Par/Stop is actually heard
int64_t audioMuteUntilUs();               // mic should ignore sound until this time
int64_t audioLatencyUs();                 // synthesis -> heard
