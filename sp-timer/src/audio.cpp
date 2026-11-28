#include "audio.h"
#include "config.h"
#include <driver/i2s.h>
#include <esp_timer.h>
#include <math.h>

// Tones are synthesised on the fly and streamed continuously (silence when idle),
// so output latency is constant. OUT_LAT_US = time from synthesis to sound.

#define SAMPLE_RATE 22050
#define CHUNK       64
#define DMA_BUFS    4
#define RAMP        (SAMPLE_RATE * 4 / 1000)
#define OUT_LAT_US  ((int64_t)DMA_BUFS * CHUNK * 1000000LL / SAMPLE_RATE)

struct Seg { uint16_t hz; uint16_t ms; };
struct Seq { const Seg* segs; uint8_t count; bool signal; };  // signal: drives buzzer + onset

static const Seg SEG_LOAD[]      = {{700, 120}, {0, 90}, {700, 120}};
static const Seg SEG_ATTENTION[] = {{440, 450}};
static const Seg SEG_START[]     = {{2800, 220}};
static const Seg SEG_STOP[]      = {{1600, 900}};
static const Seg SEG_NOTREADY[]  = {{500, 100}, {0, 70}, {500, 100}, {0, 70}, {500, 100}};
static const Seg SEG_CLICK[]     = {{2800, 25}};
static const Seg SEG_TEST[]      = {{2800, 220}, {0, 1000}, {1600, 900}};
static const Seg SEG_PAR[]       = {{2800, 220}};
static const Seg SEG_STOPSHORT[] = {{1600, 300}};

#define SEQ(a, sig) {a, (uint8_t)(sizeof(a) / sizeof(a[0])), sig}
static const Seq SEQS[] = {
  SEQ(SEG_LOAD, false), SEQ(SEG_ATTENTION, false), SEQ(SEG_START, true), SEQ(SEG_STOP, true),
  SEQ(SEG_NOTREADY, false), SEQ(SEG_CLICK, false), SEQ(SEG_TEST, true), SEQ(SEG_PAR, true), SEQ(SEG_STOPSHORT, true)
};

static QueueHandle_t  q;
static volatile float gain = 0.7f;
static volatile int64_t lastOnset = 0, muteUntil = 0;

// ---- external buzzer, switched exactly when the speaker sound starts/stops
static volatile int buzPin = -1;
static esp_timer_handle_t tOn, tOff;
static void buzOnCb(void*)  { if (buzPin >= 0) digitalWrite(buzPin, HIGH); }
static void buzOffCb(void*) { if (buzPin >= 0) digitalWrite(buzPin, LOW); }

void audioSetBuzzer(bool on, uint8_t pin) {
  if (buzPin >= 0) digitalWrite(buzPin, LOW);
  buzPin = on ? pin : -1;
  if (on) { pinMode(pin, OUTPUT); digitalWrite(pin, LOW); }
}

static void audioTask(void*) {
  static int16_t buf[CHUNK * 2];
  const Seq* seq = nullptr;
  uint8_t  segIdx = 0;
  uint32_t pos = 0, len = 0;
  float    phase = 0, inc = 0;

  auto startSeg = [&](int sampleInChunk) {
    const Seg& s = seq->segs[segIdx];
    len = (uint32_t)s.ms * SAMPLE_RATE / 1000;
    pos = 0; phase = 0;
    inc = 2.0f * PI * s.hz / SAMPLE_RATE;
    if (s.hz) {
      int64_t heard = esp_timer_get_time() + OUT_LAT_US + (int64_t)sampleInChunk * 1000000LL / SAMPLE_RATE;
      if (seq->signal && segIdx == 0) lastOnset = heard;
      int64_t mu = heard + (int64_t)s.ms * 1000 + MUTE_GUARD_MS * 1000LL;
      if (mu > muteUntil) muteUntil = mu;
      if (seq->signal && buzPin >= 0) {
        int64_t d = heard - esp_timer_get_time();
        if (d < 0) d = 0;
        esp_timer_stop(tOn); esp_timer_stop(tOff);
        esp_timer_start_once(tOn, d);
        esp_timer_start_once(tOff, d + (int64_t)s.ms * 1000);
      }
    }
  };

  for (;;) {
    Snd cmd;
    bool fresh = false;
    if (xQueueReceive(q, &cmd, 0) == pdTRUE) { seq = &SEQS[(uint8_t)cmd]; segIdx = 0; fresh = true; }

    for (int i = 0; i < CHUNK; i++) {
      if (fresh) { startSeg(i); fresh = false; }
      int16_t v = 0;
      if (seq) {
        if (pos >= len) {
          if (++segIdx >= seq->count) seq = nullptr;
          else startSeg(i);
        }
        if (seq) {
          if (seq->segs[segIdx].hz) {
            float x = 3.0f * sinf(phase);
            if (x > 1.0f) x = 1.0f; else if (x < -1.0f) x = -1.0f;
            float env = 1.0f;
            if (pos < RAMP)            env = (float)pos / RAMP;
            else if (len - pos < RAMP) env = (float)(len - pos) / RAMP;
            v = (int16_t)(x * env * gain * 30000.0f);
            phase += inc;
            if (phase > 2.0f * PI) phase -= 2.0f * PI;
          }
          pos++;
        }
      }
      buf[2 * i] = buf[2 * i + 1] = v;
    }
    size_t written;
    i2s_write(I2S_NUM_0, buf, sizeof(buf), &written, portMAX_DELAY);
  }
}

void audioSetVolume(uint8_t v) { if (v > 10) v = 10; gain = powf(v / 10.0f, 1.5f); }
void audioPlay(Snd s)          { xQueueOverwrite(q, &s); }
int64_t audioLastOnsetUs()     { return lastOnset; }
int64_t audioMuteUntilUs()     { return muteUntil; }
int64_t audioLatencyUs()       { return OUT_LAT_US; }

void audioBegin() {
  i2s_config_t cfg = {
    .mode                 = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX),
    .sample_rate          = SAMPLE_RATE,
    .bits_per_sample      = I2S_BITS_PER_SAMPLE_16BIT,
    .channel_format       = I2S_CHANNEL_FMT_RIGHT_LEFT,
    .communication_format = I2S_COMM_FORMAT_STAND_I2S,
    .intr_alloc_flags     = 0,
    .dma_buf_count        = DMA_BUFS,
    .dma_buf_len          = CHUNK,
    .use_apll             = false,
    .tx_desc_auto_clear   = true,
  };
  i2s_driver_install(I2S_NUM_0, &cfg, 0, nullptr);
  i2s_pin_config_t pins = {
    .mck_io_num = I2S_PIN_NO_CHANGE, .bck_io_num = PIN_I2S_BCLK, .ws_io_num = PIN_I2S_WCLK,
    .data_out_num = PIN_I2S_DOUT, .data_in_num = I2S_PIN_NO_CHANGE,
  };
  i2s_set_pin(I2S_NUM_0, &pins);

  esp_timer_create_args_t a1 = {}; a1.callback = buzOnCb;  a1.name = "buzOn";
  esp_timer_create_args_t a2 = {}; a2.callback = buzOffCb; a2.name = "buzOff";
  esp_timer_create(&a1, &tOn);
  esp_timer_create(&a2, &tOff);

  q = xQueueCreate(1, sizeof(Snd));
  xTaskCreatePinnedToCore(audioTask, "audio", 4096, nullptr, 6, nullptr, 0);
}
