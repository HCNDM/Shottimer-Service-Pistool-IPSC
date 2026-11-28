#include "menus.h"
#include "history.h"
#include "matches.h"
#include "battery.h"
#include "wifi_mgr.h"
#include <time.h>

static const char* START_MODES[] = {"Direct", "Vast", "Willekeurig"};
static const char* WIFI_MODES[]  = {"Uit", "Thuisnetwerk", "Hotspot"};

const char* menuTitle(Scr s) {
  switch (s) {
    case Scr::Main:         return "HOOFDMENU";
    case Scr::Settings:     return "ALGEMENE INSTELLINGEN";
    case Scr::Wifi:         return "WIFI";
    case Scr::DiscList:     return "EIGEN DISCIPLINES";
    case Scr::DiscMenu:     return "DISCIPLINE";
    case Scr::DiscSettings: return "DISCIPLINE - INSTELLINGEN";
    case Scr::DiscResults:  return "UITSLAGEN";
    case Scr::StMenu:       return "SHOT TIMER";
    case Scr::StDrill:      return "DRILL KIEZEN";
    case Scr::StPar:        return "SHOT TIMER - EIGEN PAR";
    case Scr::StSettings:   return "SHOT TIMER - INSTELLINGEN";
    case Scr::StHistory:    return "HISTORIE";
    case Scr::IpMenu:       return "IPSC - EXAMEN DYNAMISCH";
    case Scr::IpSettings:   return "IPSC - INSTELLINGEN";
    default:                return "";
  }
}

int menuCount(const AppState& a, Scr s) {
  switch (s) {
    case Scr::Main:         return 5;
    case Scr::Settings:     return 14;
    case Scr::Wifi:         return 6;
    case Scr::DiscList:     return (discCount() > 1 ? discCount() - 1 : 1) + 1;
    case Scr::DiscMenu:     return a.disc.nSeries + 4;
    case Scr::DiscSettings: return 7;
    case Scr::DiscResults:  return matchCount() + 2;
    case Scr::StMenu:       return 8;
    case Scr::StDrill:      return NUM_DRILLS + 1;
    case Scr::StPar:        return 6;
    case Scr::StSettings:   return 13;
    case Scr::IpMenu:       return IP_STAGES + 4;
    case Scr::IpSettings:   return 6;
    case Scr::StHistory:    return histCount() + 2;
    default:                return 0;
  }
}

static void secs(char* v, uint32_t tenMs) { snprintf(v, 32, "%lu.%02lu s", tenMs / 100, tenMs % 100); }
static void dsecs(char* v, uint16_t ds) {
  if (ds % 10) snprintf(v, 32, "%u.%u s", ds / 10, ds % 10); else snprintf(v, 32, "%u s", ds / 10);
}
static bool confirming(const AppState& a, Scr s, int i) {
  return a.confirmUntil && a.confirmScr == s && a.confirmIdx == i;
}
static void dateStr(char* b, uint32_t epoch) {
  time_t t = epoch; struct tm tm; localtime_r(&t, &tm);
  snprintf(b, 16, "%02d-%02d %02d:%02d", tm.tm_mday, tm.tm_mon + 1, tm.tm_hour, tm.tm_min);
}

void menuText(const AppState& a, Scr s, int i, char* l, char* v) {
  const Settings& g = a.set;
  l[0] = v[0] = 0;
  #define L(x) strcpy(l, x)
  switch (s) {
    case Scr::Main: {
      static const char* m[] = {"Shot timer", "Service Pistol", "Eigen disciplines", "IPSC", "Instellingen"};
      L(m[i]); break;
    }
    case Scr::Settings:
      switch (i) {
        case 0:  L("Volume"); snprintf(v, 32, "%d", g.volume); break;
        case 1:  L("LED helderheid"); snprintf(v, 32, "%d", g.ledLevel); break;
        case 2:  L("Externe zoemer"); strcpy(v, g.buzzerOn ? "Aan" : "Uit"); break;
        case 3:  L("Zoemer pin (Grove)"); snprintf(v, 32, "IO%d", g.buzzerPin); break;
        case 4:  L("Test geluid"); strcpy(v, "druk"); break;
        case 5:  L("Gevoeligheid mic"); snprintf(v, 32, "%d", g.stSens); break;
        case 6:  L("Echofilter"); snprintf(v, 32, "%d ms", g.stEchoMs10 * 10); break;
        case 7:  L("Mic test"); strcpy(v, ">"); break;
        case 8:  L("Automatisch uit");
                 if (g.autoOffMin) snprintf(v, 32, "na %d min", g.autoOffMin); else strcpy(v, "nooit");
                 break;
        case 9:  L("WiFi"); snprintf(v, 32, "%s  >", WIFI_MODES[g.wifiMode % 3]); break;
        case 10: L("Batterij: kalibreer vol");
                 if (confirming(a, s, i)) strcpy(v, "zeker? druk nogmaals");
                 else snprintf(v, 32, "%d.%02d V", battMilliVolts() / 1000, (battMilliVolts() % 1000) / 10);
                 break;
        case 11: L("Uitschakelen"); strcpy(v, "druk"); break;
        case 12: L("Info"); strcpy(v, FW_VERSION); break;
        case 13: L("Terug"); break;
      }
      break;
    case Scr::Wifi: {
      WifiStatus w = wifiGetStatus();
      static const char* ms[] = {"Uit", "Verbinden...", "Verbonden", "Mislukt", "Setup actief", "Hotspot actief"};
      switch (i) {
        case 0: L("Modus"); strcpy(v, WIFI_MODES[g.wifiMode % 3]); break;
        case 1: L("Thuisnetwerk instellen"); strcpy(v, w.mode == WifiMode::Portal ? "stop" : "start"); break;
        case 2: L(ms[(int)w.mode]); strncpy(v, w.ssid, 31); v[31] = 0; break;
        case 3: L("Adres (browser)"); strcpy(v, w.ip[0] ? w.ip : "-"); break;
        case 4: if (w.mode == WifiMode::Hotspot) { L("Hotspot wachtwoord"); strcpy(v, HOTSPOT_PASS); }
                else { L("Of via naam"); strcpy(v, HOSTNAME ".local"); }
                break;
        case 5: L("Terug"); break;
      }
      break;
    }
    case Scr::DiscList: {                        // own disciplines = index 1.. (0 is Service Pistol)
      int n = discCount() - 1;
      Discipline d;
      if (n <= 0 && i == 0) { L("Nog geen eigen disciplines"); strcpy(v, "maak via web"); }
      else if (i < n && discGet(i + 1, d)) { L(d.name); snprintf(v, 32, "%d series", d.nSeries); }
      else L("Terug");
      break;
    }
    case Scr::DiscMenu: {
      int n = a.disc.nSeries;
      if (i == 0) { L("Volledige wedstrijd"); snprintf(v, 32, "%d series", n); }
      else if (i <= n) {
        const SeriesCfg& sc = a.disc.s[i - 1];
        snprintf(l, 32, "Serie %d   %s", i, sc.label);
        char t[16]; dsecs(t, sc.fireDs);
        if (sc.windows > 1) snprintf(v, 32, "%dx %s", sc.windows, t); else strcpy(v, t);
      }
      else if (i == n + 1) { L("Uitslagen"); snprintf(v, 32, "%d", matchCount()); }
      else if (i == n + 2) { L("Instellingen"); strcpy(v, ">"); }
      else L("Terug");
      break;
    }
    case Scr::DiscSettings:
      switch (i) {
        case 0: L("Laadtijd"); snprintf(v, 32, "%d s", a.disc.loadSec); break;
        case 1: L("Attentie"); snprintf(v, 32, "%d s", a.disc.attSec); break;
        case 2: L("Herstel tussen vensters"); snprintf(v, 32, "%d s", a.disc.recSec); break;
        case 3: L("Attentietoon"); strcpy(v, a.disc.attTone ? "Aan" : "Uit"); break;
        case 4: L("Score invoeren"); strcpy(v, a.disc.scoring ? "Aan" : "Uit"); break;
        case 5: if (a.discIdx == 0) { L("KNSA standaard herstellen");
                  strcpy(v, confirming(a, s, i) ? "zeker? druk nogmaals" : "druk"); }
                else { L("Series bewerken"); strcpy(v, "via web"); }
                break;
        case 6: L("Terug"); break;
      }
      break;
    case Scr::DiscResults: {
      int n = matchCount();
      MatchRec r;
      if (i < n && matchGet(i, r)) {
        if (r.epoch) { char d[16]; dateStr(d, r.epoch); snprintf(l, 32, "%s %s", d, r.name); }
        else snprintf(l, 32, "#%lu %s", (unsigned long)r.seq, r.name);
        snprintf(v, 32, "%u", r.total);
      } else if (i == n) { L("Alles wissen"); strcpy(v, confirming(a, s, i) ? "zeker? druk nogmaals" : ""); }
      else L("Terug");
      break;
    }
    case Scr::StMenu: {
      Drill d = appCurrentDrill(g);
      switch (i) {
        case 0: L("Start"); strcpy(v, d.name); break;
        case 1: L("Drill"); strcpy(v, d.name); break;
        case 2: L("Luistermodus"); strcpy(v, "geen startpiep"); break;
        case 3: L("Droogtraining"); snprintf(v, 32, "%d herhalingen", g.dryReps); break;
        case 4: L("Statistiek"); strcpy(v, ">"); break;
        case 5: L("Historie"); snprintf(v, 32, "%d", histCount()); break;
        case 6: L("Instellingen"); strcpy(v, ">"); break;
        case 7: L("Terug"); break;
      }
      break;
    }
    case Scr::StDrill:
      if (i < NUM_DRILLS) {
        Settings t = g; t.stDrill = i;
        Drill d = appCurrentDrill(t);
        L(DRILLS[i].name);
        if (d.nPar) secs(v, d.par[d.nPar - 1]); else strcpy(v, "geen par");
        if (i == g.stDrill) strcat(l, "  *");
      } else L("Terug");
      break;
    case Scr::StPar:
      if (i == 0)      { L("Aantal par-tijden"); snprintf(v, 32, "%d", g.parCount); }
      else if (i <= 4) { snprintf(l, 32, "Par %d", i); if (i <= g.parCount) secs(v, g.par[i - 1]); else strcpy(v, "-"); }
      else L("Terug");
      break;
    case Scr::StSettings:
      switch (i) {
        case 0:  L("Starttype"); strcpy(v, START_MODES[g.stStartMode % 3]); break;
        case 1:  L("Vertraging min"); snprintf(v, 32, "%d.%d s", g.stDelayMin / 10, g.stDelayMin % 10); break;
        case 2:  L("Vertraging max"); snprintf(v, 32, "%d.%d s", g.stDelayMax / 10, g.stDelayMax % 10); break;
        case 3:  L("Eigen par"); snprintf(v, 32, "%d par  >", g.parCount); break;
        case 4:  L("Herhalingen"); snprintf(v, 32, "%d", g.stReps); break;
        case 5:  L("Rust tussen sets"); snprintf(v, 32, "%d s", g.stRestSec); break;
        case 6:  L("Auto-stop (geen par)"); snprintf(v, 32, "%d s", g.stAutoStop); break;
        case 7:  L("Comstock score"); strcpy(v, g.stComstock ? "Aan" : "Uit"); break;
        case 8:  L("Droog: par min"); secs(v, g.dryParMin); break;
        case 9:  L("Droog: par max"); secs(v, g.dryParMax); break;
        case 10: L("Droog: herhalingen"); snprintf(v, 32, "%d", g.dryReps); break;
        case 11: L("Droog: rust"); snprintf(v, 32, "%d s", g.dryRestSec); break;
        case 12: L("Terug"); break;
      }
      break;
    case Scr::IpMenu:
      if (i == 0) { L("Volledig examen"); strcpy(v, "7 stages"); }
      else if (i <= IP_STAGES) {
        const IpscStage& st = IPSC[i - 1];
        char t[16]; dsecs(t, st.windowDs);
        snprintf(l, 32, "%s   %d schoten", st.name, st.shots);
        if (st.windows > 1) snprintf(v, 32, "%dx %s", st.windows, t); else strcpy(v, t);
      }
      else if (i == IP_STAGES + 1) { L("Uitslagen"); strcpy(v, ">"); }
      else if (i == IP_STAGES + 2) { L("Instellingen"); strcpy(v, ">"); }
      else L("Terug");
      break;
    case Scr::IpSettings:
      switch (i) {
        case 0: L("Startvertraging min"); snprintf(v, 32, "%d.%d s", g.ipDelayMin / 10, g.ipDelayMin % 10); break;
        case 1: L("Startvertraging max"); snprintf(v, 32, "%d.%d s", g.ipDelayMax / 10, g.ipDelayMax % 10); break;
        case 2: L("Pauze stage 2 en 6"); snprintf(v, 32, "%d s", g.ipPauseSec); break;
        case 3: L("Schoten opnemen (mic)"); strcpy(v, g.ipRecord ? "Aan" : "Uit"); break;
        case 4: L("Score invoeren"); strcpy(v, g.ipScoring ? "Aan" : "Uit"); break;
        case 5: L("Terug"); break;
      }
      break;
    case Scr::StHistory: {
      int n = histCount();
      HistRec r;
      if (i < n && histGet(i, r)) {
        if (r.epoch) { char d[16]; dateStr(d, r.epoch); snprintf(l, 32, "%s %s", d, r.name); }
        else snprintf(l, 32, "#%lu %s", (unsigned long)r.seq, r.name);
        if (r.n) secs(v, r.t[r.n - 1] / 10); else strcpy(v, "0 schoten");
      } else if (i == n) { L("Alles wissen"); strcpy(v, confirming(a, s, i) ? "zeker? druk nogmaals" : ""); }
      else L("Terug");
      break;
    }
    default: break;
  }
  #undef L
}
