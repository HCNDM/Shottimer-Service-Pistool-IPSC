// Shot timer + disciplines timer for LilyGO T-Embed (ESP32-S3)
//
// Controls
//   Rotate      : navigate / change value
//   Short press : select / start / stop (context)
//   Long press  : back one level / abort
//   Hold 3 s on the main menu: switch off (hold 1 s to switch on)

#include <Arduino.h>
#include <LittleFS.h>
#include "config.h"
#include "settings.h"
#include "audio.h"
#include "leds.h"
#include "input.h"
#include "mic.h"
#include "history.h"
#include "matches.h"
#include "disciplines.h"
#include "battery.h"
#include "wifi_mgr.h"
#include "app.h"
#include "ui.h"
#include "power.h"

void setup() {
  settingsLoad();
  powerCheckWake();                // woken from "off": boot only if the knob is held

  pinMode(PIN_POWER_ON, OUTPUT);
  digitalWrite(PIN_POWER_ON, HIGH);
  Serial.begin(115200);

  uiBegin();                       // splash visible from here
  uint32_t t0 = millis();

  ledsBegin();
  audioBegin();
  inputBegin();
  micBegin(G.stSens);              // ES7210 via I2C, then releases the Grove pins
  LittleFS.begin(true);
  histBegin();
  matchBegin();
  discBegin();
  battBegin();
  wifiBegin(G.wifiMode);

  while (millis() - t0 < SPLASH_MS) delay(10);
  while (digitalRead(PIN_ENC_BTN) == LOW) delay(10);   // knob still held from power-on
  appBegin();                      // starts the 1 ms engine task
}

void loop() {
  uiRender();
  delay(10);
}
