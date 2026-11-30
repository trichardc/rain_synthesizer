#pragma once
#include <Audio.h>
#include "instruments.h"
#include "sensors.h"

constexpr int MAX_VOICES = 12;

class SoundEngine
{
public:
    SoundEngine();

    void begin();
    void processSnapshot(const SensorSnapshot &snap);

    void setTemperature(float tempC);
    void setMasterVolume(float v);
    void setReverb(float roomSize, float damping);
    void setFilter(float cutoff, float resonance);

    // Diagnostic: play a tone on speaker 1 (which=0), 2 (which=1), or both (2)
    // Call once in setup() before engine.begin() for a pure-tone test.
    void testSpeakers(uint8_t which, float freq = 440.0f, float amp = 0.3f);

private:
    // ----- Voices -----
    AudioSynthWaveform voices_[MAX_VOICES];
    AudioEffectEnvelope envelopes_[MAX_VOICES];

    // ----- Bass (from original sound.cpp) -----
    AudioSynthWaveform bassOsc_;
    AudioEffectEnvelope bassEnv_;
    AudioConnection patchBassOscToEnv_;
    AudioConnection patchBassEnvToLeft_;
    AudioConnection patchBassEnvToRight_;

    float bassTempC_ = 20.0f;
    uint32_t lastBassMs_ = 0;
    uint32_t bassInterval_ = 4000;

    void updateBass();
    float bassFrequencyFor(float tempC);
    void triggerBass();

    // ----- Routing mixers -----
    AudioMixer4 mixerA_;     // left primary
    AudioMixer4 mixerB_;     // right primary
    AudioMixer4 padMixer_;   // centered ambient
    AudioMixer4 leftMixer_;  // final left bus
    AudioMixer4 rightMixer_; // final right bus

    // ----- Per-speaker post processing -----
    AudioFilterBiquad filterL_, filterR_;
    AudioEffectFreeverb reverbL_, reverbR_;
    AudioMixer4 finalL_, finalR_;

    // ----- Outputs -----
    AudioOutputI2S out1_;  // speaker 1 (pins 7, 20, 21)
    AudioOutputI2S2 out2_; // speaker 2 (pins 2, 3, 4)

    // ----- Custom waveform -----
    int16_t customWaveform_[256];

    // ----- Continuous-instrument smoothed state -----
    struct ContinuousState
    {
        float smoothedAmp = 0.0f;
        float smoothedFreq = 440.0f;
    } contState_[MAX_VOICES];

    // ----- Helpers -----
    void generateWaveform();
    void configureEnvelope(uint8_t v, const InstrumentConfig &cfg);
    void initOscillator(uint8_t v, const InstrumentConfig &cfg);
    void routeVoice(uint8_t v, const InstrumentConfig &cfg);
    AudioMixer4 &mixerById(MixerId m);

    static float sensorValue(const SensorSnapshot &s, SensorSource src);
    static bool sensorTriggered(const SensorSnapshot &s, SensorSource src);
    static float logLerp(float lo, float hi, float t);

    // ----- Static connection list (mirrors original sound.cpp) -----
    // ----- Static connection list (mirrors original sound.cpp) -----
    // NEW: piezo osc → env (must be declared AFTER voices_/envelopes_)
    AudioConnection p0_o2e_, p1_o2e_, p2_o2e_;
    AudioConnection p3_o2e_, p4_o2e_, p5_o2e_;
    // REWIRED: piezo env → mixer (was osc → mixer - BUG)
    AudioConnection c_v0_, c_v1_, c_v2_, c_v3_, c_v4_, c_v5_;
    // Pads stay direct (osc → padMixer)
    AudioConnection c_v6_, c_v7_, c_v8_;
    // Piezo primary mixers → spatial
    AudioConnection c_AtoL_, c_BtoR_;
    // Pad mixer → both spatial
    AudioConnection c_padToL_, c_padToR_;
    // Spatial → filter
    AudioConnection c_LtoF_, c_RtoF_;
    // Filter → reverb
    AudioConnection c_FtoRevL_, c_RtoRevR_;
    // Spatial → final dry, reverb → final wet
    AudioConnection c_LtoFinal_, c_RevLtoFinal_;
    AudioConnection c_RtoFinal_, c_RevRtoFinal_;
    // Final → outputs
    AudioConnection c_finalLtoOut1a_, c_finalLtoOut1b_;
    AudioConnection c_finalRtoOut2a_, c_finalRtoOut2b_;

    // Test tone oscillator (for testSpeakers)
    AudioSynthWaveform testOsc_;
};