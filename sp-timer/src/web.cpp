#include "web.h"
#include "webpage.h"
#include "app.h"
#include "history.h"
#include "matches.h"
#include "disciplines.h"
#include "battery.h"
#include "wifi_mgr.h"
#include <WebServer.h>
#include <Update.h>
#include <esp_timer.h>
#include <stddef.h>

static WebServer* srv = nullptr;
extern void wifiMarkOta(bool on);

// ---------------------------------------------------------------------------
static String jstr(const char* s) {
  String o = "\"";
  for (; *s; s++) {
    char c = *s;
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if ((uint8_t)c < 0x20) o += ' ';
    else o += c;
  }
  return o + "\"";
}
static String csvq(const char* s) { String o = "\""; for (; *s; s++) { if (*s == '"') o += '"'; o += *s; } return o + "\""; }
static String dateIso(uint32_t e) {
  if (!e) return "";
  time_t t = e; struct tm tm; localtime_r(&t, &tm);
  char b[24]; strftime(b, sizeof(b), "%Y-%m-%d %H:%M", &tm); return b;
}
static void beginChunks(const char* type) {
  srv->setContentLength(CONTENT_LENGTH_UNKNOWN);
  srv->send(200, type, "");
}

// ---------------------------------------------------------------------------
// Settings field table (raw units in the struct, display = raw / scale)
// ---------------------------------------------------------------------------
enum FT : uint8_t { F_U8, F_U16, F_BOOL };
struct Field { const char* k; const char* l; const char* g; FT t; uint16_t off; float scale; int16_t mn, mx; const char* o; };
#define OFF(x) (uint16_t)offsetof(Settings, x)
static const Field FIELDS[] = {
  {"volume", "Volume", "Algemeen", F_U8, OFF(volume), 1, 0, 10, nullptr},
  {"led", "LED helderheid", "Algemeen", F_U8, OFF(ledLevel), 1, 1, 10, nullptr},
  {"buz", "Externe zoemer", "Algemeen", F_BOOL, OFF(buzzerOn), 1, 0, 1, "Uit|Aan"},
  {"buzpin", "Zoemer pin", "Algemeen", F_U8, OFF(buzzerPin), 1, 8, 18, "8:IO8|18:IO18"},
  {"autooff", "Automatisch uit", "Algemeen", F_U8, OFF(autoOffMin), 1, 0, 60, "0:nooit|5:5 min|10:10 min|15:15 min|30:30 min|60:60 min"},
  {"wifi", "WiFi", "Algemeen", F_U8, OFF(wifiMode), 1, 0, 2, "Uit|Thuisnetwerk|Hotspot"},
  {"sens", "Gevoeligheid mic", "Algemeen", F_U8, OFF(stSens), 1, 1, 10, nullptr},
  {"echo", "Echofilter (ms)", "Algemeen", F_U8, OFF(stEchoMs10), 0.1f, 2, 50, nullptr},
  {"start", "Starttype", "Shot timer", F_U8, OFF(stStartMode), 1, 0, 2, "Direct|Vast|Willekeurig"},
  {"dmin", "Vertraging min (s)", "Shot timer", F_U8, OFF(stDelayMin), 10, 0, 100, nullptr},
  {"dmax", "Vertraging max (s)", "Shot timer", F_U8, OFF(stDelayMax), 10, 0, 100, nullptr},
  {"npar", "Eigen par: aantal", "Shot timer", F_U8, OFF(parCount), 1, 1, 4, nullptr},
  {"par1", "Par 1 (s)", "Shot timer", F_U16, (uint16_t)(OFF(par) + 0), 100, 10, 9999, nullptr},
  {"par2", "Par 2 (s)", "Shot timer", F_U16, (uint16_t)(OFF(par) + 2), 100, 10, 9999, nullptr},
  {"par3", "Par 3 (s)", "Shot timer", F_U16, (uint16_t)(OFF(par) + 4), 100, 10, 9999, nullptr},
  {"par4", "Par 4 (s)", "Shot timer", F_U16, (uint16_t)(OFF(par) + 6), 100, 10, 9999, nullptr},
  {"reps", "Herhalingen", "Shot timer", F_U8, OFF(stReps), 1, 1, 20, nullptr},
  {"rest", "Rust tussen sets (s)", "Shot timer", F_U8, OFF(stRestSec), 1, 3, 60, nullptr},
  {"autostop", "Auto-stop (s)", "Shot timer", F_U8, OFF(stAutoStop), 1, 1, 15, nullptr},
  {"comstock", "Comstock score", "Shot timer", F_BOOL, OFF(stComstock), 1, 0, 1, "Uit|Aan"},

  {"drymin", "Par min (s)", "Droogtraining", F_U16, OFF(dryParMin), 100, 20, 3000, nullptr},
  {"drymax", "Par max (s)", "Droogtraining", F_U16, OFF(dryParMax), 100, 20, 3000, nullptr},
  {"dryreps", "Herhalingen", "Droogtraining", F_U8, OFF(dryReps), 1, 1, 50, nullptr},
  {"dryrest", "Rust (s)", "Droogtraining", F_U8, OFF(dryRestSec), 1, 1, 60, nullptr},
  {"ipdmin", "Startvertraging min (s)", "IPSC examen", F_U8, OFF(ipDelayMin), 10, 0, 100, nullptr},
  {"ipdmax", "Startvertraging max (s)", "IPSC examen", F_U8, OFF(ipDelayMax), 10, 0, 100, nullptr},
  {"ippause", "Pauze stage 2 en 6 (s)", "IPSC examen", F_U8, OFF(ipPauseSec), 1, 1, 30, nullptr},
  {"iprec", "Schoten opnemen (mic)", "IPSC examen", F_BOOL, OFF(ipRecord), 1, 0, 1, "Uit|Aan"},
  {"ipscore", "Score invoeren", "IPSC examen", F_BOOL, OFF(ipScoring), 1, 0, 1, "Uit|Aan"},
};

static int getRaw(const Settings& s, const Field& f) {
  const uint8_t* p = (const uint8_t*)&s + f.off;
  if (f.t == F_U16) { uint16_t v; memcpy(&v, p, 2); return v; }
  return *p;
}
static void setRaw(Settings& s, const Field& f, int v) {
  if (v < f.mn) v = f.mn;
  if (v > f.mx) v = f.mx;
  uint8_t* p = (uint8_t*)&s + f.off;
  if (f.t == F_U16) { uint16_t x = v; memcpy(p, &x, 2); } else *p = (uint8_t)v;
}
static String num(float v) { char b[16]; snprintf(b, sizeof(b), "%g", v); return b; }

static void apiSettingsGet() {
  AppState a = appSnapshot();
  String o = "[";
  for (size_t i = 0; i < sizeof(FIELDS) / sizeof(FIELDS[0]); i++) {
    const Field& f = FIELDS[i];
    if (i) o += ',';
    o += "{\"k\":\"" + String(f.k) + "\",\"l\":" + jstr(f.l) + ",\"g\":" + jstr(f.g);
    if (f.o) o += ",\"v\":" + String(getRaw(a.set, f)) + ",\"o\":" + jstr(f.o);
    else o += ",\"v\":" + num(getRaw(a.set, f) / f.scale) + ",\"min\":" + num(f.mn / f.scale) +
              ",\"max\":" + num(f.mx / f.scale) + ",\"st\":" + num(1.0f / f.scale);
    o += "}";
  }
  srv->send(200, "application/json", o + "]");
}

static void apiSettingsPost() {
  Settings s = appSnapshot().set;
  for (const Field& f : FIELDS) {
    if (!srv->hasArg(f.k)) continue;
    float v = srv->arg(f.k).toFloat();
    setRaw(s, f, f.o ? (int)v : (int)lroundf(v * f.scale));
  }
  if (s.stDelayMax < s.stDelayMin) s.stDelayMax = s.stDelayMin;
  if (s.dryParMax < s.dryParMin) s.dryParMax = s.dryParMin;
  if (s.ipDelayMax < s.ipDelayMin) s.ipDelayMax = s.ipDelayMin;
  appRequestSettings(s);
  srv->send(200, "text/plain", "ok");
}

// ---------------------------------------------------------------------------
// Live state for the big screen
// ---------------------------------------------------------------------------
static void apiLive() {
  AppState a = appSnapshot();
  int64_t now = esp_timer_get_time();
  String o = "{";
  auto add = [&](const char* k, const String& v) { if (o.length() > 1) o += ','; o += '"'; o += k; o += "\":"; o += v; };
  char b[48];
  if (a.scr == Scr::DiscRun) {
    const SeriesCfg& sd = a.disc.s[a.spSeries];
    int64_t remain = a.phaseStartUs + a.phaseDurUs - now; if (remain < 0) remain = 0;
    const char* label = ""; const char* bg = "#8c0000"; const char* big = "";
    bool count = false, tenths = false;
    switch (a.sp) {
      case SpPhase::Load:      label = "WAPENS LADEN"; bg = "#6e3c00"; count = true; break;
      case SpPhase::Attention: label = "ATTENTIE"; big = "VAARDIG"; break;
      case SpPhase::NotReady:  label = "NIET GEREED"; bg = "#6e3c00"; count = true; break;
      case SpPhase::Fire:      label = "VUUR"; bg = "#007820"; count = tenths = true; break;
      case SpPhase::Recover:   label = "VAARDIGHOUDING"; count = tenths = true; break;
      case SpPhase::SeriesDone: label = "STOP"; bg = "#19234a"; big = "ONTLADEN"; break;
      case SpPhase::Score:     label = "SCORE"; bg = "#19234a"; break;
      case SpPhase::MatchDone: label = "WEDSTRIJD KLAAR"; bg = "#19234a"; break;
      case SpPhase::Aborted:   label = "GESTOPT"; big = "AFGEBROKEN"; break;
    }
    if (a.sp == SpPhase::MatchDone) {
      uint16_t t = 0; for (int i = 0; i < a.mN; i++) t += a.spScores[i];
      snprintf(b, sizeof(b), "%u", t); add("big", jstr(t ? b : "KLAAR"));
      add("top", jstr(a.mName));
    } else {
      snprintf(b, sizeof(b), "%s - serie %d/%d  %s", a.disc.name, a.spSeries + 1, a.disc.nSeries, sd.label);
      add("top", jstr(b));
      if (a.sp == SpPhase::Score) { snprintf(b, sizeof(b), "%u", a.spScoreEdit); add("big", jstr(b)); }
      else add("big", jstr(big));
      if (count) { add("remain", String((long)(remain / 1000))); add("tenths", tenths ? "true" : "false"); }
      if (sd.windows > 1 && (a.sp == SpPhase::Fire || a.sp == SpPhase::Recover)) {
        snprintf(b, sizeof(b), "%s  (%d/%d)", sd.info, a.spWindow + 1, sd.windows); add("info", jstr(b));
      } else add("info", jstr(sd.info));
    }
    add("label", jstr(label)); add("bg", jstr(bg));
  } else if (a.scr == Scr::StRun) {
    add("top", jstr(a.stName));
    const char* bg = "#111";
    switch (a.st) {
      case StPhase::Standby: add("label", jstr("STAND BY")); add("big", jstr("")); bg = "#8c0000"; break;
      case StPhase::Run:
        if (a.stMode == ST_LISTEN && !a.beepAt) { add("label", jstr("LUISTEREN")); add("big", jstr("")); }
        else { add("label", jstr("")); add("elapsed", String(a.beepAt && now > a.beepAt ? (long)((now - a.beepAt) / 1000) : 0)); }
        bg = a.stMode == ST_LISTEN ? "#003278" : "#007820"; break;
      case StPhase::Rest: add("label", jstr("RUST")); add("remain", String((long)((a.phaseStartUs + a.phaseDurUs - now) / 1000))); bg = "#6e3c00"; break;
      default: {
        uint32_t tot = a.cur.n ? a.cur.t[a.cur.n - 1] : 0;
        snprintf(b, sizeof(b), "%lu.%02lu", (unsigned long)(tot / 1000), (unsigned long)(tot % 1000 / 10));
        add("label", jstr(a.st == StPhase::Score ? "SCORE" : "RESULTAAT")); add("big", jstr(b));
        bg = "#19234a";
      }
    }
    if (a.cur.n && a.stMode != ST_DRY) {
      uint32_t sp = a.cur.n > 1 ? a.cur.t[a.cur.n - 1] - a.cur.t[a.cur.n - 2] : a.cur.t[0];
      snprintf(b, sizeof(b), "%d schoten   split %lu.%02lu", a.cur.n, (unsigned long)(sp / 1000), (unsigned long)(sp % 1000 / 10));
      add("info", jstr(b));
    }
    add("bg", jstr(bg));
  } else if (a.scr == Scr::IpRun) {
    const IpscStage& st = IPSC[a.ipStage];
    snprintf(b, sizeof(b), "IPSC %s%s", st.name, a.ipFull ? " - examen" : ""); add("top", jstr(b));
    int64_t winUs = st.windowDs * 100000LL;
    const char* bg = "#8c0000";
    switch (a.ip) {
      case IpPhase::Standby: add("label", jstr("STAND BY")); add("big", jstr("")); break;
      case IpPhase::Fire: {
        int64_t end = a.ipWinStart ? a.ipWinStart + winUs : now + winUs;
        add("label", jstr("VUUR")); add("remain", String((long)((end - now) / 1000))); add("tenths", "true");
        bg = "#007820"; break;
      }
      case IpPhase::Pause:
        if (a.ipWindow + 1 < st.windows) {
          add("label", jstr("PAUZE")); add("remain", String((long)((a.phaseStartUs + a.phaseDurUs - now) / 1000))); bg = "#6e3c00";
        } else { add("label", jstr("STOP")); add("big", jstr("")); }
        break;
      case IpPhase::ExamDone: add("label", jstr("EXAMEN KLAAR")); add("big", jstr("")); bg = "#19234a"; break;
      default: {
        uint8_t late = 0;
        for (int k = 0; k < a.ipN; k++) if (a.ipT[k] > st.windowDs * 100) late++;
        snprintf(b, sizeof(b), "%d/%d", a.ipN, st.shots);
        add("label", jstr(late ? "TE LAAT" : "RESULTAAT")); add("big", jstr(b)); bg = "#19234a";
      }
    }
    if (st.windows > 1 && (a.ip == IpPhase::Fire || a.ip == IpPhase::Pause)) {
      snprintf(b, sizeof(b), "%s  (%d/%d)", st.desc, a.ipWindow + 1, st.windows); add("info", jstr(b));
    } else add("info", jstr(st.desc));
    add("bg", jstr(bg));
  } else {
    add("top", jstr("Shot timer")); add("label", jstr("")); add("big", jstr("--")); add("info", jstr("Geen timer actief")); add("bg", jstr("#111"));
  }
  srv->send(200, "application/json", o + "}");
}

// ---------------------------------------------------------------------------
// History / matches
// ---------------------------------------------------------------------------
static void apiHistory() {
  beginChunks("application/json");
  srv->sendContent("[");
  HistRec r;
  for (int i = 0; i < histCount(); i++) {
    if (!histGet(i, r)) continue;
    String o = i ? "," : "";
    o += "{\"seq\":" + String(r.seq) + ",\"epoch\":" + String(r.epoch) + ",\"name\":" + jstr(r.name) +
         ",\"flags\":" + String(r.flags) + ",\"points\":" + String(r.points) + ",\"t\":[";
    for (int k = 0; k < r.n; k++) { if (k) o += ','; o += String(r.t[k]); }
    srv->sendContent(o + "]}");
  }
  srv->sendContent("]");
  srv->sendContent("");
}

static String dec2(double v) { char b[16]; snprintf(b, sizeof(b), "%.2f", v); for (char* p = b; *p; p++) if (*p == '.') *p = ','; return b; }

static void apiHistoryCsv() {                       // semicolons + decimal commas: opens directly in Dutch Excel
  srv->sendHeader("Content-Disposition", "attachment; filename=historie.csv");
  beginChunks("text/csv");
  srv->sendContent("datum;drill;schoten;eerste schot;totaal;punten;hit factor;splits\r\n");
  HistRec r;
  for (int i = 0; i < histCount(); i++) {
    if (!histGet(i, r)) continue;
    uint32_t tot = r.n ? r.t[r.n - 1] : 0;
    String o = dateIso(r.epoch) + ";" + csvq(r.name) + ";" + String(r.n) + ";";
    if (r.n && !(r.flags & 1)) o += dec2(r.t[0] / 1000.0);
    o += ";" + dec2(tot / 1000.0) + ";" + String(r.points) + ";";
    if (r.points && tot) o += dec2(r.points / (tot / 1000.0));
    o += ";";
    for (int k = 0; k < r.n; k++) { if (k) o += ' '; o += dec2((k ? r.t[k] - r.t[k - 1] : r.t[0]) / 1000.0); }
    srv->sendContent(o + "\r\n");
  }
  srv->sendContent("");
}

static void apiMatches() {
  String o = "[";
  MatchRec r;
  for (int i = 0; i < matchCount(); i++) {
    if (!matchGet(i, r)) continue;
    if (o.length() > 1) o += ',';
    o += "{\"seq\":" + String(r.seq) + ",\"epoch\":" + String(r.epoch) + ",\"name\":" + jstr(r.name) +
         ",\"total\":" + String(r.total) + ",\"s\":[";
    for (int k = 0; k < r.n; k++) { if (k) o += ','; o += String(r.score[k]); }
    o += "]}";
  }
  srv->send(200, "application/json", o + "]");
}

static void apiMatchesCsv() {
  srv->sendHeader("Content-Disposition", "attachment; filename=uitslagen.csv");
  String o = "datum;discipline;s1;s2;s3;s4;s5;s6;s7;s8;totaal\r\n";
  MatchRec r;
  for (int i = 0; i < matchCount(); i++) {
    if (!matchGet(i, r)) continue;
    o += dateIso(r.epoch) + ";" + csvq(r.name);
    for (int k = 0; k < 8; k++) { o += ";"; if (k < r.n) o += String(r.score[k]); }
    o += ";" + String(r.total) + "\r\n";
  }
  srv->send(200, "text/csv", o);
}

// ---------------------------------------------------------------------------
// Disciplines
// ---------------------------------------------------------------------------
static void apiDiscGet() {
  String o = "[";
  Discipline d;
  for (int i = 0; i < discCount(); i++) {
    if (!discGet(i, d)) continue;
    if (i) o += ',';
    o += "{\"name\":" + jstr(d.name) + ",\"load\":" + String(d.loadSec) + ",\"att\":" + String(d.attSec) +
         ",\"rec\":" + String(d.recSec) + ",\"tone\":" + String(d.attTone) + ",\"scoring\":" + String(d.scoring) + ",\"series\":[";
    for (int k = 0; k < d.nSeries; k++) {
      if (k) o += ',';
      o += "{\"label\":" + jstr(d.s[k].label) + ",\"info\":" + jstr(d.s[k].info) + ",\"windows\":" + String(d.s[k].windows) +
           ",\"fire\":" + num(d.s[k].fireDs / 10.0f) + "}";
    }
    o += "]}";
  }
  srv->send(200, "application/json", o + "]");
}

static void apiDiscPost() {
  int i = srv->arg("i").toInt();
  Discipline d;
  if (i < 0 || !discGet(i, d)) { memset(&d, 0, sizeof(d)); i = discCount(); }
  if (i >= MAX_DISC) { srv->send(400, "text/plain", "max 8 disciplines"); return; }
  String name = srv->arg("name"); name.trim();
  strncpy(d.name, name.length() ? name.c_str() : "Discipline", sizeof(d.name) - 1);
  d.loadSec = srv->arg("load").toInt(); d.attSec = srv->arg("att").toInt(); d.recSec = srv->arg("rec").toInt();
  d.attTone = srv->arg("tone").toInt() ? 1 : 0; d.scoring = srv->arg("scoring").toInt() ? 1 : 0;
  String all = srv->arg("series"); all.replace("\r", "");
  int n = 0, pos = 0;
  while (pos <= (int)all.length() && n < MAX_SERIES) {
    int nl = all.indexOf('\n', pos); if (nl < 0) nl = all.length();
    String line = all.substring(pos, nl); pos = nl + 1;
    line.trim(); if (!line.length()) continue;
    String p[4]; int k = 0, st = 0;
    for (; k < 4; k++) { int bar = line.indexOf('|', st); if (bar < 0) { p[k] = line.substring(st); k++; break; } p[k] = line.substring(st, bar); st = bar + 1; }
    for (auto& x : p) x.trim();
    SeriesCfg& s = d.s[n];
    memset(&s, 0, sizeof(s));
    strncpy(s.label, p[0].c_str(), sizeof(s.label) - 1);
    strncpy(s.info, p[1].c_str(), sizeof(s.info) - 1);
    s.windows = p[2].length() ? p[2].toInt() : 1;
    s.fireDs = (uint16_t)lroundf((p[3].length() ? p[3].toFloat() : 10) * 10);
    n++;
  }
  d.nSeries = n ? n : 1;
  discSet(i, d);
  srv->send(200, "text/plain", "ok");
}

// ---------------------------------------------------------------------------
static void apiInfo() {
  WifiStatus w = wifiGetStatus();
  String o = "{\"version\":\"" FW_VERSION "\",\"batt\":" + jstr(battText()) + ",\"mv\":" + String(battMilliVolts()) +
             ",\"ip\":" + jstr(w.ip) + ",\"heap\":" + String(ESP.getFreeHeap()) + "}";
  srv->send(200, "application/json", o);
}

static void onUpdateDone() {
  bool ok = !Update.hasError();
  srv->send(ok ? 200 : 500, "text/plain", ok ? "ok" : Update.errorString());
  wifiMarkOta(false);
  if (ok) { delay(800); ESP.restart(); }
}

static void onUpdateUpload() {
  HTTPUpload& up = srv->upload();
  if (up.status == UPLOAD_FILE_START) { wifiMarkOta(true); Update.begin(UPDATE_SIZE_UNKNOWN); }
  else if (up.status == UPLOAD_FILE_WRITE) Update.write(up.buf, up.currentSize);
  else if (up.status == UPLOAD_FILE_END) Update.end(true);
  else if (up.status == UPLOAD_FILE_ABORTED) { Update.abort(); wifiMarkOta(false); }
}

void webBegin() {
  if (srv) return;
  srv = new WebServer(80);
  srv->on("/", HTTP_GET, []() { srv->send_P(200, "text/html", WEB_PAGE); });
  srv->on("/api/info", HTTP_GET, apiInfo);
  srv->on("/api/live", HTTP_GET, apiLive);
  srv->on("/api/settings", HTTP_GET, apiSettingsGet);
  srv->on("/api/settings", HTTP_POST, apiSettingsPost);
  srv->on("/api/history", HTTP_GET, apiHistory);
  srv->on("/api/history.csv", HTTP_GET, apiHistoryCsv);
  srv->on("/api/history/delete", HTTP_POST, []() { histDelete(srv->arg("seq").toInt()); srv->send(200, "text/plain", "ok"); });
  srv->on("/api/history/clear", HTTP_POST, []() { histClear(); srv->send(200, "text/plain", "ok"); });
  srv->on("/api/matches", HTTP_GET, apiMatches);
  srv->on("/api/matches.csv", HTTP_GET, apiMatchesCsv);
  srv->on("/api/matches/delete", HTTP_POST, []() { matchDelete(srv->arg("seq").toInt()); srv->send(200, "text/plain", "ok"); });
  srv->on("/api/matches/clear", HTTP_POST, []() { matchClear(); srv->send(200, "text/plain", "ok"); });
  srv->on("/api/disc", HTTP_GET, apiDiscGet);
  srv->on("/api/disc", HTTP_POST, apiDiscPost);
  srv->on("/api/disc/delete", HTTP_POST, []() { discDelete(srv->arg("i").toInt()); srv->send(200, "text/plain", "ok"); });
  srv->on("/update", HTTP_POST, onUpdateDone, onUpdateUpload);
  srv->onNotFound([]() { srv->send(404, "text/plain", "niet gevonden"); });
  srv->begin();
}

void webEnd()    { if (srv) { srv->stop(); delete srv; srv = nullptr; } }
void webHandle() { if (srv) srv->handleClient(); }
