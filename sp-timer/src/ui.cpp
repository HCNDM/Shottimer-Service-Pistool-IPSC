#include "ui.h"
#include "app.h"
#include "menus.h"
#include "history.h"
#include "battery.h"
#include "wifi_mgr.h"
#include "splash_img.h"
#include "power.h"
#include <TFT_eSPI.h>
#include <esp_timer.h>

static TFT_eSPI    tft;
static TFT_eSprite spr(&tft);
static uint16_t C_AMBER, C_RED, C_GREEN, C_DONE, C_SEL, C_GREY, C_DARK, C_BLUE;

struct LcdCmd { uint8_t cmd; uint8_t data[14]; uint8_t len; };
static const LcdCmd LCD_INIT[] = {        // LilyGO's ST7789V init for the T-Embed panel
  {0x11, {0}, 0 | 0x80}, {0x3A, {0x05}, 1}, {0xB2, {0x0B, 0x0B, 0x00, 0x33, 0x33}, 5},
  {0xB7, {0x75}, 1}, {0xBB, {0x28}, 1}, {0xC0, {0x2C}, 1}, {0xC2, {0x01}, 1}, {0xC3, {0x1F}, 1},
  {0xC6, {0x13}, 1}, {0xD0, {0xA7}, 1}, {0xD0, {0xA4, 0xA1}, 2}, {0xD6, {0xA1}, 1},
  {0xE0, {0xF0, 0x05, 0x0A, 0x06, 0x06, 0x03, 0x2B, 0x32, 0x43, 0x36, 0x11, 0x10, 0x2B, 0x32}, 14},
  {0xE1, {0xF0, 0x08, 0x0C, 0x0B, 0x09, 0x24, 0x2B, 0x22, 0x43, 0x38, 0x15, 0x16, 0x2F, 0x37}, 14},
};

void uiBegin() {
  tft.begin();
  for (const auto& c : LCD_INIT) {
    tft.writecommand(c.cmd);
    for (int j = 0; j < (c.len & 0x7F); j++) tft.writedata(c.data[j]);
    if (c.len & 0x80) delay(120);
  }
  tft.setRotation(UI_ROTATION);
  tft.setSwapBytes(true);
  tft.pushImage(0, 0, SPLASH_W, SPLASH_H, splash_img);
  tft.setSwapBytes(false);
  spr.setColorDepth(16);
  spr.createSprite(320, 170);
  C_AMBER = tft.color565(110, 60, 0);
  C_RED   = tft.color565(140, 0, 0);
  C_GREEN = tft.color565(0, 120, 30);
  C_DONE  = tft.color565(25, 35, 70);
  C_SEL   = tft.color565(0, 90, 160);
  C_GREY  = tft.color565(150, 150, 150);
  C_DARK  = tft.color565(40, 40, 40);
  C_BLUE  = tft.color565(0, 50, 120);
}

// ---------------------------------------------------------------------------
static void drawTop(const char* left, uint16_t bg) {
  spr.setTextFont(2);
  spr.setTextColor(TFT_WHITE, bg);
  spr.setTextDatum(TL_DATUM);
  spr.drawString(left, 6, 2);
  spr.setTextDatum(TR_DATUM);
  const char* b = battText();
  spr.setTextColor(battCharging() ? TFT_YELLOW : TFT_WHITE, bg);
  spr.drawString(b, 314, 2);
  spr.setTextColor(TFT_WHITE, bg);
  WifiStatus w = wifiGetStatus();
  if (w.mode == WifiMode::Connected || w.mode == WifiMode::Portal || w.mode == WifiMode::Hotspot) {
    int x = 314 - spr.textWidth(b) - 10;
    uint16_t c = w.mode == WifiMode::Connected ? TFT_GREEN : (w.mode == WifiMode::Hotspot ? TFT_CYAN : TFT_YELLOW);
    spr.fillCircle(x, 10, 4, c);
  }
}

static void fmt2(char* b, size_t n, uint32_t ms) {
  snprintf(b, n, "%lu.%02lu", (unsigned long)(ms / 1000), (unsigned long)((ms % 1000) / 10));
}

static void bigText(const char* s, int y, uint16_t bg) {      // font 8 for digits, else free font
  bool digits = true;
  for (const char* p = s; *p; p++) if (!strchr("0123456789.:-", *p)) digits = false;
  spr.setTextDatum(MC_DATUM);
  if (digits) { spr.setTextFont(8); spr.setTextColor(TFT_WHITE, bg); }
  else { spr.setFreeFont(&FreeSansBold24pt7b); spr.setTextColor(TFT_WHITE); }
  spr.drawString(s, 160, y);
}

// ---------------------------------------------------------------------------
static void drawMain(const AppState& a) {
  static const char* sub[] = {"splits, par, drills", "KNSA wedstrijd", "zelf samengesteld", "examen dynamisch", "geluid, mic, WiFi"};
  spr.fillSprite(TFT_BLACK);
  drawTop("SHOT TIMER  " FW_VERSION, TFT_BLACK);
  uint8_t sel = a.sel[(int)Scr::Main];
  char l[32], v[32];
  for (int i = 0; i < 5; i++) {
    int y = 21 + i * 30;
    bool s = (i == sel);
    if (s) spr.fillRoundRect(4, y, 312, 28, 6, C_SEL); else spr.drawRoundRect(4, y, 312, 28, 6, C_DARK);
    menuText(a, Scr::Main, i, l, v);
    spr.setFreeFont(&FreeSansBold9pt7b); spr.setTextColor(TFT_WHITE); spr.setTextDatum(ML_DATUM);
    spr.drawString(l, 14, y + 14);
    spr.setTextFont(2); spr.setTextColor(s ? TFT_WHITE : C_GREY, s ? C_SEL : TFT_BLACK); spr.setTextDatum(MR_DATUM);
    spr.drawString(sub[i], 308, y + 14);
  }
}

static void drawList(const AppState& a, Scr s) {
  const int ROWS = 7, RH = 21, Y0 = 22;
  spr.fillSprite(TFT_BLACK);
  char title[40];
  if (s == Scr::DiscMenu || s == Scr::DiscSettings) snprintf(title, sizeof(title), "%s", a.disc.name);
  else snprintf(title, sizeof(title), "%s", menuTitle(s));
  drawTop(title, TFT_BLACK);
  int n = menuCount(a, s);
  int sel = a.sel[(int)s];
  if (sel >= n) sel = n - 1;
  int top = sel < ROWS ? 0 : sel - ROWS + 1;
  char l[32], v[32];
  spr.setTextFont(2);
  for (int r = 0; r < ROWS && top + r < n; r++) {
    int i = top + r, y = Y0 + r * RH;
    bool isSel = (i == sel);
    uint16_t bg = TFT_BLACK;
    if (isSel && !a.editing) { bg = C_SEL; spr.fillRoundRect(2, y, 314, RH - 1, 3, C_SEL); }
    menuText(a, s, i, l, v);
    spr.setTextColor(TFT_WHITE, bg); spr.setTextDatum(ML_DATUM);
    spr.drawString(l, 10, y + RH / 2);
    spr.setTextDatum(MR_DATUM);
    if (isSel && a.editing) {
      char b[40]; snprintf(b, sizeof(b), "<  %s  >", v);
      spr.setTextColor(TFT_YELLOW, bg); spr.drawString(b, 308, y + RH / 2);
    } else {
      bool warn = strncmp(v, "zeker", 5) == 0;
      spr.setTextColor(warn ? TFT_YELLOW : (isSel ? TFT_WHITE : C_GREY), bg);
      spr.drawString(v, 308, y + RH / 2);
    }
  }
  if (n > ROWS) {
    int h = 147 * ROWS / n, y = Y0 + (147 - h) * top / (n - ROWS);
    spr.fillRect(317, y, 3, h, C_GREY);
  }
}

// ---------------------------------------------------------------------------
// Disciplines
// ---------------------------------------------------------------------------
static void drawMatchDone(const AppState& a) {
  spr.fillSprite(C_DONE);
  drawTop(a.mName, C_DONE);
  bool scored = false; uint16_t total = 0;
  for (int i = 0; i < a.mN; i++) { total += a.spScores[i]; if (a.spScores[i]) scored = true; }
  if (!scored && !a.spResultView) {
    bigText("KLAAR", 80, C_DONE);
    spr.setTextFont(2); spr.setTextColor(TFT_LIGHTGREY, C_DONE); spr.setTextDatum(TC_DATUM);
    spr.drawString("Wedstrijd klaar - wapens ontladen    druk = menu", 160, 150);
    return;
  }
  char b[32];
  spr.setTextFont(2); spr.setTextDatum(TL_DATUM);
  for (int i = 0; i < a.mN; i++) {
    int y = 24 + i * 17;
    spr.setTextColor(C_GREY, C_DONE);
    snprintf(b, sizeof(b), "Serie %d  %s", i + 1, i < a.disc.nSeries && !a.spResultView ? a.disc.s[i].label : "");
    spr.drawString(b, 10, y);
    spr.setTextColor(TFT_WHITE, C_DONE); spr.setTextDatum(TR_DATUM);
    snprintf(b, sizeof(b), "%u", a.spScores[i]); spr.drawString(b, 150, y);
    spr.setTextDatum(TL_DATUM);
  }
  spr.setTextColor(C_GREY, C_DONE); spr.setTextDatum(TC_DATUM);
  spr.drawString("TOTAAL", 240, 30);
  snprintf(b, sizeof(b), "%u", total);
  spr.setTextFont(8); spr.setTextColor(TFT_WHITE, C_DONE); spr.setTextDatum(MC_DATUM);
  spr.drawString(b, 240, 90);
  spr.setTextFont(2); spr.setTextColor(TFT_LIGHTGREY, C_DONE); spr.setTextDatum(TC_DATUM);
  spr.drawString(a.spResultView ? "druk = terug" : "Opgeslagen in Uitslagen - druk = menu", 160, 152);
}

static void drawDiscRun(const AppState& a, int64_t now) {
  if (a.sp == SpPhase::MatchDone) { drawMatchDone(a); return; }
  const SeriesCfg& sd = a.disc.s[a.spSeries];
  int64_t remain = a.phaseStartUs + a.phaseDurUs - now;
  if (remain < 0) remain = 0;
  uint16_t bg = C_RED;
  const char* label = ""; const char* word = nullptr;
  bool tenths = false, showNumber = true;
  char hint[56] = "";
  char num[12];

  switch (a.sp) {
    case SpPhase::Load:      bg = C_AMBER; label = "WAPENS LADEN"; strcpy(hint, "druk = gereed    lang = menu"); break;
    case SpPhase::Attention: label = "ATTENTIE"; showNumber = false; word = "VAARDIG"; strcpy(hint, "druk = NIET GEREED"); break;
    case SpPhase::NotReady:  bg = C_AMBER; label = "NIET GEREED"; strcpy(hint, "druk = gereed"); break;
    case SpPhase::Fire:      bg = C_GREEN; label = "VUUR"; tenths = true; strcpy(hint, "druk = STOP"); break;
    case SpPhase::Recover:   label = "VAARDIGHOUDING"; tenths = true; strcpy(hint, "druk = STOP"); break;
    case SpPhase::SeriesDone:
      bg = C_DONE; label = "STOP"; showNumber = false; word = "ONTLADEN";
      if (a.spMatch && a.disc.scoring) strcpy(hint, "druk = score invoeren");
      else if (a.spMatch && a.spSeries + 1 < a.disc.nSeries)
        snprintf(hint, sizeof(hint), "druk = serie %d (%s)", a.spSeries + 2, a.disc.s[a.spSeries + 1].label);
      else strcpy(hint, a.spMatch ? "druk = einde wedstrijd" : "druk = menu");
      break;
    case SpPhase::Score:
      bg = C_DONE; label = "SCORE"; showNumber = false;
      snprintf(num, sizeof(num), "%u", a.spScoreEdit); word = num;
      strcpy(hint, "draai = score    druk = opslaan");
      break;
    case SpPhase::Aborted:   label = "GESTOPT"; showNumber = false; word = "AFGEBROKEN"; strcpy(hint, "druk = opnieuw    lang = menu"); break;
    default: break;
  }

  spr.fillSprite(bg);
  char top[48];
  snprintf(top, sizeof(top), "Serie %d/%d   %s%s", a.spSeries + 1, a.disc.nSeries, sd.label, a.spMatch ? "   wedstrijd" : "");
  drawTop(top, bg);
  spr.setFreeFont(&FreeSansBold18pt7b); spr.setTextColor(TFT_WHITE); spr.setTextDatum(TC_DATUM);
  spr.drawString(label, 160, 20);
  if (a.phaseDurUs > 0) {
    float f = 1.0f - (float)remain / (float)a.phaseDurUs;
    spr.drawRect(10, 54, 300, 6, TFT_WHITE);
    spr.fillRect(11, 55, (int)(298 * f), 4, TFT_WHITE);
  }
  if (showNumber) {
    if (tenths) { long t = (long)((remain + 99999) / 100000); snprintf(num, sizeof(num), "%ld.%ld", t / 10, t % 10); }
    else snprintf(num, sizeof(num), "%ld", (long)((remain + 999999) / 1000000));
    bigText(num, 100, bg);
  } else if (word) bigText(word, 100, bg);

  char info[64];
  if (sd.windows > 1 && (a.sp == SpPhase::Fire || a.sp == SpPhase::Recover))
    snprintf(info, sizeof(info), "%s  (%d/%d)", sd.info, a.spWindow + 1, sd.windows);
  else snprintf(info, sizeof(info), "%s", sd.info);
  spr.setTextFont(2); spr.setTextColor(TFT_WHITE, bg); spr.setTextDatum(TC_DATUM);
  spr.drawString(info, 160, 136);
  spr.setTextColor(TFT_LIGHTGREY, bg);
  spr.drawString(hint, 160, 153);
}

// ---------------------------------------------------------------------------
// Shot timer
// ---------------------------------------------------------------------------
static void stTopLine(const AppState& a, char* b, size_t n) {
  uint8_t reps = a.stMode == ST_DRY ? a.set.dryReps : (a.stMode == ST_LISTEN ? 1 : a.set.stReps);
  if (reps > 1 && !a.stFromHistory) snprintf(b, n, "%s   %d/%d", a.stName, a.stRep + 1, reps);
  else snprintf(b, n, "%s", a.stName);
}

static void drawReview(const AppState& a) {
  uint16_t bg = TFT_BLACK;
  spr.fillSprite(bg);
  char top[40]; stTopLine(a, top, sizeof(top));
  drawTop(top, bg);
  const ShotString& c = a.cur;
  char b[40];
  bool dry = a.stMode == ST_DRY, listen = a.stMode == ST_LISTEN;
  uint32_t total = c.n ? c.t[c.n - 1] : 0;

  spr.setTextFont(2); spr.setTextDatum(TL_DATUM);
  spr.setTextColor(C_GREY, bg);
  spr.drawString(dry ? "DROOGTRAINING KLAAR" : (listen ? "TOTAAL (vanaf 1e schot)" : "TOTAAL"), 8, 22);
  if (dry) {
    snprintf(b, sizeof(b), "%d", c.n);
    spr.setFreeFont(&FreeSansBold24pt7b); spr.setTextColor(TFT_WHITE); spr.drawString(b, 6, 38);
    spr.setTextFont(2); spr.setTextColor(TFT_WHITE, bg); spr.drawString("herhalingen", 8, 90);
  } else {
    fmt2(b, sizeof(b), total);
    spr.setFreeFont(&FreeSansBold24pt7b); spr.setTextColor(TFT_WHITE); spr.drawString(b, 6, 38);
    spr.setTextFont(2); spr.setTextColor(TFT_WHITE, bg);
    snprintf(b, sizeof(b), "Schoten   %d", c.n); spr.drawString(b, 8, 90);
    if (c.n && !listen) { char t[12]; fmt2(t, sizeof(t), c.t[0]); snprintf(b, sizeof(b), "1e schot  %s", t); spr.drawString(b, 8, 108); }
    if (c.n > 1) {
      char t[12]; fmt2(t, sizeof(t), (c.t[c.n - 1] - c.t[0]) / (c.n - 1));
      snprintf(b, sizeof(b), "Gem split %s", t); spr.drawString(b, 8, listen ? 108 : 126);
    }
  }
  if (a.stPoints && total && !dry) {
    snprintf(b, sizeof(b), "HF %.2f  (%d p)", a.stPoints / (total / 1000.0f), a.stPoints);
    spr.setTextColor(TFT_YELLOW, bg); spr.drawString(b, 8, 148);
  } else {
    spr.setTextColor(C_GREY, bg);
    spr.drawString(a.stFromHistory ? "druk = terug" : (!a.stSaved ? "druk = score invoeren" : "druk = opnieuw"), 8, 150);
  }

  // right: shots (or dry-fire pars) with split bars; slowest split in red
  spr.drawFastVLine(166, 22, 146, C_DARK);
  uint32_t maxSplit = 1; int slowest = -1;
  for (int i = (dry ? 0 : 1); i < c.n; i++) {
    uint32_t sp = dry ? c.t[i] : c.t[i] - c.t[i - 1];
    if (sp >= maxSplit) { maxSplit = sp; slowest = i; }
  }
  spr.setTextColor(C_GREY, bg); spr.setTextDatum(TR_DATUM);
  spr.drawString("#", 184, 22); spr.drawString(dry ? "par" : "split", 276, 22); spr.drawString(dry ? "" : "tijd", 316, 22);
  for (int r = 0; r < 7; r++) {
    int i = a.stScroll + r;
    if (i >= c.n) break;
    int y = 40 + r * 18;
    uint32_t split = dry ? c.t[i] : (i ? c.t[i] - c.t[i - 1] : c.t[0]);
    bool isFirst = (i == 0 && !dry);
    int w = isFirst ? 0 : (int)(46L * split / maxSplit);
    uint16_t barC = (i == slowest && c.n > 2) ? TFT_RED : C_SEL;
    if (w > 0) spr.fillRect(190, y + 3, w, 10, barC);
    char s1[12], s2[12]; fmt2(s1, sizeof(s1), split); fmt2(s2, sizeof(s2), c.t[i]);
    spr.setTextColor(TFT_WHITE, bg);
    snprintf(b, sizeof(b), "%d", i + 1); spr.drawString(b, 184, y);
    spr.setTextColor(TFT_WHITE); spr.drawString(isFirst && listen ? "-" : s1, 276, y);
    if (!dry) { spr.setTextColor(C_GREY, bg); spr.drawString(s2, 316, y); }
  }
  if (c.n == 0) { spr.setTextColor(C_GREY, bg); spr.drawString("geen schoten", 312, 40); }
}

static void drawStRun(const AppState& a, int64_t now) {
  char top[40], b[48];
  stTopLine(a, top, sizeof(top));
  Drill d = appCurrentDrill(a.set);
  switch (a.st) {
    case StPhase::Standby:
      spr.fillSprite(C_RED); drawTop(top, C_RED);
      bigText("STAND BY", 85, C_RED);
      spr.setTextFont(2); spr.setTextColor(TFT_LIGHTGREY, C_RED); spr.setTextDatum(TC_DATUM);
      spr.drawString("druk = annuleren", 160, 150);
      break;
    case StPhase::Run: {
      bool listen = a.stMode == ST_LISTEN, dry = a.stMode == ST_DRY;
      uint16_t bg = listen ? C_BLUE : C_GREEN;
      spr.fillSprite(bg); drawTop(top, bg);
      if (listen && a.beepAt == 0) bigText("LUISTEREN", 72, bg);
      else {
        uint32_t ms = a.beepAt && now > a.beepAt ? (uint32_t)((now - a.beepAt) / 1000) : 0;
        fmt2(b, sizeof(b), ms); bigText(b, 72, bg);
      }
      spr.setTextFont(4); spr.setTextColor(TFT_WHITE, bg); spr.setTextDatum(TC_DATUM);
      if (dry) { char p[12]; fmt2(p, sizeof(p), a.dryPar * 10); snprintf(b, sizeof(b), "droog - par %s", p); }
      else {
        char sp[12] = "-";
        if (a.cur.n) fmt2(sp, sizeof(sp), a.cur.n > 1 ? a.cur.t[a.cur.n - 1] - a.cur.t[a.cur.n - 2] : a.cur.t[0]);
        snprintf(b, sizeof(b), "%d schoten   split %s", a.cur.n, sp);
      }
      spr.drawString(b, 160, 118);
      spr.setTextFont(2); spr.setTextColor(TFT_LIGHTGREY, bg);
      if (d.nPar && !listen && !dry) { char p[12]; fmt2(p, sizeof(p), d.par[d.nPar - 1] * 10); snprintf(b, sizeof(b), "par %s   druk = stop", p); }
      else strcpy(b, dry ? "druk = stoppen" : "druk = stop");
      spr.drawString(b, 160, 150);
      break;
    }
    case StPhase::Review: drawReview(a); break;
    case StPhase::Score: {
      spr.fillSprite(C_DONE); drawTop(top, C_DONE);
      spr.setFreeFont(&FreeSansBold12pt7b); spr.setTextColor(TFT_WHITE); spr.setTextDatum(TC_DATUM);
      spr.drawString("COMSTOCK PUNTEN", 160, 22);
      snprintf(b, sizeof(b), "%d", a.stPoints); bigText(b, 90, C_DONE);
      uint32_t total = a.cur.n ? a.cur.t[a.cur.n - 1] : 0;
      char t[12]; fmt2(t, sizeof(t), total);
      if (total) snprintf(b, sizeof(b), "tijd %s   HF %.2f", t, a.stPoints / (total / 1000.0f)); else strcpy(b, "geen tijd");
      spr.setTextFont(4); spr.setTextColor(TFT_WHITE, C_DONE); spr.setTextDatum(TC_DATUM); spr.drawString(b, 160, 132);
      break;
    }
    case StPhase::Rest: {
      spr.fillSprite(C_AMBER); drawTop(top, C_AMBER);
      int64_t remain = a.phaseStartUs + a.phaseDurUs - now; if (remain < 0) remain = 0;
      spr.setFreeFont(&FreeSansBold18pt7b); spr.setTextColor(TFT_WHITE); spr.setTextDatum(TC_DATUM);
      spr.drawString("RUST", 160, 22);
      snprintf(b, sizeof(b), "%ld", (long)((remain + 999999) / 1000000)); bigText(b, 95, C_AMBER);
      char t[12]; fmt2(t, sizeof(t), a.cur.n ? a.cur.t[a.cur.n - 1] : 0);
      if (a.stMode == ST_DRY) snprintf(b, sizeof(b), "vorige par: %s   druk = nu", t);
      else snprintf(b, sizeof(b), "vorige: %s  (%d schoten)   druk = nu", t, a.cur.n);
      spr.setTextFont(2); spr.setTextColor(TFT_WHITE, C_AMBER); spr.setTextDatum(TC_DATUM); spr.drawString(b, 160, 150);
      break;
    }
  }
}

// Statistics for one drill, computed from history (refreshed every 0.5 s)
static void drawStats(const AppState& a) {
  static uint32_t lastT = 0, lastVer = 0; static int lastDrill = -1;
  static int cnt = 0; static uint32_t best = 0, avgT = 0, avgF = 0, avgS = 0;
  static uint32_t series[20]; static int ns = 0;
  const char* name = a.statsDrill < NUM_DRILLS ? DRILLS[a.statsDrill].name : "Luisteren";
  if (millis() - lastT > 500 || lastVer != histVersion() || lastDrill != a.statsDrill) {
    lastT = millis(); lastVer = histVersion(); lastDrill = a.statsDrill;
    cnt = 0; best = 0; ns = 0;
    uint64_t sumT = 0, sumF = 0, sumS = 0; int nS = 0;
    HistRec r;
    for (int i = histCount() - 1; i >= 0; i--) {            // oldest first
      if (!histGet(i, r) || r.n == 0 || strcmp(r.name, name) != 0) continue;
      uint32_t tot = r.t[r.n - 1];
      cnt++; sumT += tot; sumF += r.t[0];
      if (!best || tot < best) best = tot;
      if (r.n > 1) { sumS += (r.t[r.n - 1] - r.t[0]) / (r.n - 1); nS++; }
      if (ns < 20) series[ns++] = tot; else { memmove(series, series + 1, 19 * 4); series[19] = tot; }
    }
    avgT = cnt ? sumT / cnt : 0; avgF = cnt ? sumF / cnt : 0; avgS = nS ? sumS / nS : 0;
  }
  spr.fillSprite(TFT_BLACK);
  char top[40]; snprintf(top, sizeof(top), "STATISTIEK  <  %s  >", name);
  drawTop(top, TFT_BLACK);
  char b[40], t[12];
  spr.setTextFont(2); spr.setTextDatum(TL_DATUM); spr.setTextColor(TFT_WHITE, TFT_BLACK);
  if (!cnt) { spr.drawString("Nog geen strings voor deze drill.", 10, 40);
              spr.setTextColor(C_GREY, TFT_BLACK); spr.drawString("draai = andere drill    druk = terug", 10, 150); return; }
  snprintf(b, sizeof(b), "Strings     %d", cnt); spr.drawString(b, 8, 26);
  fmt2(t, sizeof(t), best); snprintf(b, sizeof(b), "Beste       %s", t); spr.drawString(b, 8, 44);
  fmt2(t, sizeof(t), avgT); snprintf(b, sizeof(b), "Gemiddeld   %s", t); spr.drawString(b, 8, 62);
  bool listen = a.statsDrill >= NUM_DRILLS;
  if (!listen) { fmt2(t, sizeof(t), avgF); snprintf(b, sizeof(b), "1e schot    %s", t); spr.drawString(b, 8, 80); }
  fmt2(t, sizeof(t), avgS); snprintf(b, sizeof(b), "Gem split   %s", t); spr.drawString(b, 8, listen ? 80 : 98);
  // trend graph: last 20 totals
  int gx = 150, gy = 28, gw = 162, gh = 110;
  spr.drawRect(gx, gy, gw, gh, C_DARK);
  uint32_t mn = series[0], mx = series[0];
  for (int i = 0; i < ns; i++) { if (series[i] < mn) mn = series[i]; if (series[i] > mx) mx = series[i]; }
  if (mx == mn) { mx += 100; mn = mn > 100 ? mn - 100 : 0; }
  int px = -1, py = -1;
  for (int i = 0; i < ns; i++) {
    int x = gx + 4 + (ns > 1 ? i * (gw - 8) / (ns - 1) : (gw - 8) / 2);
    int y = gy + gh - 4 - (int)((uint64_t)(series[i] - mn) * (gh - 8) / (mx - mn));
    if (px >= 0) spr.drawLine(px, py, x, y, TFT_CYAN);
    spr.fillCircle(x, y, 2, series[i] == best ? TFT_GREEN : TFT_CYAN);
    px = x; py = y;
  }
  spr.setTextColor(C_GREY, TFT_BLACK); spr.setTextDatum(TR_DATUM);
  fmt2(t, sizeof(t), mx); spr.drawString(t, gx - 2, gy);
  fmt2(t, sizeof(t), mn); spr.drawString(t, gx - 2, gy + gh - 14);
  spr.setTextDatum(TL_DATUM);
  spr.drawString("draai = andere drill    druk = terug", 8, 152);
}

static void drawMicTest(const AppState& a) {
  spr.fillSprite(TFT_BLACK);
  drawTop("MIC TEST", TFT_BLACK);
  char b[40];
  int w = (int)(298L * a.micLevel / 32768);
  int tx = 11 + (int)(298L * MIC_THRESHOLD / 32768);
  spr.drawRect(10, 40, 300, 30, C_GREY);
  spr.fillRect(11, 41, w, 28, a.micLevel > MIC_THRESHOLD ? TFT_RED : TFT_GREEN);
  spr.drawFastVLine(tx, 34, 42, TFT_YELLOW);
  spr.setTextFont(2); spr.setTextColor(TFT_YELLOW, TFT_BLACK); spr.setTextDatum(TC_DATUM);
  spr.drawString("drempel", tx, 76);
  snprintf(b, sizeof(b), "Treffers: %d", a.micHits);
  spr.setTextFont(4); spr.setTextColor(TFT_WHITE, TFT_BLACK); spr.drawString(b, 160, 100);
  snprintf(b, sizeof(b), "gevoeligheid %d   echo %d ms", a.set.stSens, a.set.stEchoMs10 * 10);
  spr.setTextFont(2); spr.setTextColor(C_GREY, TFT_BLACK);
  spr.drawString(b, 160, 132);
  spr.drawString("druk = reset    lang = terug", 160, 150);
}

// ---------------------------------------------------------------------------
// IPSC examen
// ---------------------------------------------------------------------------
static void drawIpDone(const AppState& a) {
  spr.fillSprite(C_DONE);
  drawTop("IPSC EXAMEN - OVERZICHT", C_DONE);
  char b[40];
  bool scoring = a.set.ipScoring;
  spr.setTextFont(2);
  spr.setTextColor(C_GREY, C_DONE); spr.setTextDatum(TL_DATUM); spr.drawString("Stage", 10, 20);
  spr.setTextDatum(TR_DATUM);
  spr.drawString("schoten", 150, 20); spr.drawString("te laat", 215, 20);
  if (scoring) spr.drawString("punten", 290, 20);
  uint16_t total = 0; uint8_t lateTot = 0;
  for (int i = 0; i < IP_STAGES; i++) {
    int y = 37 + i * 15;
    spr.setTextColor(TFT_WHITE, C_DONE); spr.setTextDatum(TL_DATUM);
    snprintf(b, sizeof(b), "%d", i + 1); spr.drawString(b, 14, y);
    spr.setTextDatum(TR_DATUM);
    snprintf(b, sizeof(b), "%d/%d", a.ipShots[i], IPSC[i].shots); spr.drawString(b, 150, y);
    spr.setTextColor(a.ipLate[i] ? TFT_RED : TFT_WHITE, C_DONE);
    snprintf(b, sizeof(b), "%d", a.ipLate[i]); spr.drawString(b, 215, y);
    if (scoring) { spr.setTextColor(TFT_WHITE, C_DONE); snprintf(b, sizeof(b), "%u", a.ipScores[i]); spr.drawString(b, 290, y); }
    total += a.ipScores[i]; lateTot += a.ipLate[i];
  }
  spr.setTextDatum(TC_DATUM); spr.setTextColor(TFT_LIGHTGREY, C_DONE);
  if (scoring) snprintf(b, sizeof(b), "Totaal %u punten   %d te laat   druk = menu", total, lateTot);
  else snprintf(b, sizeof(b), "%d schoten te laat   druk = menu", lateTot);
  spr.drawString(b, 160, 153);
}

static void drawIpRun(const AppState& a, int64_t now) {
  if (a.ip == IpPhase::ExamDone) { drawIpDone(a); return; }
  const IpscStage& st = IPSC[a.ipStage];
  char top[48], b[56];
  snprintf(top, sizeof(top), "IPSC %s%s", st.name, a.ipFull ? "   examen" : "");
  uint32_t winMs = st.windowDs * 100;

  if (a.ip == IpPhase::Review) {
    spr.fillSprite(TFT_BLACK); drawTop(top, TFT_BLACK);
    uint8_t late = 0;
    for (int k = 0; k < a.ipN; k++) if (a.ipT[k] > winMs) late++;
    spr.setTextFont(2); spr.setTextDatum(TL_DATUM); spr.setTextColor(C_GREY, TFT_BLACK);
    spr.drawString(a.ipStopped ? "GESTOPT" : "SCHOTEN", 8, 22);
    snprintf(b, sizeof(b), "%d/%d", a.ipN, st.shots);
    spr.setFreeFont(&FreeSansBold24pt7b); spr.setTextColor(TFT_WHITE); spr.drawString(b, 6, 38);
    spr.setTextFont(2);
    spr.setTextColor(late ? TFT_RED : TFT_GREEN, TFT_BLACK);
    snprintf(b, sizeof(b), late ? "%d te laat" : "alles binnen tijd", late); spr.drawString(b, 8, 90);
    spr.setTextColor(TFT_WHITE, TFT_BLACK);
    char t[12]; fmt2(t, sizeof(t), winMs);
    snprintf(b, sizeof(b), st.windows > 1 ? "max %s per venster" : "max %s", t); spr.drawString(b, 8, 108);
    if (!a.set.ipRecord) { spr.setTextColor(C_GREY, TFT_BLACK); spr.drawString("(mic uit)", 8, 126); }
    spr.setTextColor(C_GREY, TFT_BLACK);
    const char* h;
    if (a.ipFull && a.set.ipScoring) h = "druk = punten invoeren";
    else if (a.ipFull && a.ipStage + 1 < IP_STAGES) h = "druk = volgende stage";
    else if (a.ipFull) h = "druk = overzicht";
    else h = "druk = opnieuw";
    spr.drawString(h, 8, 150);

    spr.drawFastVLine(150, 22, 146, C_DARK);
    spr.setTextDatum(TR_DATUM);
    spr.drawString("#", 172, 22);
    if (st.windows > 1) spr.drawString("venster", 232, 22);
    spr.drawString("tijd", 312, 22);
    for (int r = 0; r < 6; r++) {
      int i = a.ipScroll + r;
      if (i >= a.ipN) break;
      int y = 40 + r * 20;
      bool isLate = a.ipT[i] > winMs;
      spr.setTextColor(TFT_WHITE, TFT_BLACK);
      snprintf(b, sizeof(b), "%d", i + 1); spr.drawString(b, 172, y);
      if (st.windows > 1) { snprintf(b, sizeof(b), "%d", a.ipW[i] + 1); spr.drawString(b, 232, y); }
      fmt2(t, sizeof(t), a.ipT[i]);
      if (isLate) { snprintf(b, sizeof(b), "%s laat", t); spr.setTextColor(TFT_RED, TFT_BLACK); }
      else strcpy(b, t);
      spr.drawString(b, 312, y);
    }
    if (a.ipN == 0) { spr.setTextColor(C_GREY, TFT_BLACK); spr.drawString(a.set.ipRecord ? "geen schoten" : "", 312, 40); }
    return;
  }

  if (a.ip == IpPhase::Score) {
    spr.fillSprite(C_DONE); drawTop(top, C_DONE);
    spr.setFreeFont(&FreeSansBold12pt7b); spr.setTextColor(TFT_WHITE); spr.setTextDatum(TC_DATUM);
    spr.drawString("PUNTEN", 160, 22);
    snprintf(b, sizeof(b), "%u", a.ipScoreEdit); bigText(b, 85, C_DONE);
    spr.setTextFont(2); spr.setTextColor(TFT_LIGHTGREY, C_DONE); spr.setTextDatum(TC_DATUM);
    spr.drawString("A = 5   C = 3   D = 1      draai = punten   druk = opslaan", 160, 140);
    return;
  }

  uint16_t bg = C_RED; const char* label = ""; char num[16] = "";
  int64_t remain = 0;
  switch (a.ip) {
    case IpPhase::Standby: label = "STAND BY"; break;
    case IpPhase::Fire: {
      bg = C_GREEN; label = "VUUR";
      int64_t end = a.ipWinStart ? a.ipWinStart + winMs * 1000LL : now + winMs * 1000LL;
      remain = end - now; if (remain < 0) remain = 0;
      long t = (long)((remain + 99999) / 100000); snprintf(num, sizeof(num), "%ld.%ld", t / 10, t % 10);
      break;
    }
    case IpPhase::Pause: {
      bool more = a.ipWindow + 1 < st.windows;
      bg = more ? C_AMBER : C_RED; label = more ? "PAUZE" : "STOP";
      remain = a.phaseStartUs + a.phaseDurUs - now; if (remain < 0) remain = 0;
      if (more) snprintf(num, sizeof(num), "%ld", (long)((remain + 999999) / 1000000));
      break;
    }
    default: break;
  }
  spr.fillSprite(bg); drawTop(top, bg);
  spr.setFreeFont(&FreeSansBold18pt7b); spr.setTextColor(TFT_WHITE); spr.setTextDatum(TC_DATUM);
  spr.drawString(label, 160, 20);
  if (num[0]) bigText(num, 92, bg);
  else if (a.ip == IpPhase::Standby) {
    spr.setTextFont(4); spr.setTextColor(TFT_WHITE, bg); spr.setTextDatum(MC_DATUM);
    spr.drawString("handen op schouderhoogte", 160, 90);
  }
  spr.setTextFont(2); spr.setTextColor(TFT_WHITE, bg); spr.setTextDatum(TC_DATUM);
  if (st.windows > 1 && a.ip != IpPhase::Standby) snprintf(b, sizeof(b), "%s  (%d/%d)", st.desc, a.ipWindow + 1, st.windows);
  else snprintf(b, sizeof(b), "%s", st.desc);
  spr.drawString(b, 160, 128);
  spr.setTextColor(TFT_LIGHTGREY, bg);
  if (a.ip == IpPhase::Standby) snprintf(b, sizeof(b), "%s%sdruk = annuleren", st.note, st.note[0] ? "   " : "");
  else snprintf(b, sizeof(b), "%d schoten   druk = stop", a.ipN);
  spr.drawString(b, 160, 150);
}

static void drawOta() {
  spr.fillSprite(C_BLUE);
  bigText("UPDATE", 70, C_BLUE);
  spr.setTextFont(2); spr.setTextColor(TFT_WHITE, C_BLUE); spr.setTextDatum(TC_DATUM);
  spr.drawString("Nieuwe firmware wordt geladen - niet uitzetten", 160, 130);
}

static void shutdown() {
  spr.fillSprite(TFT_BLACK);
  spr.setFreeFont(&FreeSansBold18pt7b); spr.setTextColor(TFT_WHITE); spr.setTextDatum(MC_DATUM);
  spr.drawString("Uitschakelen", 160, 70);
  spr.setTextFont(2); spr.setTextColor(C_GREY, TFT_BLACK);
  spr.drawString("aanzetten: knop 1 s ingedrukt houden", 160, 120);
  spr.pushSprite(0, 0);
  delay(1200);
  tft.writecommand(0x28);
  tft.writecommand(0x10);
  powerOff();
}

// ---------------------------------------------------------------------------
void uiRender() {
  battUpdate();
  AppState a = appSnapshot();
  if (a.powerOff) shutdown();
  int64_t now = esp_timer_get_time();
  if (wifiOtaActive()) drawOta();
  else switch (a.scr) {
    case Scr::Main:      drawMain(a); break;
    case Scr::DiscRun:   drawDiscRun(a, now); break;
    case Scr::StRun:     drawStRun(a, now); break;
    case Scr::IpRun:     drawIpRun(a, now); break;
    case Scr::StMicTest: drawMicTest(a); break;
    case Scr::StStats:   drawStats(a); break;
    default:             drawList(a, a.scr); break;
  }
  spr.pushSprite(0, 0);
}
