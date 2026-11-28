#include "disciplines.h"
#include "settings.h"
#include <LittleFS.h>

static const char* PATH = "/disc.bin";
static const uint32_t MAGIC = 0x44495331;   // "DIS1"
static Discipline list[MAX_DISC];
static int count = 0;
static volatile uint32_t ver = 1;
static SemaphoreHandle_t mtx;

static void setS(SeriesCfg& s, const char* l, const char* info, uint8_t w, uint16_t ds) {
  memset(&s, 0, sizeof(s));
  strncpy(s.label, l, sizeof(s.label) - 1);
  strncpy(s.info, info, sizeof(s.info) - 1);
  s.windows = w; s.fireDs = ds;
}

void discDefaultServicePistol(Discipline& d) {   // KNSA SWR deel VI art. 6.11
  memset(&d, 0, sizeof(d));
  strcpy(d.name, "Service Pistol");
  d.loadSec = G.spLoadSec; d.attSec = G.spAttSec; d.recSec = G.spRecoverSec;
  d.attTone = G.spAttTone; d.scoring = 0; d.nSeries = 4;
  setS(d.s[0], "25 m", "Linker schijf - 6 schoten", 1, 150);
  setS(d.s[1], "20 m", "Links + rechts - 3+3", 1, 100);
  setS(d.s[2], "15 m", "Rechter schijf - 2 schoten", 3, 30);
  setS(d.s[3], "10 m", "Links + rechts - 3+3", 1, 60);
}

static void save() {
  File f = LittleFS.open(PATH, "w");
  if (!f) return;
  uint32_t m = MAGIC; int32_t c = count;
  f.write((uint8_t*)&m, 4); f.write((uint8_t*)&c, 4);
  f.write((uint8_t*)list, sizeof(Discipline) * count);
  f.close();
}

void discBegin() {
  mtx = xSemaphoreCreateMutex();
  File f = LittleFS.open(PATH, "r");
  bool ok = false;
  if (f) {
    uint32_t m = 0; int32_t c = 0;
    if (f.read((uint8_t*)&m, 4) == 4 && m == MAGIC && f.read((uint8_t*)&c, 4) == 4 &&
        c >= 1 && c <= MAX_DISC && f.read((uint8_t*)list, sizeof(Discipline) * c) == sizeof(Discipline) * c) {
      count = c; ok = true;
    }
    f.close();
  }
  if (!ok) { discDefaultServicePistol(list[0]); count = 1; save(); }
}

int discCount() { return count; }
uint32_t discVersion() { return ver; }

static void sanitize(Discipline& d) {
  d.name[sizeof(d.name) - 1] = 0;
  if (d.nSeries < 1) d.nSeries = 1;
  if (d.nSeries > MAX_SERIES) d.nSeries = MAX_SERIES;
  if (d.loadSec > 250) d.loadSec = 250;
  if (d.attSec < 1) d.attSec = 1;
  if (d.recSec < 1) d.recSec = 1;
  for (int i = 0; i < MAX_SERIES; i++) {
    SeriesCfg& s = d.s[i];
    s.label[sizeof(s.label) - 1] = 0; s.info[sizeof(s.info) - 1] = 0;
    if (s.windows < 1) s.windows = 1;
    if (s.windows > 10) s.windows = 10;
    if (s.fireDs < 5) s.fireDs = 5;
  }
}

bool discGet(int i, Discipline& out) {
  xSemaphoreTake(mtx, portMAX_DELAY);
  bool ok = i >= 0 && i < count;
  if (ok) out = list[i];
  xSemaphoreGive(mtx);
  return ok;
}

bool discSet(int i, const Discipline& d) {
  xSemaphoreTake(mtx, portMAX_DELAY);
  bool ok = i >= 0 && i <= count && i < MAX_DISC;
  if (ok) {
    list[i] = d; sanitize(list[i]);
    if (i == count) count++;
    save(); ver++;
  }
  xSemaphoreGive(mtx);
  return ok;
}

bool discDelete(int i) {
  xSemaphoreTake(mtx, portMAX_DELAY);
  bool ok = i >= 1 && i < count;
  if (ok) {
    for (int k = i; k < count - 1; k++) list[k] = list[k + 1];
    count--; save(); ver++;
  }
  xSemaphoreGive(mtx);
  return ok;
}
