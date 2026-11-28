#include "app.h"
#include "menus.h"
#include "audio.h"
#include "leds.h"
#include "input.h"
#include "mic.h"
#include "history.h"
#include "matches.h"
#include "battery.h"
#include "wifi_mgr.h"
#include <esp_timer.h>
#include <esp_random.h>

// ---------------------------------------------------------------------------
// Data
// ---------------------------------------------------------------------------
const Drill DRILLS[] = {                      // par in 10 ms units
  {"Vrij",          0,  0, {0}},
  {"Eigen par",     0,  0, {0}},              // filled from settings
  {"Bill drill",    6,  1, {300}},
  {"El Presidente", 12, 1, {1000}},
  {"Draw 1 schot",  1,  1, {150}},
  {"Reload 1-R-1",  2,  1, {300}},
  {"F.A.S.T.",      6,  1, {500}},
  {"Mozambique",    3,  1, {250}},
};
const uint8_t NUM_DRILLS = sizeof(DRILLS) / sizeof(DRILLS[0]);

// Examen Dynamisch Pistool/Revolver (stage 2 and 6: 8 s pause between windows)
const IpscStage IPSC[IP_STAGES] = {
  {"Stage 1", "6 treffers op T1",                    "",                              6, 1, 150},
  {"Stage 2", "1 treffer op T1 - 6 keer",            "2,5 s per schot, 8 s pauze",   6, 6,  25},
  {"Stage 3", "T1, T2, T3 - herladen - T1, T2, T3",  "incl. herladen",                6, 1, 120},
  {"Stage 4", "2x T1+T2 - verplaatsen - 2x T3+T4",   "Pos 1: 15 m, Pos 2: 10 m",      8, 1, 150},
  {"Stage 5", "T1, T2, T3 - herladen - T1, T2, T3",  "incl. herladen",                6, 1,  90},
  {"Stage 6", "2 treffers op T1 - 4 keer",           "2 s per 2 schoten, 8 s pauze", 8, 4,  20},
  {"Stage 7", "2x T1-T3 - herladen - 2x T1-T3",      "incl. herladen",               12, 1, 110},
};

Drill appCurrentDrill(const Settings& s) {
  uint8_t i = s.stDrill < NUM_DRILLS ? s.stDrill : 0;
  Drill d = DRILLS[i];
  if (i == 1) {
    d.nPar = s.parCount;
    for (int k = 0; k < MAX_PARS; k++) d.par[k] = s.par[k];
    for (int k = 1; k < d.nPar; k++) if (d.par[k] < d.par[k - 1]) d.par[k] = d.par[k - 1];
  }
  return d;
}

static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static AppState S, published;
static QueueHandle_t settingsQ;
static const int64_t SEC = 1000000LL;

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
static uint8_t clampAdd(int v, int d, int lo, int hi) {
  int n = v + d; return (uint8_t)(n < lo ? lo : (n > hi ? hi : n));
}
static uint16_t clampAdd16(int v, int d, int lo, int hi) {
  int n = v + d; return (uint16_t)(n < lo ? lo : (n > hi ? hi : n));
}
static int accel(int32_t det, int slow, int fast) { return (det > 1 || det < -1) ? det * fast : det * slow; }

static void applyOutputs() {
  audioSetVolume(G.volume);
  ledsSetLevel(G.ledLevel);
  audioSetBuzzer(G.buzzerOn, G.buzzerPin);
  micSetEcho(G.stEchoMs10 * 10);
}

bool appIsBusy(const AppState& a) {
  if (a.scr == Scr::DiscRun)
    return !(a.sp == SpPhase::SeriesDone || a.sp == SpPhase::MatchDone || a.sp == SpPhase::Aborted || a.sp == SpPhase::Score);
  if (a.scr == Scr::StRun) return a.st == StPhase::Standby || a.st == StPhase::Run || a.st == StPhase::Rest;
  if (a.scr == Scr::IpRun) return a.ip == IpPhase::Standby || a.ip == IpPhase::Fire || a.ip == IpPhase::Pause;
  return a.scr == Scr::StMicTest;
}

static bool confirmed(int i, int64_t now) {      // true on the 2nd press within 3 s
  if (S.confirmScr == S.scr && S.confirmIdx == i && now < S.confirmUntil) { S.confirmUntil = 0; return true; }
  S.confirmScr = S.scr; S.confirmIdx = i; S.confirmUntil = now + 3 * SEC;
  return false;
}

static Scr parentOf(Scr s) {
  switch (s) {
    case Scr::Settings: case Scr::DiscList: case Scr::StMenu: case Scr::IpMenu: return Scr::Main;
    case Scr::IpSettings: case Scr::IpRun: return Scr::IpMenu;
    case Scr::Wifi:        return Scr::Settings;
    case Scr::DiscMenu:    return S.discIdx == 0 ? Scr::Main : Scr::DiscList;
    case Scr::DiscSettings: return Scr::DiscMenu;
    case Scr::DiscResults: return S.resultsBack;
    case Scr::DiscRun:     return S.spResultView ? Scr::DiscResults : Scr::DiscMenu;
    case Scr::StPar:       return Scr::StSettings;
    case Scr::StMicTest:   return Scr::Settings;
    case Scr::StRun:       return S.stFromHistory ? Scr::StHistory : Scr::StMenu;
    default:               return Scr::StMenu;
  }
}

static void goTo(Scr s) { S.scr = s; S.editing = false; S.confirmUntil = 0; }

static void leave() {
  Scr s = S.scr;
  if (s == Scr::Settings || s == Scr::StPar || s == Scr::StSettings || s == Scr::IpSettings) settingsSave();
  if (s == Scr::Settings) { micApplyGain(G.stSens); applyOutputs(); }
  if (s == Scr::DiscSettings) { discSet(S.discIdx, S.disc); S.discVer = discVersion(); }
  if (s == Scr::StMicTest || s == Scr::StRun || s == Scr::IpRun) micArm(false);
  ledsSet(0, 0, 0);
  goTo(parentOf(s));
}

static void loadDisc(uint8_t i) {
  if (i >= discCount()) i = 0;
  S.discIdx = i;
  discGet(i, S.disc);
  S.discVer = discVersion();
}

// ---------------------------------------------------------------------------
// Disciplines (Service Pistol + own)
// ---------------------------------------------------------------------------
static void spLeds(SpPhase p) {
  switch (p) {
    case SpPhase::Load: case SpPhase::NotReady: ledsSet(255, 110, 0); break;
    case SpPhase::Fire: ledsSet(0, 255, 0); break;
    case SpPhase::Score: case SpPhase::MatchDone: ledsSet(0, 0, 0); break;
    default: ledsSet(255, 0, 0); break;
  }
}
static void spEnter(SpPhase p, int64_t start, int64_t dur) {
  S.sp = p; S.phaseStartUs = start; S.phaseDurUs = dur; spLeds(p);
}
static void spAttention(int64_t t) {
  spEnter(SpPhase::Attention, t, S.disc.attSec * SEC);
  if (S.disc.attTone) audioPlay(Snd::Attention);
}
static void spStart(uint8_t idx, int64_t now) {
  S.spSeries = idx; S.spWindow = 0; S.spResultView = false;
  if (idx == 0) memset(S.spScores, 0, sizeof(S.spScores));
  goTo(Scr::DiscRun);
  spEnter(SpPhase::Load, now, S.disc.loadSec * SEC);
  audioPlay(Snd::Load);
}
static void spMatchDone() {
  strncpy(S.mName, S.disc.name, sizeof(S.mName) - 1);
  S.mN = S.disc.nSeries;
  if (S.disc.scoring) matchAdd(S.disc.name, S.disc.nSeries, S.spScores);
  spEnter(SpPhase::MatchDone, 0, 0);
}
static void spNext(int64_t now) {                 // after a series (and its score)
  if (S.spMatch && S.spSeries + 1 < S.disc.nSeries) spStart(S.spSeries + 1, now);
  else if (S.spMatch) spMatchDone();
  else leave();
}

static void spTick(int64_t now, int32_t det, BtnEv b) {
  const SeriesCfg& sd = S.disc.s[S.spSeries];
  int64_t end = S.phaseStartUs + S.phaseDurUs;
  int64_t fire = sd.fireDs * 100000LL;
  bool press = (b == BtnEv::Short);
  switch (S.sp) {
    case SpPhase::Load:
      if (press) spAttention(now); else if (now >= end) spAttention(end);
      break;
    case SpPhase::Attention:
      if (press) { spEnter(SpPhase::NotReady, now, NOT_READY_WAIT_S * SEC); audioPlay(Snd::NotReady); }
      else if (now >= end) { spEnter(SpPhase::Fire, end, fire); audioPlay(Snd::Start); }
      break;
    case SpPhase::NotReady:
      if (press) spAttention(now); else if (now >= end) spAttention(end);
      break;
    case SpPhase::Fire:
      if (press) { audioPlay(Snd::Stop); spEnter(SpPhase::Aborted, now, 0); }
      else if (now >= end) {
        audioPlay(Snd::Stop);
        if (S.spWindow + 1 < sd.windows) spEnter(SpPhase::Recover, end, S.disc.recSec * SEC);
        else                             spEnter(SpPhase::SeriesDone, end, 0);
      }
      break;
    case SpPhase::Recover:
      if (press) spEnter(SpPhase::Aborted, now, 0);
      else if (now >= end) { S.spWindow++; spEnter(SpPhase::Fire, end, fire); audioPlay(Snd::Start); }
      break;
    case SpPhase::SeriesDone:
      if (press) {
        if (S.spMatch && S.disc.scoring) { S.spScoreEdit = S.spScores[S.spSeries]; spEnter(SpPhase::Score, 0, 0); }
        else spNext(now);
      }
      break;
    case SpPhase::Score:
      if (det) S.spScoreEdit = clampAdd16(S.spScoreEdit, accel(det, 1, 5), 0, 999);
      if (press) { S.spScores[S.spSeries] = S.spScoreEdit; spNext(now); }
      break;
    case SpPhase::MatchDone:
      if (press) leave();
      break;
    case SpPhase::Aborted:
      if (press) spStart(S.spSeries, now);
      break;
  }
}

// ---------------------------------------------------------------------------
// Shot timer
// ---------------------------------------------------------------------------
static void drainShots() { int64_t t; while (micPopShot(&t)) {} }

static void stStandby(int64_t now) {
  int64_t delay = 0;
  if (G.stStartMode == 1) delay = G.stDelayMin * 100000LL;
  else if (G.stStartMode == 2) {
    int span = (G.stDelayMax - G.stDelayMin) * 10;               // in 10 ms
    delay = (G.stDelayMin * 10 + (span > 0 ? (int)(esp_random() % (span + 1)) : 0)) * 10000LL;
  }
  micArm(false);
  S.st = StPhase::Standby;
  S.phaseStartUs = now; S.phaseDurUs = delay;
  if (S.stMode != ST_DRY) S.cur.n = 0;
  S.parIdx = 0; S.beepAt = 0; S.lastShotUs = 0;
  ledsSet(255, 0, 0);
}

static void stBegin(uint8_t mode, int64_t now) {
  S.stMode = mode; S.stRep = 0; S.stFromHistory = false; S.stSaved = false;
  S.cur.n = 0; S.stPoints = 0;
  if (mode == ST_LISTEN)   strcpy(S.stName, "Luisteren");
  else if (mode == ST_DRY) strcpy(S.stName, "Droogtraining");
  else { Drill d = appCurrentDrill(G); strncpy(S.stName, d.name, sizeof(S.stName) - 1); }
  goTo(Scr::StRun);
  if (mode == ST_LISTEN) {                       // no beep: arm and wait for the first shot
    drainShots(); micArm(true);
    S.st = StPhase::Run; S.phaseStartUs = now; S.phaseDurUs = 0;
    S.beepAt = 0; S.lastShotUs = 0;
    ledsSet(0, 0, 255);
  } else stStandby(now);
}

static void stSave(uint16_t points) {
  if (S.stMode != ST_DRY) histAdd(S.stName, S.cur.n, S.cur.t, points, S.stMode == ST_LISTEN ? 1 : 0);
  S.stSaved = true;
}

static void stAfterSave(int64_t now) {
  uint8_t reps = S.stMode == ST_DRY ? G.dryReps : (S.stMode == ST_LISTEN ? 1 : G.stReps);
  uint8_t rest = S.stMode == ST_DRY ? G.dryRestSec : G.stRestSec;
  if (S.stRep + 1 < reps) {
    S.st = StPhase::Rest; S.phaseStartUs = now; S.phaseDurUs = rest * SEC;
    ledsSet(255, 110, 0);
  } else { S.st = StPhase::Review; ledsSet(0, 0, 0); }
}

static void stEnd(int64_t now) {
  micArm(false);
  S.stScroll = S.cur.n > 7 ? S.cur.n - 7 : 0;
  S.stPoints = 0; S.stSaved = false;
  if (G.stComstock && S.stMode == ST_NORMAL) { S.st = StPhase::Review; ledsSet(0, 0, 0); }
  else { stSave(0); stAfterSave(now); }
}

static void stTick(int64_t now, int32_t det, BtnEv b) {
  bool press = (b == BtnEv::Short);
  Drill d = appCurrentDrill(G);
  switch (S.st) {
    case StPhase::Standby:
      if (press) { leave(); break; }
      if (now >= S.phaseStartUs + S.phaseDurUs) {
        drainShots();
        audioPlay(Snd::Start);
        S.st = StPhase::Run; S.phaseStartUs = now; S.phaseDurUs = 0;
        if (S.stMode == ST_DRY) {
          int span = G.dryParMax > G.dryParMin ? G.dryParMax - G.dryParMin : 0;
          S.dryPar = G.dryParMin + (span ? esp_random() % (span + 1) : 0);
        } else micArm(true);
        ledsSet(0, 255, 0);
      }
      break;

    case StPhase::Run: {
      if (S.stMode == ST_LISTEN) {
        int64_t ts;
        while (micPopShot(&ts)) {
          if (S.beepAt == 0) S.beepAt = ts;                   // first shot = t0
          if (S.cur.n < MAX_SHOTS) { S.cur.t[S.cur.n++] = (uint32_t)((ts - S.beepAt) / 1000); S.lastShotUs = ts; }
        }
        bool end = press;
        if (S.cur.n > 0) end |= now - S.lastShotUs > G.stAutoStop * SEC;
        end |= now - S.phaseStartUs > 300 * SEC;
        if (end) stEnd(now);
        break;
      }
      if (S.beepAt == 0) {
        int64_t o = audioLastOnsetUs();
        if (o >= S.phaseStartUs) S.beepAt = o;
      }
      if (S.stMode == ST_DRY) {
        if (S.beepAt && S.parIdx == 0 && now >= S.beepAt + S.dryPar * 10000LL - audioLatencyUs()) {
          audioPlay(Snd::Par); S.parIdx = 1;
        }
        if (press) { leave(); break; }
        if (S.beepAt && now >= S.beepAt + S.dryPar * 10000LL + 800000LL) {
          if (S.cur.n < MAX_SHOTS) S.cur.t[S.cur.n++] = S.dryPar * 10;
          S.stSaved = true;
          stAfterSave(now);
        }
        break;
      }
      if (S.beepAt) {
        int64_t ts;
        while (micPopShot(&ts)) {
          if (ts > S.beepAt && S.cur.n < MAX_SHOTS) {
            S.cur.t[S.cur.n++] = (uint32_t)((ts - S.beepAt) / 1000);
            S.lastShotUs = ts;
          }
        }
        if (S.parIdx < d.nPar && now >= S.beepAt + d.par[S.parIdx] * 10000LL - audioLatencyUs()) {
          audioPlay(Snd::Par); S.parIdx++;
        }
      }
      bool end = press;
      if (S.beepAt) {
        if (d.nPar) end |= now >= S.beepAt + d.par[d.nPar - 1] * 10000LL + SEC;
        else        end |= S.cur.n > 0 && now - S.lastShotUs > G.stAutoStop * SEC;
        end |= now - S.beepAt > 120 * SEC;
      }
      if (end) stEnd(now);
      break;
    }

    case StPhase::Review: {
      int maxScroll = S.cur.n > 7 ? S.cur.n - 7 : 0;
      if (det) S.stScroll = clampAdd(S.stScroll, det, 0, maxScroll);
      if (press) {
        if (S.stFromHistory) leave();
        else if (!S.stSaved) { S.stPoints = S.cur.n * 5 > 999 ? 999 : S.cur.n * 5; S.st = StPhase::Score; }
        else stBegin(S.stMode, now);             // again, same mode
      }
      break;
    }

    case StPhase::Score:
      if (det) S.stPoints = clampAdd16(S.stPoints, accel(det, 1, 5), 0, 999);
      if (press) { stSave(S.stPoints); stAfterSave(now); }
      break;

    case StPhase::Rest:
      if (press || now >= S.phaseStartUs + S.phaseDurUs) { S.stRep++; stStandby(now); }
      break;
  }
}

// ---------------------------------------------------------------------------
// IPSC - Examen Dynamisch Pistool/Revolver
// ---------------------------------------------------------------------------
static void ipStandby(uint8_t stage, int64_t now) {
  S.ipStage = stage; S.ipWindow = 0; S.ipN = 0; S.ipScroll = 0; S.ipStopped = false;
  int span = (G.ipDelayMax - G.ipDelayMin) * 10;                    // in 10 ms
  int64_t delay = (G.ipDelayMin * 10 + (span > 0 ? (int)(esp_random() % (span + 1)) : 0)) * 10000LL;
  micArm(false);
  S.ip = IpPhase::Standby; S.phaseStartUs = now; S.phaseDurUs = delay;
  goTo(Scr::IpRun);
  ledsSet(255, 0, 0);
}

static void ipFireWindow(int64_t now) {
  if (G.ipRecord) { if (S.ipWindow == 0) drainShots(); micArm(true); }
  audioPlay(Snd::Start);
  S.ip = IpPhase::Fire; S.phaseStartUs = now; S.phaseDurUs = 0; S.ipWinStart = 0;
  ledsSet(0, 255, 0);
}

static void ipToReview() {
  micArm(false);
  const IpscStage& st = IPSC[S.ipStage];
  uint8_t late = 0;
  for (int k = 0; k < S.ipN; k++) if (S.ipT[k] > st.windowDs * 100) late++;
  S.ipShots[S.ipStage] = S.ipN; S.ipLate[S.ipStage] = late;
  S.ipScroll = S.ipN > 6 ? S.ipN - 6 : 0;
  S.ip = IpPhase::Review;
  ledsSet(0, 0, 0);
}

static void ipCollect() {
  if (!S.ipWinStart) { drainShots(); return; }
  int64_t ts;
  while (micPopShot(&ts)) {
    if (ts < S.ipWinStart || S.ipN >= MAX_SHOTS) continue;
    int64_t ms = (ts - S.ipWinStart) / 1000;
    S.ipT[S.ipN] = ms > 65000 ? 65000 : (uint16_t)ms;
    S.ipW[S.ipN] = S.ipWindow;
    S.ipN++;
  }
}

static void ipExamDone() {
  if (G.ipScoring) matchAdd("IPSC examen", IP_STAGES, S.ipScores);
  S.ip = IpPhase::ExamDone;
  ledsSet(0, 0, 0);
}

static void ipAfterStage(int64_t now) {       // after review (and score)
  if (S.ipFull && S.ipStage + 1 < IP_STAGES) ipStandby(S.ipStage + 1, now);
  else if (S.ipFull) ipExamDone();
  else ipStandby(S.ipStage, now);             // single stage: again
}

static void ipTick(int64_t now, int32_t det, BtnEv b) {
  const IpscStage& st = IPSC[S.ipStage];
  bool press = (b == BtnEv::Short);
  int64_t winUs = st.windowDs * 100000LL;
  switch (S.ip) {
    case IpPhase::Standby:
      if (press) { leave(); break; }
      if (now >= S.phaseStartUs + S.phaseDurUs) ipFireWindow(now);
      break;

    case IpPhase::Fire:
      if (!S.ipWinStart) {
        int64_t o = audioLastOnsetUs();
        if (o >= S.phaseStartUs) S.ipWinStart = o;
      }
      ipCollect();
      if (press) { audioPlay(Snd::StopShort); S.ipStopped = true; ipToReview(); break; }
      if (S.ipWinStart && now >= S.ipWinStart + winUs - audioLatencyUs()) {
        audioPlay(Snd::StopShort);             // stop signal exactly at the end of the time
        S.ip = IpPhase::Pause; S.phaseStartUs = now;
        bool more = S.ipWindow + 1 < st.windows;
        S.phaseDurUs = more ? G.ipPauseSec * SEC : 1500000LL;   // last window: 1.5 s to catch late shots
        ledsSet(255, more ? 110 : 0, 0);
      }
      break;

    case IpPhase::Pause:                         // shots now are late for the window just ended
      ipCollect();
      if (press) { S.ipStopped = true; ipToReview(); break; }
      if (now >= S.phaseStartUs + S.phaseDurUs) {
        if (S.ipWindow + 1 < st.windows) { S.ipWindow++; ipFireWindow(now); }
        else ipToReview();
      }
      break;

    case IpPhase::Review: {
      int maxScroll = S.ipN > 6 ? S.ipN - 6 : 0;
      if (det) S.ipScroll = clampAdd(S.ipScroll, det, 0, maxScroll);
      if (press) {
        if (S.ipFull && G.ipScoring) { S.ipScoreEdit = S.ipScores[S.ipStage]; S.ip = IpPhase::Score; }
        else ipAfterStage(now);
      }
      break;
    }

    case IpPhase::Score:
      if (det) S.ipScoreEdit = clampAdd16(S.ipScoreEdit, accel(det, 1, 5), 0, 999);
      if (press) { S.ipScores[S.ipStage] = S.ipScoreEdit; ipAfterStage(now); }
      break;

    case IpPhase::ExamDone:
      if (press) leave();
      break;
  }
}

static void ipStartExam(int64_t now) {
  S.ipFull = true;
  memset(S.ipShots, 0, sizeof(S.ipShots)); memset(S.ipLate, 0, sizeof(S.ipLate));
  memset(S.ipScores, 0, sizeof(S.ipScores));
  ipStandby(0, now);
}

static void stOpenHistory(int i) {
  HistRec r;
  if (!histGet(i, r)) return;
  S.cur.n = r.n;
  memcpy(S.cur.t, r.t, r.n * sizeof(uint32_t));
  strncpy(S.stName, r.name, sizeof(S.stName) - 1);
  S.stPoints = r.points;
  S.stMode = (r.flags & 1) ? ST_LISTEN : ST_NORMAL;
  S.stSaved = true; S.stFromHistory = true;
  S.stScroll = 0;
  S.st = StPhase::Review;
  goTo(Scr::StRun);
}

// ---------------------------------------------------------------------------
// List screens
// ---------------------------------------------------------------------------
static bool isEditable(Scr s, int i) {
  switch (s) {
    case Scr::Settings:     return i <= 1 || i == 5 || i == 6 || i == 8;
    case Scr::IpSettings:   return i <= 2;
    case Scr::DiscSettings: return i <= 2;
    case Scr::StPar:        return i <= 4;
    case Scr::StSettings:   return i == 1 || i == 2 || (i >= 4 && i <= 6) || (i >= 8 && i <= 11);
    default:                return false;
  }
}

static void onEdit(Scr s, int i, int32_t det) {
  switch (s) {
    case Scr::Settings:
      if (i == 0) { G.volume = clampAdd(G.volume, det, 0, 10); audioSetVolume(G.volume); audioPlay(Snd::Click); }
      if (i == 1) { G.ledLevel = clampAdd(G.ledLevel, det, 1, 10); ledsSetLevel(G.ledLevel); }
      if (i == 5) G.stSens     = clampAdd(G.stSens, det, 1, 10);
      if (i == 6) G.stEchoMs10 = clampAdd(G.stEchoMs10, det, 2, 50);
      if (i == 8) {
        static const uint8_t opts[] = {0, 5, 10, 15, 30, 60};
        int k = 0;
        for (int j = 0; j < 6; j++) if (opts[j] == G.autoOffMin) k = j;
        G.autoOffMin = opts[clampAdd(k, det, 0, 5)];
      }
      break;
    case Scr::DiscSettings:
      if (i == 0) S.disc.loadSec = clampAdd(S.disc.loadSec, det * 5, 0, 250);
      if (i == 1) S.disc.attSec  = clampAdd(S.disc.attSec, det, 1, 10);
      if (i == 2) S.disc.recSec  = clampAdd(S.disc.recSec, det, 1, 30);
      break;
    case Scr::StPar:
      if (i == 0) G.parCount = clampAdd(G.parCount, det, 1, MAX_PARS);
      else G.par[i - 1] = clampAdd16(G.par[i - 1], accel(det, 5, 25), 10, 9999);
      break;
    case Scr::StSettings:
      switch (i) {
        case 1:  G.stDelayMin = clampAdd(G.stDelayMin, det, 0, 100);
                 if (G.stDelayMax < G.stDelayMin) G.stDelayMax = G.stDelayMin; break;
        case 2:  G.stDelayMax = clampAdd(G.stDelayMax, det, 0, 100);
                 if (G.stDelayMin > G.stDelayMax) G.stDelayMin = G.stDelayMax; break;
        case 4:  G.stReps     = clampAdd(G.stReps, det, 1, 20); break;
        case 5:  G.stRestSec  = clampAdd(G.stRestSec, det, 3, 60); break;
        case 6:  G.stAutoStop = clampAdd(G.stAutoStop, det, 1, 15); break;
        case 8:  G.dryParMin  = clampAdd16(G.dryParMin, accel(det, 5, 25), 20, 3000);
                 if (G.dryParMax < G.dryParMin) G.dryParMax = G.dryParMin; break;
        case 9:  G.dryParMax  = clampAdd16(G.dryParMax, accel(det, 5, 25), 20, 3000);
                 if (G.dryParMin > G.dryParMax) G.dryParMin = G.dryParMax; break;
        case 10: G.dryReps    = clampAdd(G.dryReps, det, 1, 50); break;
        case 11: G.dryRestSec = clampAdd(G.dryRestSec, det, 1, 60); break;
      }
      break;
    case Scr::IpSettings:
      if (i == 0) { G.ipDelayMin = clampAdd(G.ipDelayMin, det, 0, 100);
                    if (G.ipDelayMax < G.ipDelayMin) G.ipDelayMax = G.ipDelayMin; }
      if (i == 1) { G.ipDelayMax = clampAdd(G.ipDelayMax, det, 0, 100);
                    if (G.ipDelayMin > G.ipDelayMax) G.ipDelayMin = G.ipDelayMax; }
      if (i == 2) G.ipPauseSec = clampAdd(G.ipPauseSec, det, 1, 30);
      break;
    default: break;
  }
}

static void onPress(Scr s, int i, int64_t now) {
  if (isEditable(s, i)) {
    S.editing = !S.editing;
    if (s == Scr::Settings && i == 1) { if (S.editing) ledsSet(0, 255, 0); else ledsSet(0, 0, 0); }
    return;
  }
  int nSer = S.disc.nSeries;
  switch (s) {
    case Scr::Main:
      if (i == 0) goTo(Scr::StMenu);
      if (i == 1) { loadDisc(0); S.sel[(int)Scr::DiscMenu] = 0; goTo(Scr::DiscMenu); }
      if (i == 2) goTo(Scr::DiscList);
      if (i == 3) goTo(Scr::IpMenu);
      if (i == 4) goTo(Scr::Settings);
      break;
    case Scr::Settings:
      if (i == 2) { G.buzzerOn = !G.buzzerOn; applyOutputs(); }
      if (i == 3) { audioSetBuzzer(false, G.buzzerPin);
                    G.buzzerPin = (G.buzzerPin == PIN_IIC_SCL) ? PIN_IIC_SDA : PIN_IIC_SCL; applyOutputs(); }
      if (i == 4) audioPlay(Snd::Test);
      if (i == 7) {                                // apply sensitivity/echo, then test
        settingsSave(); micApplyGain(G.stSens); applyOutputs();
        S.micHits = 0; S.micLevel = 0; drainShots(); micArm(true); goTo(Scr::StMicTest);
      }
      if (i == 9) { settingsSave(); goTo(Scr::Wifi); }
      if (i == 10 && confirmed(i, now)) battCalibrateFull();
      if (i == 11) { settingsSave(); S.powerOff = true; }
      if (i == 13) leave();
      break;
    case Scr::Wifi:
      if (i == 0) { G.wifiMode = (G.wifiMode + 1) % 3; settingsSave(); wifiSetMode(G.wifiMode); }
      if (i == 1) {
        if (wifiGetStatus().mode == WifiMode::Portal) wifiStopPortal();
        else { G.wifiMode = 1; settingsSave(); wifiStartPortal(); }
      }
      if (i == 5) leave();
      break;
    case Scr::DiscList: {
      int n = discCount() - 1;
      if (n <= 0) { if (i == 1) leave(); }
      else if (i < n) { loadDisc(i + 1); S.sel[(int)Scr::DiscMenu] = 0; goTo(Scr::DiscMenu); }
      else leave();
      break;
    }
    case Scr::DiscMenu:
      if (i == 0)                { S.spMatch = true;  spStart(0, now); }
      else if (i <= nSer)        { S.spMatch = false; spStart(i - 1, now); }
      else if (i == nSer + 1)    { S.sel[(int)Scr::DiscResults] = 0; S.resultsBack = Scr::DiscMenu; goTo(Scr::DiscResults); }
      else if (i == nSer + 2)    goTo(Scr::DiscSettings);
      else leave();
      break;
    case Scr::DiscSettings:
      if (i == 3) S.disc.attTone = !S.disc.attTone;
      if (i == 4) S.disc.scoring = !S.disc.scoring;
      if (i == 5 && S.discIdx == 0 && confirmed(i, now)) discDefaultServicePistol(S.disc);
      if (i == 6) leave();
      break;
    case Scr::DiscResults: {
      int n = matchCount();
      if (i < n) {
        MatchRec r;
        if (matchGet(i, r)) {
          memcpy(S.spScores, r.score, sizeof(S.spScores));
          strncpy(S.mName, r.name, sizeof(S.mName) - 1); S.mN = r.n;
          S.spResultView = true; S.sp = SpPhase::MatchDone; goTo(Scr::DiscRun);
        }
      } else if (i == n) { if (confirmed(i, now)) matchClear(); }
      else leave();
      break;
    }
    case Scr::StMenu:
      switch (i) {
        case 0: stBegin(ST_NORMAL, now); break;
        case 1: S.sel[(int)Scr::StDrill] = G.stDrill; goTo(Scr::StDrill); break;
        case 2: stBegin(ST_LISTEN, now); break;
        case 3: stBegin(ST_DRY, now); break;
        case 4: S.statsDrill = G.stDrill; goTo(Scr::StStats); break;
        case 5: S.sel[(int)Scr::StHistory] = 0; goTo(Scr::StHistory); break;
        case 6: goTo(Scr::StSettings); break;
        case 7: leave(); break;
      }
      break;
    case Scr::StDrill:
      if (i < NUM_DRILLS) { G.stDrill = i; settingsSave(); }
      leave();
      break;
    case Scr::StPar:
      leave();
      break;
    case Scr::StSettings:
      if (i == 0)  G.stStartMode = (G.stStartMode + 1) % 3;
      if (i == 3)  goTo(Scr::StPar);
      if (i == 7)  G.stComstock = !G.stComstock;
      if (i == 12) leave();
      break;
    case Scr::IpMenu:
      if (i == 0)                    ipStartExam(now);
      else if (i <= IP_STAGES)       { S.ipFull = false; ipStandby(i - 1, now); }
      else if (i == IP_STAGES + 1)   { S.sel[(int)Scr::DiscResults] = 0; S.resultsBack = Scr::IpMenu; goTo(Scr::DiscResults); }
      else if (i == IP_STAGES + 2)   goTo(Scr::IpSettings);
      else leave();
      break;
    case Scr::IpSettings:
      if (i == 3) G.ipRecord  = !G.ipRecord;
      if (i == 4) G.ipScoring = !G.ipScoring;
      if (i == 5) leave();
      break;
    case Scr::StHistory: {
      int n = histCount();
      if (i < n) stOpenHistory(i);
      else if (i == n) { if (confirmed(i, now)) histClear(); }
      else leave();
      break;
    }
    default: break;
  }
}

static void listTick(int64_t now, int32_t det, BtnEv b) {
  Scr s = S.scr;
  int n = menuCount(S, s);
  uint8_t& sel = S.sel[(int)s];
  if (n <= 0) return;
  if (sel >= n) sel = n - 1;
  if (det) {
    if (S.editing) onEdit(s, sel, det);
    else { sel = (uint8_t)(((int)sel + det % n + n) % n); S.confirmUntil = 0; }
  }
  if (b == BtnEv::Short) onPress(s, sel, now);
}

static void micTestTick(int64_t now, BtnEv b) {
  static int64_t lastUpd = 0;
  int64_t t;
  while (micPopShot(&t)) S.micHits++;
  if (now - lastUpd > 50000) {
    lastUpd = now;
    uint16_t p = micTakePeak();
    uint16_t decayed = S.micLevel * 7 / 10;
    S.micLevel = p > decayed ? p : decayed;
  }
  if (b == BtnEv::Short) S.micHits = 0;
}

// ---------------------------------------------------------------------------
// Settings from the web page
// ---------------------------------------------------------------------------
void appRequestSettings(const Settings& s) { xQueueOverwrite(settingsQ, &s); }

static void applyWebSettings() {
  static Settings pending;
  static bool has = false;
  if (xQueueReceive(settingsQ, &pending, 0) == pdTRUE) has = true;
  if (!has || appIsBusy(S) || S.editing) return;
  has = false;
  bool wifiChanged = pending.wifiMode != G.wifiMode;
  bool sensChanged = pending.stSens != G.stSens;
  G = pending;
  settingsSave();
  if (sensChanged) micApplyGain(G.stSens);
  applyOutputs();
  if (wifiChanged) wifiSetMode(G.wifiMode);
}

// ---------------------------------------------------------------------------
// Engine task
// ---------------------------------------------------------------------------
static void tick() {
  static bool    longFromMain = false;
  static int64_t lastActivity = 0;
  int64_t now = esp_timer_get_time();
  if (S.powerOff) return;
  int32_t det = inputTakeDetents();
  BtnEv   b   = inputPollButton((uint32_t)(now / 1000));

  applyWebSettings();
  if (S.discVer != discVersion() && S.scr != Scr::DiscRun && S.scr != Scr::DiscSettings) loadDisc(S.discIdx);

  bool busy = appIsBusy(S) || wifiGetStatus().mode == WifiMode::Portal || wifiOtaActive();
  if (det || b != BtnEv::None || busy || lastActivity == 0) lastActivity = now;
  if (G.autoOffMin && now - lastActivity > G.autoOffMin * 60 * SEC) { S.powerOff = true; return; }

  if (b == BtnEv::VeryLong) { if (longFromMain) S.powerOff = true; return; }
  if (b == BtnEv::Long) {
    longFromMain = (S.scr == Scr::Main);
    if (S.scr == Scr::DiscRun && S.sp == SpPhase::Fire) audioPlay(Snd::Stop);
    if (S.scr == Scr::IpRun && S.ip == IpPhase::Fire) audioPlay(Snd::StopShort);
    if (S.scr == Scr::StRun && S.st == StPhase::Review && !S.stSaved && !S.stFromHistory) stSave(0);
    if (S.scr != Scr::Main) leave();
    b = BtnEv::None;
  }

  switch (S.scr) {
    case Scr::DiscRun:   spTick(now, det, b); break;
    case Scr::StRun:     stTick(now, det, b); break;
    case Scr::IpRun:     ipTick(now, det, b); break;
    case Scr::StMicTest: micTestTick(now, b); break;
    case Scr::StStats:
      if (det) S.statsDrill = (uint8_t)(((int)S.statsDrill + det % (NUM_DRILLS + 1) + NUM_DRILLS + 1) % (NUM_DRILLS + 1));
      if (b == BtnEv::Short) leave();
      break;
    default:             listTick(now, det, b); break;
  }
  if (S.confirmUntil && now > S.confirmUntil) S.confirmUntil = 0;
  S.set = G;
}

static void engineTask(void*) {
  TickType_t last = xTaskGetTickCount();
  for (;;) {
    tick();
    portENTER_CRITICAL(&mux);
    published = S;
    portEXIT_CRITICAL(&mux);
    vTaskDelayUntil(&last, 1);
  }
}

AppState appSnapshot() {
  portENTER_CRITICAL(&mux);
  AppState a = published;
  portEXIT_CRITICAL(&mux);
  return a;
}

void appBegin() {
  settingsQ = xQueueCreate(1, sizeof(Settings));
  S = AppState{};
  S.scr = Scr::Main;
  loadDisc(0);
  applyOutputs();
  S.set = G;
  published = S;
  xTaskCreatePinnedToCore(engineTask, "engine", 8192, nullptr, 5, nullptr, 1);
}
