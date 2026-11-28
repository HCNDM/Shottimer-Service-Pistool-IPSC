#include "power.h"
#include "config.h"
#include "settings.h"
#include "leds.h"
#include <driver/gpio.h>
#include <esp_sleep.h>
#include <WiFi.h>

// "Off" = ESP32-S3 deep sleep. Display, LEDs and amp are powered down via PIN_POWER_ON.
// Wake = hold the knob (GPIO0) for POWER_ON_MS.

static void sleepNow() {
  pinMode(PIN_ENC_BTN, INPUT_PULLUP);
  while (digitalRead(PIN_ENC_BTN) == LOW) delay(10);      // wait for release, else instant wake
  delay(50);

  // keep outputs low during sleep: peripherals off, external siren off
  const int holdPins[] = {PIN_POWER_ON, PIN_IIC_SCL, PIN_IIC_SDA, PIN_LCD_BL};
  for (int p : holdPins) {
    if ((p == PIN_IIC_SCL || p == PIN_IIC_SDA) && !(G.buzzerOn && G.buzzerPin == p)) continue;
    pinMode(p, OUTPUT);
    digitalWrite(p, LOW);
    gpio_hold_en((gpio_num_t)p);
  }
  gpio_deep_sleep_hold_en();

  esp_sleep_enable_ext0_wakeup(GPIO_NUM_0, 0);
  esp_deep_sleep_start();
}

void powerCheckWake() {
  // release pin holds from a previous sleep
  gpio_deep_sleep_hold_dis();
  const int pins[] = {PIN_POWER_ON, PIN_IIC_SCL, PIN_IIC_SDA, PIN_LCD_BL};
  for (int p : pins) gpio_hold_dis((gpio_num_t)p);

  if (esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_EXT0) return;   // normal power-up / reset
  pinMode(PIN_ENC_BTN, INPUT_PULLUP);
  uint32_t t0 = millis();
  while (digitalRead(PIN_ENC_BTN) == LOW) {
    if (millis() - t0 >= POWER_ON_MS) return;                          // held long enough: boot
    delay(10);
  }
  sleepNow();                                                          // just a bump: back to sleep
}

void powerOff() {
  ledsSet(0, 0, 0);
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  sleepNow();
}
