#include "instruments.h"

const InstrumentConfig INSTRUMENTS[] = {

    // ---- Piezos: all SINE for gentleness, longer decay for "pluck" ----
    // amplitude 0.60 (was 0.80), attack 15ms (was 8), decay 1500ms (was 1200)
    {"Piezo A2", InstrumentKind::TRIGGER, SensorSource::PIEZO_0,
     0, MixerId::MIXER_LEFT, 0,
     110.00f, 0.60f, WAVEFORM_SINE,
     0, 0, 0, 0, 0,
     15.0f, 5.0f, 1500.0f, 0.0f, 300.0f, 10.0f},

    {"Piezo E3", InstrumentKind::TRIGGER, SensorSource::PIEZO_1,
     1, MixerId::MIXER_LEFT, 1,
     164.81f, 0.60f, WAVEFORM_SINE,
     0, 0, 0, 0, 0,
     15.0f, 5.0f, 1500.0f, 0.0f, 300.0f, 10.0f},

    {"Piezo A3", InstrumentKind::TRIGGER, SensorSource::PIEZO_2,
     2, MixerId::MIXER_LEFT, 2,
     220.00f, 0.60f, WAVEFORM_SINE,
     0, 0, 0, 0, 0,
     15.0f, 5.0f, 1500.0f, 0.0f, 300.0f, 10.0f},

    {"Piezo C#4", InstrumentKind::TRIGGER, SensorSource::PIEZO_3,
     3, MixerId::MIXER_RIGHT, 0,
     277.18f, 0.60f, WAVEFORM_SINE,
     0, 0, 0, 0, 0,
     15.0f, 5.0f, 1500.0f, 0.0f, 300.0f, 10.0f},

    {"Piezo E4", InstrumentKind::TRIGGER, SensorSource::PIEZO_4,
     4, MixerId::MIXER_RIGHT, 1,
     329.63f, 0.60f, WAVEFORM_SINE,
     0, 0, 0, 0, 0,
     15.0f, 5.0f, 1500.0f, 0.0f, 300.0f, 10.0f},

    {"Piezo A4", InstrumentKind::TRIGGER, SensorSource::PIEZO_5,
     5, MixerId::MIXER_RIGHT, 2,
     440.00f, 0.60f, WAVEFORM_SINE,
     0, 0, 0, 0, 0,
     15.0f, 5.0f, 1500.0f, 0.0f, 300.0f, 10.0f},

    // ---- Pads: quieter amplitudes, wider light range, slower smoothing ----
    // Note: smoothingAlpha 0.02 → 0.01 (τ = 500 ms, so pad pitch is always
    // in motion when the sensor changes at 5 Hz, giving a continuous glide)
    {"Temperature Pad", InstrumentKind::CONTINUOUS, SensorSource::TEMPERATURE,
     6, MixerId::MIXER_PAD, 0,
     165.00f, 0.30f, WAVEFORM_SINE,
     110.00f, 220.00f, 0.20f, 0.35f, 0.01f,
     800.0f, 0.0f, 300.0f, 0.90f, 500.0f, 10.0f},

    {"Humidity Pad", InstrumentKind::CONTINUOUS, SensorSource::HUMIDITY,
     7, MixerId::MIXER_PAD, 1,
     330.00f, 0.30f, WAVEFORM_TRIANGLE,
     220.00f, 440.00f, 0.18f, 0.32f, 0.01f,
     900.0f, 0.0f, 300.0f, 0.90f, 500.0f, 10.0f},

    {"Light Pad", InstrumentKind::CONTINUOUS, SensorSource::LIGHT,
     8, MixerId::MIXER_PAD, 2,
     550.00f, 0.25f, WAVEFORM_SINE,
     300.00f, 1000.00f, 0.15f, 0.30f, 0.01f, // was 440-880, now 300-1000
     1000.0f, 0.0f, 300.0f, 0.90f, 500.0f, 10.0f},
};

const int NUM_INSTRUMENTS = sizeof(INSTRUMENTS) / sizeof(INSTRUMENTS[0]);