#pragma once
#include <Arduino.h>
#include <Audio.h>

enum class InstrumentKind : uint8_t
{
    TRIGGER,    // Fires on rising edge, envelope decays to silence
    CONTINUOUS, // Held open; amplitude/frequency track sensor
};

enum class SensorSource : uint8_t
{
    PIEZO_0,
    PIEZO_1,
    PIEZO_2,
    PIEZO_3,
    PIEZO_4,
    PIEZO_5,
    TEMPERATURE,
    HUMIDITY,
    LIGHT,
};

enum class MixerId : uint8_t
{
    MIXER_LEFT,
    MIXER_RIGHT,
    MIXER_PAD,
};

struct InstrumentConfig
{
    const char *name;
    InstrumentKind kind;
    SensorSource source;
    uint8_t voiceIndex;
    MixerId mixer;
    uint8_t mixerSlot;

    float baseFrequency;
    float baseAmplitude;
    uint16_t waveform;

    float frequencyLow;
    float frequencyHigh;
    float amplitudeLow;
    float amplitudeHigh;
    float smoothingAlpha;

    float attackMs;
    float holdMs;
    float decayMs;
    float sustain;
    float releaseMs;
    float releaseNoteOn;
};

extern const InstrumentConfig INSTRUMENTS[];
extern const int NUM_INSTRUMENTS;