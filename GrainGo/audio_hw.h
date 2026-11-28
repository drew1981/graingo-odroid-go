// audio_hw.h — uscita audio della ODROID-GO: altoparlante interno o cuffie (DAC I2S esterno)
#pragma once
#include "engine.h"

namespace audio_hw
{

enum Output
{
    OUT_SPEAKER = 0, // DAC interno a 8 bit -> ampli -> altoparlante (mono)
    OUT_HEADPHONES,  // DAC I2S esterno PCM5102A sul connettore P2 (stereo 16 bit)
};

// Avvia DAC interno, I2S e task audio sul core 0
bool Begin(gg::Engine* engine, Output out);

// 0 = muto (ampli spento), 1..4 = volume
void SetVolumeLevel(int level);

void   SetOutput(Output out);
Output GetOutput();

float CpuLoad(); // 0..1, tempo di calcolo / durata del blocco

} // namespace audio_hw
