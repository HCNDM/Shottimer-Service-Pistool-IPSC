#include "history.h"
#include <LittleFS.h>
#include <time.h>

// Fixed-size slot file: slot = seq % HIST_MAX, so each save writes one record.
static const char* PATH = "/hist.bin";
static HistRec* recs = nullptr;
static int      order[HIST_MAX];
static int      count = 0;
static uint32_t nextSeq = 1;
static volatile uint32_t ver = 1;
static SemaphoreHandle_t mtx;

static void rebuildOrder() {
  count = 0;
  for (int s = 0; s < HIST_MAX; s++) if (recs[s].seq) order[count++] = s;
  for (int a = 1; a < count; a++) {
    int v = order[a], b = a - 1;
    while (b >= 0 && recs[order[b]].seq < recs[v].seq) { order[b + 1] = order[b]; b--; }
    order[b + 1] = v;
  }
  if (count && recs[order[0]].seq >= nextSeq) nextSeq = recs[order[0]].seq + 1;
  ver++;
}

static void writeSlot(int slot) {
  File f = LittleFS.open(PATH, "r+");
  if (f) { f.seek(slot * sizeof(HistRec)); f.write((uint8_t*)&recs[slot], sizeof(HistRec)); f.close(); }
}

void histBegin() {
  mtx = xSemaphoreCreateMutex();
  recs = (HistRec*)ps_calloc(HIST_MAX, sizeof(HistRec));
  if (!recs) recs = (HistRec*)calloc(HIST_MAX, sizeof(HistRec));
  File f = LittleFS.open(PATH, "r");
  if (f && f.size() == HIST_MAX * sizeof(HistRec)) {
    f.read((uint8_t*)recs, HIST_MAX * sizeof(HistRec));
    f.close();
  } else {
    if (f) f.close();
    File w = LittleFS.open(PATH, "w");
    if (w) { w.write((uint8_t*)recs, HIST_MAX * sizeof(HistRec)); w.close(); }
  }
  rebuildOrder();
}

int histCount() { return count; }
uint32_t histVersion() { return ver; }

bool histGet(int i, HistRec& out) {
  if (!recs) return false;
  xSemaphoreTake(mtx, portMAX_DELAY);
  bool ok = i >= 0 && i < count;
  if (ok) out = recs[order[i]];
  xSemaphoreGive(mtx);
  return ok;
}

void histAdd(const char* name, uint8_t n, const uint32_t* t, uint16_t points, uint8_t flags) {
  if (!recs) return;
  HistRec r = {};
  time_t now = time(nullptr);
  r.epoch = now > 1700000000 ? (uint32_t)now : 0;
  strncpy(r.name, name, sizeof(r.name) - 1);
  r.n = n > MAX_SHOTS ? MAX_SHOTS : n;
  r.flags = flags;
  r.points = points;
  memcpy(r.t, t, r.n * sizeof(uint32_t));

  xSemaphoreTake(mtx, portMAX_DELAY);
  r.seq = nextSeq++;
  int slot = r.seq % HIST_MAX;
  recs[slot] = r;
  rebuildOrder();
  writeSlot(slot);
  xSemaphoreGive(mtx);
}

bool histDelete(uint32_t seq) {
  if (!recs || !seq) return false;
  bool ok = false;
  xSemaphoreTake(mtx, portMAX_DELAY);
  for (int s = 0; s < HIST_MAX; s++) if (recs[s].seq == seq) {
    memset(&recs[s], 0, sizeof(HistRec)); writeSlot(s); ok = true; break;
  }
  if (ok) rebuildOrder();
  xSemaphoreGive(mtx);
  return ok;
}

void histClear() {
  if (!recs) return;
  xSemaphoreTake(mtx, portMAX_DELAY);
  memset(recs, 0, HIST_MAX * sizeof(HistRec));
  File w = LittleFS.open(PATH, "w");
  if (w) { w.write((uint8_t*)recs, HIST_MAX * sizeof(HistRec)); w.close(); }
  rebuildOrder();
  xSemaphoreGive(mtx);
}
