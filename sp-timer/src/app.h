#pragma once
#include "config.h"
#include "settings.h"
#include "disciplines.h"

enum class Scr : uint8_t {
  Main, Settings, Wifi,
  DiscList, DiscMenu, DiscSettings, DiscRun, DiscResults,
  StMenu, StDrill, StPar, StSettings, StMicTest, StHistory, StStats, StRun,
  IpMenu, IpSettings, IpRun,
  COUNT
};

enum class SpPhase : uint8_t { Load, Attention, NotReady, Fire, Recover, SeriesDone, Score, MatchDone, Aborted };
enum class StPhase : uint8_t { Standby, Run, Review, Score, Rest };
enum StMode : uint8_t { ST_NORMAL = 0, ST_LISTEN = 1, ST_DRY = 2 };
enum class IpPhase : uint8_t { Standby, Fire, Pause, Review, Score, ExamDone };

// Examen Dynamisch Pistool/Revolver
#define IP_STAGES 7
struct IpscStage {
  const char* name;
  const char* desc;
  const char* note;
  uint8_t  shots;
  uint8_t  windows;     // stage 2 = 6 x 1 shot, stage 6 = 4 x 2 shots
  uint16_t windowDs;    // max time per window, 0.1 s
};
extern const IpscStage IPSC[IP_STAGES];

struct ShotString {
  uint8_t  n;
  uint32_t t[MAX_SHOTS];   // ms from start beep (listen: from first shot)
};

struct AppState {
  Scr      scr;
  uint8_t  sel[(int)Scr::COUNT];
  bool     editing;
  int64_t  phaseStartUs, phaseDurUs;

  // confirm-by-pressing-twice for destructive items
  Scr      confirmScr;
  uint8_t  confirmIdx;
  int64_t  confirmUntil;

  // disciplines
  uint8_t    discIdx;
  uint32_t   discVer;
  Discipline disc;
  SpPhase    sp;
  bool       spMatch;
  uint8_t    spSeries, spWindow;
  uint16_t   spScores[MAX_SERIES];
  uint16_t   spScoreEdit;
  bool       spResultView;      // showing a saved match result
  char       mName[20];
  uint8_t    mN;

  // shot timer
  StPhase  st;
  uint8_t  stMode;
  uint8_t  stRep;
  bool     stSaved;
  bool     stFromHistory;
  uint8_t  stScroll;
  uint16_t stPoints;
  char     stName[14];
  int64_t  beepAt;
  int64_t  lastShotUs;
  uint8_t  parIdx;
  uint16_t dryPar;            // 10 ms units
  ShotString cur;
  uint8_t  statsDrill;        // 0..NUM_DRILLS (last = Luisteren)

  // IPSC examen
  IpPhase  ip;
  bool     ipFull;
  bool     ipStopped;
  uint8_t  ipStage, ipWindow;
  int64_t  ipWinStart;          // when the start beep of the current window was heard
  uint8_t  ipN;                 // shots recorded in this stage
  uint16_t ipT[MAX_SHOTS];      // ms from the start of its window
  uint8_t  ipW[MAX_SHOTS];      // window index
  uint8_t  ipScroll;
  uint8_t  ipShots[IP_STAGES], ipLate[IP_STAGES];
  uint16_t ipScores[IP_STAGES];
  uint16_t ipScoreEdit;
  Scr      resultsBack;         // where "Uitslagen" returns to

  // mic test
  uint16_t micLevel;
  uint16_t micHits;

  bool     powerOff;
  Settings set;
};

extern const Drill   DRILLS[];
extern const uint8_t NUM_DRILLS;

void     appBegin();
AppState appSnapshot();
Drill    appCurrentDrill(const Settings& s);
void     appRequestSettings(const Settings& s);   // from the web page; applied when idle
bool     appIsBusy(const AppState& a);            // a timer is running
