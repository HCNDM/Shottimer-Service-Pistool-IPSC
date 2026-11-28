#include "leds.h"
#include "config.h"

static uint8_t globalBright = 16;  // APA102 5-bit global brightness (1..31)
static uint8_t cr = 0, cg = 0, cb = 0;

static void sendByte(uint8_t b) {
  for (int i = 7; i >= 0; i--) {
    digitalWrite(PIN_APA102_DI, (b >> i) & 1);
    digitalWrite(PIN_APA102_CLK, HIGH);
    digitalWrite(PIN_APA102_CLK, LOW);
  }
}

static void show() {
  for (int i = 0; i < 4; i++) sendByte(0x00);             // start frame
  for (int i = 0; i < NUM_LEDS; i++) {
    sendByte(0xE0 | globalBright);
    sendByte(cb); sendByte(cg); sendByte(cr);              // APA102 order: B, G, R
  }
  for (int i = 0; i < 4; i++) sendByte(0xFF);             // end frame
}

void ledsBegin() {
  pinMode(PIN_APA102_CLK, OUTPUT);
  pinMode(PIN_APA102_DI, OUTPUT);
  digitalWrite(PIN_APA102_CLK, LOW);
  show();
}

void ledsSetLevel(uint8_t level) {
  if (level < 1) level = 1;
  if (level > 10) level = 10;
  globalBright = (uint8_t)(level * 31 / 10);
  if (globalBright < 1) globalBright = 1;
  show();
}

void ledsSet(uint8_t r, uint8_t g, uint8_t b) {
  cr = r; cg = g; cb = b;
  show();
}
