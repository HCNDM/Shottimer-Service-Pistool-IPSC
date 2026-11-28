#include "mic.h"
#include "config.h"
#include "audio.h"
#include "es7210.h"
#include <Wire.h>
#include <driver/i2s.h>
#include <esp_timer.h>

#define MIC_I2S     I2S_NUM_1
#define READ_FRAMES 64
#define MIC_CH      2           // TDM ch0 + ch1 (as in LilyGO's example)

static QueueHandle_t    shotQ;
static volatile bool    armed = false;
static volatile int64_t echoUs = 80000;
static volatile uint16_t peak = 0;

// sensitivity 1..10 -> ES7210 gain enum
static const es7210_gain_value_t GAIN_TAB[10] = {
  GAIN_0DB, GAIN_3DB, GAIN_6DB, GAIN_12DB, GAIN_18DB,
  GAIN_24DB, GAIN_27DB, GAIN_30DB, GAIN_34_5DB, GAIN_37_5DB };

static void setGainI2C(uint8_t sens) {
  if (sens < 1) sens = 1;
  if (sens > 10) sens = 10;
  es7210_adc_set_gain_all(GAIN_TAB[sens - 1]);
}

void micApplyGain(uint8_t sens) {
  // The Grove port shares these pins; the buzzer pin is re-set by the caller afterwards.
  Wire.begin(PIN_IIC_SDA, PIN_IIC_SCL);
  setGainI2C(sens);
  Wire.end();
}

void micArm(bool on)          { armed = on; }
void micSetEcho(uint16_t ms)  { echoUs = (int64_t)ms * 1000; }
bool micPopShot(int64_t* ts)  { return xQueueReceive(shotQ, ts, 0) == pdTRUE; }
uint16_t micTakePeak()        { uint16_t p = peak; peak = 0; return p; }

static void micTask(void*) {
  static int16_t buf[READ_FRAMES * MIC_CH];
  int64_t anchor = 0;           // time of frame 0
  int64_t frames = 0;           // frames since anchor
  int32_t dc = 0;               // DC estimate (x16)
  int64_t deadUntil = 0;

  for (;;) {
    size_t got = 0;
    i2s_read(MIC_I2S, buf, sizeof(buf), &got, portMAX_DELAY);
    int n = got / sizeof(int16_t);
    int nFrames = n / MIC_CH;
    int64_t now = esp_timer_get_time();
    // timestamp model: frame k was captured at anchor + k/fs
    int64_t est = now - (frames + nFrames) * 1000000LL / MIC_SAMPLE_RATE;
    if (anchor == 0 || llabs(est - anchor) > 20000) { anchor = est; }

    int64_t muteUntil = audioMuteUntilUs();
    uint16_t pk = peak;
    for (int i = 0; i < n; i++) {
      int32_t x = buf[i];
      dc += (x * 16 - dc) >> 8;
      int32_t v = x - (dc >> 4);
      if (v < 0) v = -v;
      if (v > 32767) v = 32767;
      if (v > pk) pk = v;
      if (armed && v > MIC_THRESHOLD) {
        int64_t ts = anchor + (frames + i / MIC_CH) * 1000000LL / MIC_SAMPLE_RATE;
        if (ts >= deadUntil && ts >= muteUntil) {
          xQueueSend(shotQ, &ts, 0);
          deadUntil = ts + echoUs;
        }
      }
    }
    peak = pk;
    frames += nFrames;
  }
}

void micBegin(uint8_t sens) {
  shotQ = xQueueCreate(MAX_SHOTS, sizeof(int64_t));

  Wire.begin(PIN_IIC_SDA, PIN_IIC_SCL);
  audio_hal_codec_config_t cfg = {};
  cfg.adc_input  = AUDIO_HAL_ADC_INPUT_ALL;
  cfg.codec_mode = AUDIO_HAL_CODEC_MODE_ENCODE;
  cfg.i2s_iface.mode    = AUDIO_HAL_MODE_SLAVE;
  cfg.i2s_iface.fmt     = AUDIO_HAL_I2S_NORMAL;
  cfg.i2s_iface.samples = AUDIO_HAL_16K_SAMPLES;
  cfg.i2s_iface.bits    = AUDIO_HAL_BIT_LENGTH_16BITS;
  es7210_adc_init(&Wire, &cfg);
  es7210_adc_config_i2s(cfg.codec_mode, &cfg.i2s_iface);
  setGainI2C(sens);
  es7210_adc_ctrl_state(cfg.codec_mode, AUDIO_HAL_CTRL_START);
  Wire.end();

  i2s_config_t ic = {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX),
    .sample_rate = MIC_SAMPLE_RATE,
    .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
    .channel_format = I2S_CHANNEL_FMT_ALL_LEFT,
    .communication_format = I2S_COMM_FORMAT_STAND_I2S,
    .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
    .dma_buf_count = 8,
    .dma_buf_len = READ_FRAMES,
    .use_apll = false,
    .tx_desc_auto_clear = true,
    .fixed_mclk = 0,
    .mclk_multiple = I2S_MCLK_MULTIPLE_256,
    .bits_per_chan = I2S_BITS_PER_CHAN_16BIT,
    .chan_mask = (i2s_channel_t)(I2S_TDM_ACTIVE_CH0 | I2S_TDM_ACTIVE_CH1),
  };
  i2s_pin_config_t pc = {};
  pc.mck_io_num = PIN_MIC_MCLK;
  pc.bck_io_num = PIN_MIC_BCLK;
  pc.ws_io_num = PIN_MIC_LRCK;
  pc.data_out_num = I2S_PIN_NO_CHANGE;
  pc.data_in_num = PIN_MIC_DIN;
  i2s_driver_install(MIC_I2S, &ic, 0, nullptr);
  i2s_set_pin(MIC_I2S, &pc);
  i2s_zero_dma_buffer(MIC_I2S);

  xTaskCreatePinnedToCore(micTask, "mic", 4096, nullptr, 7, nullptr, 0);
}
