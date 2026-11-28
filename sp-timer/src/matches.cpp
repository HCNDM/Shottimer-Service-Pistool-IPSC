#include "matches.h"
#include <LittleFS.h>
#include <time.h>

static const char* PATH = "/match.bin";
static MatchRec recs[MATCH_MAX];
static int order[MATCH_MAX];
static int count = 0;
static uint32_t nextSeq = 1;
static SemaphoreHandle_t mtx;

static void rebuild() {
  count = 0;
  for (int s = 0; s < MATCH_MAX; s++) if (recs[s].seq) order[count++] = s;
  for (int a = 1; a < count; a++) {
    int v = order[a], b = a - 1;
    while (b >= 0 && recs[order[b]].seq < recs[v].seq) { order[b + 1] = order[b]; b--; }
    order[b + 1] = v;
  }
  if (count && recs[order[0]].seq >= nextSeq) nextSeq = recs[order[0]].seq + 1;
}

static void saveAll() {
  File w = LittleFS.open(PATH, "w");
  if (w) { w.write((uint8_t*)recs, sizeof(recs)); w.close(); }
}

void matchBegin() {
  mtx = xSemaphoreCreateMutex();
  File f = LittleFS.open(PATH, "r");
  if (f && f.size() == sizeof(recs)) f.read((uint8_t*)recs, sizeof(recs));
  else { memset(recs, 0, sizeof(recs)); if (f) f.close(); f = File(); saveAll(); }
  if (f) f.close();
  rebuild();
}

int matchCount() { return count; }

bool matchGet(int i, MatchRec& out) {
  xSemaphoreTake(mtx, portMAX_DELAY);
  bool ok = i >= 0 && i < count;
  if (ok) out = recs[order[i]];
  xSemaphoreGive(mtx);
  return ok;
}

void matchAdd(const char* name, uint8_t n, const uint16_t* scores) {
  MatchRec r = {};
  time_t now = time(nullptr);
  r.epoch = now > 1700000000 ? (uint32_t)now : 0;
  strncpy(r.name, name, sizeof(r.name) - 1);
  r.n = n > 8 ? 8 : n;
  for (int i = 0; i < r.n; i++) { r.score[i] = scores[i]; r.total += scores[i]; }
  xSemaphoreTake(mtx, portMAX_DELAY);
  r.seq = nextSeq++;
  recs[r.seq % MATCH_MAX] = r;
  rebuild(); saveAll();
  xSemaphoreGive(mtx);
}

bool matchDelete(uint32_t seq) {
  bool ok = false;
  xSemaphoreTake(mtx, portMAX_DELAY);
  for (int s = 0; s < MATCH_MAX; s++) if (seq && recs[s].seq == seq) { memset(&recs[s], 0, sizeof(MatchRec)); ok = true; }
  if (ok) { rebuild(); saveAll(); }
  xSemaphoreGive(mtx);
  return ok;
}

void matchClear() {
  xSemaphoreTake(mtx, portMAX_DELAY);
  memset(recs, 0, sizeof(recs)); rebuild(); saveAll();
  xSemaphoreGive(mtx);
}
