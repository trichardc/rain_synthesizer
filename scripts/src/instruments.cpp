#include "instruments.h"
#include "music_theory.h"
#include <math.h>

const InstrumentPreset PRESETS[] = {
    // 0: Lo-Fi Rhodes — warm electric piano tones with gentle bell overtones
    // 0: Lo-Fi Rhodes
    // 0: Lo-Fi Rhodes — soft, warm electric piano tones
    {
        "Lo-Fi Rhodes",
        {WAVEFORM_ARBITRARY, 22.0f, 10.0f, 1500.0f, 400.0f, 0.0f, 35.0f, 0.65f}, // softer attack, no pitch snap, 0.65 gain
        {WAVEFORM_SINE, 0.0035f, 0.18f, 0.45f, 0.28f, 3500, 6500},               // warm sine pad
        650.0f,
        2200.0f, // warmer LPF range (was 850..3200)
        0.55f,
        0.88f,
        0.25f,
        0.50f},
    // 1: Warm Kalimba — woody, organic plucks with tighter decay
    {
        "Warm Kalimba",
        {WAVEFORM_TRIANGLE, 3.0f, 4.0f, 750.0f, 200.0f, 0.025f, 25.0f, 0.62f},
        {WAVEFORM_SINE, 0.0025f, 0.24f, 0.40f, 0.30f, 4000, 7500},
        1000.0f,
        4200.0f,
        0.45f,
        0.80f,
        0.18f,
        0.40f},
    // 2: Soft Rain Chimes — airy, shimmering pure tones with long ambient tail
    {
        "Soft Rain Chimes",
        {WAVEFORM_SINE, 12.0f, 10.0f, 2200.0f, 600.0f, 0.005f, 50.0f, 0.50f},
        {WAVEFORM_SINE, 0.0045f, 0.32f, 0.50f, 0.25f, 4500, 8500},
        1200.0f,
        5000.0f,
        0.65f,
        0.94f,
        0.30f,
        0.58f}};

const uint8_t NUM_PRESETS = sizeof(PRESETS) / sizeof(PRESETS[0]);

void InstrumentMapper::setPreset(uint8_t index)
{
    if (index < NUM_PRESETS)
    {
        presetIdx_ = index;
    }
}

MusicFrame InstrumentMapper::map(const SensorSnapshot &snap, uint32_t nowMs)
{
    MusicFrame f{};
    const auto &p = PRESETS[presetIdx_];
    const auto &voicing = Music::VOICINGS[Music::voicingForTemperature(snap.temperatureC)];

    // 1. Raindrop sectors -> pentatonic/maj7 notes with velocity scaling
    for (uint8_t i = 0; i < Config::NUM_PIEZOS; ++i)
    {
        f.triggerVoice[i] = snap.piezoTriggered[i];
        f.voiceFreq[i] = voicing.rainScale[i];
        f.voiceAmp[i] = p.rain.gain * snap.piezoVelocity[i];
    }

    // 2. Ambient chord pad (harmonically locked to current voicing, auto-ducks in heavy rain)
    for (uint8_t c = 0; c < 3; ++c)
    {
        f.padFreq[c] = voicing.padFreqs[c];
    }
    const float duck = 1.0f - (p.ambient.duckDepth * snap.rainDensity);
    f.padLevel = p.ambient.baseGain * duck;

    // 3. Breathing ambient bass pulse (temperature sets pacing)
    if (nowMs - lastBassMs_ >= nextBassIntervalMs_)
    {
        lastBassMs_ = nowMs;
        const float baseMs = p.ambient.bassMaxMs -
                             snap.temperature * (p.ambient.bassMaxMs - p.ambient.bassMinMs);
        nextBassIntervalMs_ = (uint32_t)(baseMs * (random(80, 121) / 100.0f));

        // 80% chance to breathe a note so it feels organic
        if (random(0, 100) < 80)
        {
            f.triggerBass = true;
            f.bassFreq = voicing.bassFreq;
            f.bassAmp = p.ambient.bassGain * (random(80, 101) / 100.0f);
        }
    }

    // 4. Light -> Log-scaled master low-pass filter cutoff (warm dark -> airy bright)
    f.filterCutoffHz = p.filterMinHz * powf(p.filterMaxHz / p.filterMinHz, snap.light);

    // 5. Humidity -> Stereo reverb depth & wet mix
    f.reverbRoom = p.reverbMinRoom + snap.humidity * (p.reverbMaxRoom - p.reverbMinRoom);
    f.reverbWet = p.reverbWetMin + snap.humidity * (p.reverbWetMax - p.reverbWetMin);

    return f;
}