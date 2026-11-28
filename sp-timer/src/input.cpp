#include "input.h"
#include "config.h"
#include "soc/gpio_reg.h"

static portMUX_TYPE encMux = portMUX_INITIALIZER_UNLOCKED;
static volatile int32_t encRaw = 0;
static volatile uint8_t encState = 0;

// quadrature transition table: index = (prev AB << 2) | new AB
static const int8_t QEM[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};

static void IRAM_ATTR encIsr() {
  uint32_t in = REG_READ(GPIO_IN_REG);
  uint8_t s = (((in >> PIN_ENC_A) & 1) << 1) | ((in >> PIN_ENC_B) & 1);
  portENTER_CRITICAL_ISR(&encMux);
  encState = ((encState << 2) | s) & 0x0F;
  encRaw += QEM[encState];
  portEXIT_CRITICAL_ISR(&encMux);
}

void inputBegin() {
  pinMode(PIN_ENC_A, INPUT_PULLUP);
  pinMode(PIN_ENC_B, INPUT_PULLUP);
  pinMode(PIN_ENC_BTN, INPUT_PULLUP);
  encState = (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B);
  attachInterrupt(PIN_ENC_A, encIsr, CHANGE);
  attachInterrupt(PIN_ENC_B, encIsr, CHANGE);
}

int32_t inputTakeDetents() {
  static int32_t acc = 0;
  portENTER_CRITICAL(&encMux);
  int32_t r = encRaw;
  encRaw = 0;
  portEXIT_CRITICAL(&encMux);
  acc += r;
  int32_t d = acc / ENC_STEPS_PER_DETENT;
  acc -= d * ENC_STEPS_PER_DETENT;
  return ENC_REVERSE ? -d : d;
}

BtnEv inputPollButton(uint32_t nowMs) {
  static bool     stable = false;      // true = pressed
  static bool     lastRaw = false;
  static uint32_t changedAt = 0, pressedAt = 0;
  static bool     longFired = false, veryFired = false;

  bool raw = digitalRead(PIN_ENC_BTN) == LOW;
  if (raw != lastRaw) { lastRaw = raw; changedAt = nowMs; }
  if (nowMs - changedAt < DEBOUNCE_MS) return BtnEv::None;

  if (raw != stable) {
    stable = raw;
    if (stable) { pressedAt = nowMs; longFired = veryFired = false; return BtnEv::None; }
    return longFired ? BtnEv::None : BtnEv::Short;   // released
  }
  if (stable && !longFired && nowMs - pressedAt >= LONG_PRESS_MS) {
    longFired = true;
    return BtnEv::Long;
  }
  if (stable && longFired && !veryFired && nowMs - pressedAt >= POWER_OFF_MS) {
    veryFired = true;
    return BtnEv::VeryLong;
  }
  return BtnEv::None;
}
