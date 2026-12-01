#pragma once
#include <Arduino.h>
#include <Audio.h>
#include "config.h"
#include "instruments.h"

class SoundEngine
{
public:
    SoundEngine();

    void begin(const InstrumentPreset &preset);
    void applyPreset(const InstrumentPreset &preset);
    void process(const MusicFrame &frame, uint32_t nowMs);

    void setMasterVolume(float vol);
    void playSpeakerTest(); // Plays left chime then right chime to verify both MAX98357A amps

private:
    // --- AudioStream objects (MUST be declared before AudioConnections!) ---
    AudioSynthWaveform rainOsc_[Config::NUM_PIEZOS];
    AudioEffectEnvelope rainEnv_[Config::NUM_PIEZOS];

    AudioSynthWaveform padOsc_[3];
    AudioSynthWaveform bassOsc_;
    AudioEffectEnvelope bassEnv_;

    AudioMixer4 rainMixL_; // Sectors 0..3
    AudioMixer4 rainMixR_; // Sectors 4..7
    AudioMixer4 padMix_;   // 3-voice ambient chord + bass

    AudioMixer4 busL_; // Left main bus (rainL + crossfeed + pad/bass)
    AudioMixer4 busR_; // Right main bus (rainR + crossfeed + pad/bass)

    AudioFilterBiquad masterLpfL_;
    AudioFilterBiquad masterLpfR_;

    AudioEffectFreeverb reverbL_;
    AudioEffectFreeverb reverbR_;

    AudioMixer4 outMixL_; // Dry + wet -> Speaker 1
    AudioMixer4 outMixR_; // Dry + wet -> Speaker 2

    AudioOutputI2S out1_;  // Speaker 1: pins 7 (DIN), 20 (LRC), 21 (BCLK)
    AudioOutputI2S2 out2_; // Speaker 2: pins 2 (DIN), 3 (LRC), 4 (BCLK)

    // --- Static AudioConnections ---
    AudioConnection c_rOscEnv_[Config::NUM_PIEZOS];
    AudioConnection c_rEnvMix_[Config::NUM_PIEZOS];

    AudioConnection c_pad0_, c_pad1_, c_pad2_, c_bassOscEnv_, c_bassToPad_;

    AudioConnection c_mixLToBusL_, c_mixRToBusR_;
    AudioConnection c_mixLToBusR_, c_mixRToBusL_; // Stereo crossfeed for natural umbrella wrap
    AudioConnection c_padToBusL_, c_padToBusR_;

    AudioConnection c_busLToLpf_, c_busRToLpf_;
    AudioConnection c_lpfLToRev_, c_lpfRToRev_;
    AudioConnection c_lpfLToOut_, c_revLToOut_;
    AudioConnection c_lpfRToOut_, c_revRToOut_;

    AudioConnection c_outL0_, c_outL1_;
    AudioConnection c_outR0_, c_outR1_;

    // --- DSP State ---
    int16_t rhodesTable_[256];
    InstrumentPreset activePreset_{};
    float masterVol_ = Config::DEFAULT_MASTER_VOLUME;

    // Time-based smoothed continuous parameters (independent of loop() speed)
    uint32_t lastSmoothMs_ = 0;
    float curCutoffHz_ = 1600.0f;
    float curReverbRoom_ = 0.70f;
    float curReverbWet_ = 0.30f;
    float curPadLevel_ = 0.25f;
    float curPadFreq_[3] = {174.61f, 220.00f, 329.63f};
    float appliedCutoffHz_ = -1.0f;
    float appliedReverbRoom_ = -1.0f;
    float appliedPadLevel_ = -1.0f;

    // Per-voice pitch sweep state
    float baseVoiceFreq_[Config::NUM_PIEZOS] = {};
    uint32_t voiceTrigMs_[Config::NUM_PIEZOS] = {};
    bool voiceSweepActive_[Config::NUM_PIEZOS] = {};

    void buildRhodesWavetable();
    void updateOutputMix();
};