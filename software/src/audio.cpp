#include "audio.h"
#include <ESP_I2S.h>
#include <string.h>
#include <math.h>
#include "config.h"
#include "expander.h"
#include "sdcard.h"

namespace {
struct Request {
  char path[96];  // empty = beep
  uint16_t hz;
  uint16_t ms;
  uint8_t volume;
};

QueueHandle_t mailbox = nullptr;
volatile bool busy = false;
I2SClass i2s;

bool preempted() { return uxQueueMessagesWaiting(mailbox) > 0; }

// DMA buffer of ESP_I2S: 6 blocks of 240 frames (90 ms at 16 kHz)
constexpr size_t DMA_FRAMES = 6 * 240;
const int16_t silence[256] = {0};

void writeSilence(size_t frames) {
  for (size_t done = 0; done < frames;) {
    size_t n = frames - done < 256 ? frames - done : 256;
    i2s.write((const uint8_t*)silence, n * 2);
    done += n;
  }
}

bool openI2s(uint32_t rate) {
  i2s.setPins(Pin::BCLK, Pin::LRCLK, Pin::SPK_DATA);
  if (!i2s.begin(I2S_MODE_STD, rate, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO, I2S_STD_SLOT_LEFT)) return false;
  writeSilence(rate / 100);  // 10 ms: the amplifier finishes starting up without eating the beginning of the sound
  return true;
}

void closeI2s() {
  // Writing a full buffer of silence guarantees that the end of the sound is out before stopping.
  // If a new sound is waiting, cut as fast as possible.
  writeSilence(preempted() ? 256 : DMA_FRAMES + 240);
  delay(5);
  i2s.end();
  Expander::setAmp(false);
}

struct WavInfo {
  uint16_t channels = 0;
  uint32_t rate = 0;
  uint32_t dataLen = 0;
};

// Only sample rates accepted by the MAX98357A (datasheet), up to 48 kHz
bool rateSupported(uint32_t r) { return r == 8000 || r == 16000 || r == 32000 || r == 44100 || r == 48000; }

// Sets the file at the start of the data; under Storage::Guard
bool readWavHeader(FsFile& f, WavInfo& w) {
  uint8_t h[12];
  if (f.read(h, 12) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) return false;
  bool haveFmt = false;
  for (;;) {
    uint8_t c[8];
    if (f.read(c, 8) != 8) return false;
    uint32_t size = c[4] | (c[5] << 8) | (c[6] << 16) | ((uint32_t)c[7] << 24);
    if (!memcmp(c, "fmt ", 4)) {
      uint8_t fmt[16];
      if (size < 16 || f.read(fmt, 16) != 16) return false;
      uint16_t tag = fmt[0] | (fmt[1] << 8);
      w.channels = fmt[2] | (fmt[3] << 8);
      w.rate = fmt[4] | (fmt[5] << 8) | (fmt[6] << 16) | ((uint32_t)fmt[7] << 24);
      uint16_t bits = fmt[14] | (fmt[15] << 8);
      if (tag != 1 || bits != 16 || w.channels < 1 || w.channels > 2) return false;
      if (!rateSupported(w.rate)) {
        LOG("Audio: rate of %lu Hz refused by the amplifier\n", (unsigned long)w.rate);
        return false;
      }
      haveFmt = true;
      if (size > 16) f.seekCur(size - 16 + (size & 1));
    } else if (!memcmp(c, "data", 4)) {
      w.dataLen = size;
      return haveFmt;
    } else {
      f.seekCur(size + (size & 1));
    }
  }
}

int16_t scale(int32_t s, uint32_t vol256) { return (int16_t)((s * (int32_t)vol256) >> 8); }

void playWav(const Request& rq) {
  FsFile f;
  WavInfo w;
  {
    Storage::Guard g;
    if (!Storage::ready()) return;
    f = Storage::fs().open(rq.path, O_RDONLY);
    if (!f || !readWavHeader(f, w)) {
      LOG("Audio: invalid or missing WAV file: %s\n", rq.path);
      if (f) f.close();
      return;
    }
  }
  uint32_t vol = (uint32_t)constrain(rq.volume, 0, 100) * 256 / 100;
  Expander::setAmp(true);
  delay(8);
  if (!openI2s(w.rate)) {
    Expander::setAmp(false);
    {
      Storage::Guard g;
      f.close();
    }
    return;
  }
  static uint8_t raw[2048];
  static int16_t out[1024];
  uint32_t left = w.dataLen;
  while (left && !preempted()) {
    size_t want = left < sizeof(raw) ? left : sizeof(raw);
    int got;
    {
      Storage::Guard g;
      got = f.read(raw, want);
    }
    if (got <= 0) break;
    left -= got;
    const int16_t* in = (const int16_t*)raw;
    size_t frames = got / (2 * w.channels);
    for (size_t i = 0; i < frames; i++) {
      int32_t s = w.channels == 2 ? (in[2 * i] + in[2 * i + 1]) / 2 : in[i];
      out[i] = scale(s, vol);
    }
    i2s.write((const uint8_t*)out, frames * 2);
  }
  closeI2s();
  Storage::Guard g;
  f.close();
}

void playBeep(const Request& rq) {
  const uint32_t rate = 16000;
  uint32_t vol = (uint32_t)constrain(rq.volume, 0, 100) * 256 / 100;
  Expander::setAmp(true);
  delay(8);
  if (!openI2s(rate)) {
    Expander::setAmp(false);
    return;
  }
  uint32_t total = rate * rq.ms / 1000;
  static int16_t out[256];
  float phase = 0, inc = 2.0f * (float)M_PI * rq.hz / rate;
  for (uint32_t done = 0; done < total && !preempted();) {
    size_t n = total - done < 256 ? total - done : 256;
    for (size_t i = 0; i < n; i++) {
      // short fade in/out ramp against clicks
      float env = 1.0f;
      uint32_t pos = done + i, ramp = rate / 200;
      if (pos < ramp) env = (float)pos / ramp;
      else if (total - pos < ramp) env = (float)(total - pos) / ramp;
      out[i] = scale((int32_t)(sinf(phase) * 12000 * env), vol);
      phase += inc;
      if (phase > 2.0f * (float)M_PI) phase -= 2.0f * (float)M_PI;
    }
    i2s.write((const uint8_t*)out, n * 2);
    done += n;
  }
  closeI2s();
}

void audioTask(void*) {
  Request rq;
  for (;;) {
    xQueuePeek(mailbox, &rq, portMAX_DELAY);
    busy = true;  // before emptying the mailbox, so that playing() never goes through false
    xQueueReceive(mailbox, &rq, 0);
    if (rq.path[0]) playWav(rq);
    else if (rq.ms) playBeep(rq);  // zero duration = stop()
    busy = false;
  }
}
}  // namespace

namespace Audio {

void begin() {
  mailbox = xQueueCreate(1, sizeof(Request));
  xTaskCreate(audioTask, "audio", 6144, nullptr, 4, nullptr);
}

void playFile(const char* path, uint8_t volume) {
  Request rq = {};
  strlcpy(rq.path, path, sizeof(rq.path));
  rq.volume = volume;
  xQueueOverwrite(mailbox, &rq);
}

void beep(uint16_t hz, uint16_t ms, uint8_t volume) {
  Request rq = {};
  rq.hz = hz;
  rq.ms = ms;
  rq.volume = volume;
  xQueueOverwrite(mailbox, &rq);
}

void stop() {
  Request rq = {};  // zero duration beep: interrupts the current playback
  xQueueOverwrite(mailbox, &rq);
}

bool playing() { return busy || preempted(); }

}  // namespace Audio
