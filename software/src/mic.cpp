#include "mic.h"
#include "settings.h"
#include <Arduino.h>
#include "esp_adc/adc_continuous.h"
#include "config.h"
#include "expander.h"
#include "reactions.h"

namespace {
constexpr uint32_t SAMPLE_HZ = 20000;     // minimum of the ADC in continuous mode on ESP32-S3
constexpr uint32_t FRAME_SAMPLES = 200;   // 10 ms

adc_continuous_handle_t adc = nullptr;
volatile bool running = false;

bool initAdc() {
  adc_continuous_handle_cfg_t hc = {};
  hc.max_store_buf_size = FRAME_SAMPLES * 4 * 4;
  hc.conv_frame_size = FRAME_SAMPLES * 4;
  if (adc_continuous_new_handle(&hc, &adc) != ESP_OK) return false;

  adc_unit_t unit;
  adc_channel_t channel;
  if (adc_continuous_io_to_channel(Pin::MIC_OUTPUT, &unit, &channel) != ESP_OK) return false;
  adc_digi_pattern_config_t pattern = {};
  pattern.atten = ADC_ATTEN_DB_12;
  pattern.channel = channel;
  pattern.unit = unit;
  pattern.bit_width = ADC_BITWIDTH_12;
  adc_continuous_config_t dc = {};
  dc.pattern_num = 1;
  dc.adc_pattern = &pattern;
  dc.sample_freq_hz = SAMPLE_HZ;
  dc.conv_mode = ADC_CONV_SINGLE_UNIT_1;
  return adc_continuous_config(adc, &dc) == ESP_OK;
}

void micTask(void*) {
  static adc_continuous_data_t samples[FRAME_SAMPLES];
  for (;;) {
    if (!running) {
      vTaskDelay(pdMS_TO_TICKS(50));
      continue;
    }
    uint32_t n = 0;
    if (adc_continuous_read_parse(adc, samples, FRAME_SAMPLES, &n, 50) != ESP_OK || n == 0) continue;
    uint32_t lo = 4095, hi = 0;
    for (uint32_t i = 0; i < n; i++) {
      if (!samples[i].valid) continue;
      if (samples[i].raw_data < lo) lo = samples[i].raw_data;
      if (samples[i].raw_data > hi) hi = samples[i].raw_data;
    }
    if (hi > lo && !Reactions::micQuiet()) Reactions::feedSound((int)(hi - lo));
  }
}
}  // namespace

namespace Mic {

void begin() {
  if (!settings.mic) return;
  if (!initAdc()) {
    LOG("Microphone: cannot initialize the ADC\n");
    return;
  }
  xTaskCreate(micTask, "mic", 4096, nullptr, 2, nullptr);
  resume();
}

void pause() {
  if (!adc || !running) return;
  running = false;
  adc_continuous_stop(adc);
  Expander::setMicPower(false);
}

void resume() {
  if (!adc || running) return;
  Expander::setMicPower(true);
  delay(30);  // the MAX9814 takes a few ms to start
  adc_continuous_start(adc);
  running = true;
}

}  // namespace Mic
