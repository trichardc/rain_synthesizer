#pragma once
#include <Arduino.h>
#include <Audio.h>
#include "config.h"
#include "sensors.h"

struct RainVoiceSpec
{
    uint16_t waveform; // WAVEFORM_SINE, WAVEFORM_TRIANGLE, WAVEFORM_ARBITRARY
    float attackMs;
    float holdMs;
    float decayMs;
    float releaseMs;
    float pitchSweepRatio; // Subtle attack pitch bend (e.g., 0.015 = +1.5% pluck transient)
    float pitchSweepMs;
    float gain; // Per-voice mix level (0.0 .. 1.0)
};

struct AmbientPadSpec
{
    uint16_t waveform;
    float detuneRatio; // Subtle chorus detune (e.g., 0.004 = ±0.4%)
    float baseGain;    // Resting pad level during dry lulls
    float duckDepth;   // How much rain ducks the pad (0.0 .. 0.8)
    float bassGain;
    uint32_t bassMinMs;
    uint32_t bassMaxMs;
};

struct InstrumentPreset
{
    const char *name;
    RainVoiceSpec rain;
    AmbientPadSpec ambient;
    float filterMinHz;   // Dark/evening cutoff
    float filterMaxHz;   // Bright overcast cutoff
    float reverbMinRoom; // Low humidity
    float reverbMaxRoom; // High humidity
    float reverbWetMin;
    float reverbWetMax;
};

// Output frame passed from InstrumentMapper -> SoundEngine
struct MusicFrame
{
    bool triggerVoice[Config::NUM_PIEZOS];
    float voiceFreq[Config::NUM_PIEZOS];
    float voiceAmp[Config::NUM_PIEZOS];

    float padFreq[3];
    float padLevel; // Auto-ducked ambient bed level

    bool triggerBass;
    float bassFreq;
    float bassAmp;

    float filterCutoffHz; // Light -> master low-pass cutoff
    float reverbRoom;     // Humidity -> reverb room size
    float reverbWet;      // Humidity -> dry/wet mix
};

extern const InstrumentPreset PRESETS[];
extern const uint8_t NUM_PRESETS;

class InstrumentMapper
{
public:
    void setPreset(uint8_t index);
    uint8_t presetIndex() const { return presetIdx_; }
    const InstrumentPreset &preset() const { return PRESETS[presetIdx_]; }

    // Transforms SensorSnapshot into a MusicFrame for SoundEngine
    MusicFrame map(const SensorSnapshot &snap, uint32_t nowMs);

private:
    uint8_t presetIdx_ = Config::DEFAULT_PRESET_INDEX;
    uint32_t lastBassMs_ = 0;
    uint32_t nextBassIntervalMs_ = 4500;
};