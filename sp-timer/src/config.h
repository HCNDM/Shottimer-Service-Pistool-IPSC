#pragma once
#include <Arduino.h>

#define FW_VERSION "v3.2"

// ---------------------------------------------------------------------------
// LilyGO T-Embed (plain ESP32-S3) - pins from LilyGO's pin_config.h
// ---------------------------------------------------------------------------
#define PIN_POWER_ON    46
#define PIN_ENC_A        2
#define PIN_ENC_B        1
#define PIN_ENC_BTN      0
#define PIN_APA102_CLK  45
#define PIN_APA102_DI   42
#define PIN_I2S_BCLK     7   // speaker amp (MAX98357A)
#define PIN_I2S_WCLK     5
#define PIN_I2S_DOUT     6
#define PIN_BAT_VOLT     4
#define PIN_LCD_BL      15
#define PIN_IIC_SDA     18   // I2C (ES7210 mic codec) - also on the Grove port
#define PIN_IIC_SCL      8
#define PIN_MIC_BCLK    47   // ES7210 I2S
#define PIN_MIC_LRCK    21
#define PIN_MIC_DIN     14
#define PIN_MIC_MCLK    48

#define NUM_LEDS         7

// ---------------------------------------------------------------------------
// Hardware tuning
// ---------------------------------------------------------------------------
#define ENC_STEPS_PER_DETENT 4   // 2 if one click moves two items
#define ENC_REVERSE          0
#define UI_ROTATION          3
#define LONG_PRESS_MS     1000
#define POWER_OFF_MS      3000   // hold on main menu to switch off
#define POWER_ON_MS        800   // hold to switch on
#define DEBOUNCE_MS         25
#define SPLASH_MS         2500

// Shot detection
#define MIC_SAMPLE_RATE  16000
#define MIC_THRESHOLD    12000   // |sample| above this = shot (after gain)
#define MUTE_GUARD_MS       80   // ignore mic this long after our own beeps

// ---------------------------------------------------------------------------
// Service Pistol (KNSA SWR deel VI, art. 6.11)
// ---------------------------------------------------------------------------
#define NOT_READY_WAIT_S    15
#define NUM_SERIES           4

struct SeriesDef {
  const char* name; const char* distance; const char* targets; const char* shots;
  uint8_t windows; uint16_t fireMs;
};

// ---------------------------------------------------------------------------
// Shot timer
// ---------------------------------------------------------------------------
#define MAX_SHOTS  40
#define MAX_PARS    4
#define HIST_MAX  100

struct Drill {
  const char* name;
  uint8_t  shots;            // expected shots (info only, 0 = any)
  uint8_t  nPar;             // 0 = no par
  uint16_t par[MAX_PARS];    // in 10 ms units, measured from start beep
};
