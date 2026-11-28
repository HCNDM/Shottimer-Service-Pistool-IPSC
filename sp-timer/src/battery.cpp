#include "battery.h"
#include "config.h"
#include <Preferences.h>

// The T-Embed has no charge-status line to the ESP32 and its voltage divider/ADC reads
// somewhat low, so:
//  - readings are averaged, smoothed and scaled by a calibration factor;
//  - the factor is learned automatically: after charging, once the voltage has stayed flat
//    for 10 minutes the battery is full (4.20 V) - or set manually in Instellingen;
//  - on battery the shown % only goes down; a rise means USB -> "LADEN", then "VOL".

static char     txt[8] = "";
static bool     charging = false, full = false;
static float    cal = 1.0f, fast = 0, slow = 0, ref = 0, peak = 0;
static int      shown = -1, flatMin = 0;
static uint32_t last = 0, refT = 0;

static int lipoPct(int mv) {
  static const int16_t V[] = {3300, 3500, 3600, 3700, 3750, 3800, 3850, 3900, 4000, 4100, 4180};
  static const int8_t  P[] = {   0,    5,   10,   20,   30,   40,   50,   60,   75,   90,  100};
  if (mv <= V[0]) return 0;
  for (int i = 1; i < 11; i++)
    if (mv <= V[i]) return P[i - 1] + (P[i] - P[i - 1]) * (mv - V[i - 1]) / (V[i] - V[i - 1]);
  return 100;
}

void battBegin() {
  Preferences p; p.begin("batt", true);
  cal = p.getFloat("cal", 1.0f);
  p.end();
  if (cal < 0.9f || cal > 1.15f) cal = 1.0f;
}

float battCalFactor() { return cal; }

static void saveCal(float c) {
  if (c < 0.9f || c > 1.15f) return;
  float rawSlow = slow / cal;
  cal = c;
  fast = slow = ref = peak = rawSlow * cal;
  shown = -1;
  Preferences p; p.begin("batt", false); p.putFloat("cal", cal); p.end();
}

void battCalibrateFull() { if (slow > 0) saveCal(cal * 4200.0f / slow); }

void battUpdate() {
  if (last && millis() - last < 500) return;
  last = millis();
  uint32_t sum = 0;
  for (int i = 0; i < 16; i++) sum += analogReadMilliVolts(PIN_BAT_VOLT);
  float raw = sum / 16.0f * 2.0f;

  if (raw > 4450 || raw < 2500) {                  // no battery: USB only
    strcpy(txt, "USB"); fast = 0; shown = -1; charging = full = false; return;
  }
  float mv = raw * cal;
  if (fast == 0) { fast = slow = ref = peak = mv; refT = last; }
  fast = fast * 0.6f + mv * 0.4f;                  // ~1 s
  slow = slow * 0.95f + fast * 0.05f;              // ~10 s

  bool trendUp = false, trendDown = false;
  if (last - refT >= 60000) {                      // once a minute
    float d = slow - ref;
    trendUp = d > 12; trendDown = d < -12;
    if (charging && fabsf(d) < 4) flatMin++; else flatMin = 0;
    ref = slow; refT = last;
    if (charging && !full && flatMin >= 10 && slow > 3950) {   // charge finished
      full = true;
      saveCal(cal * 4200.0f / slow);               // learn: this is 4.20 V
      charging = true;
    }
  }

  if (!charging) {
    bool rise = shown >= 0 && lipoPct((int)fast) >= shown + 10;
    if (rise || fast - slow > 50 || trendUp) { charging = true; full = false; peak = fast; flatMin = 0; }
  } else {
    if (fast > peak) peak = fast;
    bool unplug = peak - slow > 40 || trendDown || (full && slow < 4100);
    if (unplug) { charging = full = false; slow = fast; shown = -1; }
  }

  if (charging) { strcpy(txt, full ? "VOL" : "LADEN"); return; }
  int pct = lipoPct((int)slow);
  if (shown < 0 || pct <= shown - 5) shown = (pct + 2) / 5 * 5;
  snprintf(txt, sizeof(txt), "%d%%", shown);
}

const char* battText()   { return txt; }
bool battCharging()      { return charging; }
int  battMilliVolts()    { return (int)slow; }
