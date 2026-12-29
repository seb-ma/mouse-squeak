#pragma once
// MAX9814 microphone (analog output on GPIO4): measures the peak-to-peak amplitude over 10 ms windows
// (ADC in continuous mode, DMA) and passes it to the listener (Reactions::feedSound).
namespace Mic {
void begin();
void pause();   // before sleep
void resume();
}  // namespace Mic
