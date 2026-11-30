#include "sound_engine.h"
#include <math.h>

namespace
{
    constexpr float VOICE_GAIN = 0.15f; // was 0.18
    constexpr float PAD_GAIN = 0.18f;   // was 0.55 - pads were shouting over piezos
    constexpr float BASS_GAIN = 0.10f;
    constexpr float DRY_GAIN = 0.75f;
    constexpr float WET_GAIN = 0.25f;
    constexpr float MASTER_VOLUME = 0.60f;   // was 0.85
    constexpr float FILTER_CUTOFF = 2000.0f; // was 3500 - softer highs
    constexpr float FILTER_Q = 0.707f;
    constexpr float REVERB_ROOM = 0.70f;
    constexpr float REVERB_DAMP = 0.55f;

    // Bass params from original
    constexpr float BASS_AMPLITUDE = 0.50f;
    constexpr float BASS_ATTACK_MS = 90.0f;
    constexpr float BASS_HOLD_MS = 30.0f;
    constexpr float BASS_DECAY_MS = 1000.0f;
    constexpr float BASS_RELEASE_MS = 300.0f;
    constexpr float BASS_RELEASE_NOTEON = 30.0f;
    constexpr unsigned long BASS_MIN_INTERVAL = 2800;
    constexpr unsigned long BASS_MAX_INTERVAL = 6000;
}

// =====================================================================
// Constructor: initialize static AudioConnections here
// =====================================================================

SoundEngine::SoundEngine()
    : patchBassOscToEnv_(bassOsc_, bassEnv_),
      patchBassEnvToLeft_(bassEnv_, 0, leftMixer_, 3),
      patchBassEnvToRight_(bassEnv_, 0, rightMixer_, 3),

      // NEW: piezo oscillator → envelope
      p0_o2e_(voices_[0], 0, envelopes_[0], 0),
      p1_o2e_(voices_[1], 0, envelopes_[1], 0),
      p2_o2e_(voices_[2], 0, envelopes_[2], 0),
      p3_o2e_(voices_[3], 0, envelopes_[3], 0),
      p4_o2e_(voices_[4], 0, envelopes_[4], 0),
      p5_o2e_(voices_[5], 0, envelopes_[5], 0),

      // REWIRED: envelope → mixer (this was the bug)
      c_v0_(envelopes_[0], 0, mixerA_, 0),
      c_v1_(envelopes_[1], 0, mixerA_, 1),
      c_v2_(envelopes_[2], 0, mixerA_, 2),
      c_v3_(envelopes_[3], 0, mixerB_, 0),
      c_v4_(envelopes_[4], 0, mixerB_, 1),
      c_v5_(envelopes_[5], 0, mixerB_, 2),

      // Pads stay direct to padMixer
      c_v6_(voices_[6], 0, padMixer_, 0),
      c_v7_(voices_[7], 0, padMixer_, 1),
      c_v8_(voices_[8], 0, padMixer_, 2),

      // ... rest of the constructor unchanged ...
      // Routing mixers → spatial (original patch17, patch18)
      c_AtoL_(mixerA_, 0, leftMixer_, 0),
      c_BtoR_(mixerB_, 0, rightMixer_, 0),

      // Pad mixer → both spatial buses
      c_padToL_(padMixer_, 0, leftMixer_, 2),
      c_padToR_(padMixer_, 0, rightMixer_, 2),

      // Spatial → filters (original patch23, patch25)
      c_LtoF_(leftMixer_, 0, filterL_, 0),
      c_RtoF_(rightMixer_, 0, filterR_, 0),

      // Filters → reverbs (original patch24, patch26)
      c_FtoRevL_(filterL_, 0, reverbL_, 0),
      c_RtoRevR_(filterR_, 0, reverbR_, 0),

      // Dry + wet to final (original patch27–30)
      c_LtoFinal_(leftMixer_, 0, finalL_, 0),
      c_RevLtoFinal_(reverbL_, 0, finalL_, 1),
      c_RtoFinal_(rightMixer_, 0, finalR_, 0),
      c_RevRtoFinal_(reverbR_, 0, finalR_, 1),

      // Final → outputs (original patch31–34)
      c_finalLtoOut1a_(finalL_, 0, out1_, 0),
      c_finalLtoOut1b_(finalL_, 0, out1_, 1),
      c_finalRtoOut2a_(finalR_, 0, out2_, 0),
      c_finalRtoOut2b_(finalR_, 0, out2_, 1)
{
}

// =====================================================================
// Utility helpers
// =====================================================================

float SoundEngine::logLerp(float lo, float hi, float t)
{
    if (lo <= 0.0f || hi <= 0.0f || hi == lo)
        return lo;
    return lo * powf(hi / lo, t);
}

float SoundEngine::sensorValue(const SensorSnapshot &s, SensorSource src)
{
    switch (src)
    {
    case SensorSource::PIEZO_0:
        return s.piezoValue[0];
    case SensorSource::PIEZO_1:
        return s.piezoValue[1];
    case SensorSource::PIEZO_2:
        return s.piezoValue[2];
    case SensorSource::PIEZO_3:
        return s.piezoValue[3];
    case SensorSource::PIEZO_4:
        return s.piezoValue[4];
    case SensorSource::PIEZO_5:
        return s.piezoValue[5];
    case SensorSource::TEMPERATURE:
        return s.temperature;
    case SensorSource::HUMIDITY:
        return s.humidity;
    case SensorSource::LIGHT:
        return s.light;
    }
    return 0.0f;
}

bool SoundEngine::sensorTriggered(const SensorSnapshot &s, SensorSource src)
{
    switch (src)
    {
    case SensorSource::PIEZO_0:
        return s.piezoTriggered[0];
    case SensorSource::PIEZO_1:
        return s.piezoTriggered[1];
    case SensorSource::PIEZO_2:
        return s.piezoTriggered[2];
    case SensorSource::PIEZO_3:
        return s.piezoTriggered[3];
    case SensorSource::PIEZO_4:
        return s.piezoTriggered[4];
    case SensorSource::PIEZO_5:
        return s.piezoTriggered[5];
    default:
        return false;
    }
}

AudioMixer4 &SoundEngine::mixerById(MixerId m)
{
    switch (m)
    {
    case MixerId::MIXER_LEFT:
        return mixerA_;
    case MixerId::MIXER_RIGHT:
        return mixerB_;
    case MixerId::MIXER_PAD:
        return padMixer_;
    }
    return mixerA_;
}

// =====================================================================
// Waveform and voice setup
// =====================================================================

void SoundEngine::generateWaveform()
{
    for (int i = 0; i < 256; i++)
    {
        const float phase = 2.0f * PI * i / 256.0f;
        float s = 1.00f * sinf(phase) + 0.10f * sinf(2.0f * phase) // was 0.20
                  + 0.05f * sinf(3.0f * phase)                     // was 0.10
                  + 0.02f * sinf(4.0f * phase)                     // was 0.04
                  + 0.01f * sinf(5.0f * phase);                    // was 0.02
        s /= 1.18f;
        customWaveform_[i] = (int16_t)(s * 32767.0f);
    }
}

void SoundEngine::configureEnvelope(uint8_t v, const InstrumentConfig &cfg)
{
    auto &env = envelopes_[v];
    env.delay(0);
    env.attack(cfg.attackMs);
    env.hold(cfg.holdMs);
    env.decay(cfg.decayMs);
    env.sustain(cfg.sustain);
    env.release(cfg.releaseMs);
    env.releaseNoteOn(cfg.releaseNoteOn);
}

void SoundEngine::initOscillator(uint8_t v, const InstrumentConfig &cfg)
{
    auto &osc = voices_[v];
    osc.arbitraryWaveform(customWaveform_, 172.0f);
    osc.begin(cfg.baseAmplitude, cfg.baseFrequency, cfg.waveform);
}

void SoundEngine::routeVoice(uint8_t v, const InstrumentConfig &cfg)
{
    const float gain = (cfg.kind == InstrumentKind::CONTINUOUS) ? PAD_GAIN : VOICE_GAIN;
    mixerById(cfg.mixer).gain(cfg.mixerSlot, gain);
    // Note: AudioConnection was created in the constructor initializer list.
}

// =====================================================================
// Bass (from original sound.cpp)
// =====================================================================

void SoundEngine::setTemperature(float tempC)
{
    if (!isfinite(tempC))
        return;
    bassTempC_ = constrain(tempC, 0.0f, 40.0f);
}

float SoundEngine::bassFrequencyFor(float tempC)
{
    if (tempC < 8.0f)
        return 110.00f; // A2
    if (tempC < 16.0f)
        return 138.59f; // C#3
    if (tempC < 24.0f)
        return 164.81f; // E3
    if (tempC < 32.0f)
        return 220.00f; // A3
    return 277.18f;     // C#4
}

void SoundEngine::triggerBass()
{
    const float freq = bassFrequencyFor(bassTempC_);
    const float ampVar = random(75, 101) / 100.0f;
    bassOsc_.frequency(freq);
    bassOsc_.amplitude(BASS_AMPLITUDE * ampVar);
    bassEnv_.noteOn();
}

void SoundEngine::updateBass()
{
    const uint32_t now = millis();
    if (now - lastBassMs_ < bassInterval_)
        return;
    lastBassMs_ = now;

    const float tempRatio = bassTempC_ / 40.0f;
    const float baseInterval = (float)BASS_MAX_INTERVAL -
                               tempRatio * (float)(BASS_MAX_INTERVAL - BASS_MIN_INTERVAL);
    const float timingVar = random(75, 126) / 100.0f;
    bassInterval_ = (uint32_t)(baseInterval * timingVar);

    if (random(0, 100) < 25)
        return; // skip 25% of triggers
    triggerBass();
}

// =====================================================================
// Initialization
// =====================================================================

void SoundEngine::begin()
{
    AudioMemory(120); // matches original exactly

    generateWaveform();

    // ---- Configure each instrument voice ----
    for (int i = 0; i < NUM_INSTRUMENTS; i++)
    {
        const auto &cfg = INSTRUMENTS[i];
        if (cfg.voiceIndex >= MAX_VOICES)
            continue;
        initOscillator(cfg.voiceIndex, cfg);
        configureEnvelope(cfg.voiceIndex, cfg);
        routeVoice(cfg.voiceIndex, cfg);

        auto &st = contState_[cfg.voiceIndex];
        st.smoothedFreq = cfg.baseFrequency;
        if (cfg.kind == InstrumentKind::CONTINUOUS)
        {
            // Start at midpoint of modulation range so first update is audible
            st.smoothedAmp = 0.5f * (cfg.amplitudeLow + cfg.amplitudeHigh);
            voices_[cfg.voiceIndex].amplitude(st.smoothedAmp);
        }
    }

    // ---- Bass setup (from original sound.cpp) ----
    bassOsc_.arbitraryWaveform(customWaveform_, 172.0f);
    bassOsc_.begin(BASS_AMPLITUDE, 164.81f, WAVEFORM_TRIANGLE);
    bassEnv_.delay(0);
    bassEnv_.attack(BASS_ATTACK_MS);
    bassEnv_.hold(BASS_HOLD_MS);
    bassEnv_.decay(BASS_DECAY_MS);
    bassEnv_.sustain(0.0f);
    bassEnv_.release(BASS_RELEASE_MS);
    bassEnv_.releaseNoteOn(BASS_RELEASE_NOTEON);

    leftMixer_.gain(3, BASS_GAIN);
    rightMixer_.gain(3, BASS_GAIN);

    lastBassMs_ = millis();
    bassInterval_ = 4000;

    // ---- Routing gains ----
    leftMixer_.gain(0, 1.0f);  // from mixerA
    rightMixer_.gain(0, 1.0f); // from mixerB
    leftMixer_.gain(2, 1.0f);  // from padMixer
    rightMixer_.gain(2, 1.0f); // from padMixer
    leftMixer_.gain(1, 0.0f);  // unused
    rightMixer_.gain(1, 0.0f); // unused

    // ---- Filters and reverb ----
    setFilter(FILTER_CUTOFF, FILTER_Q);
    setReverb(REVERB_ROOM, REVERB_DAMP);
    setMasterVolume(MASTER_VOLUME);

    // ---- Hold all pads open ----
    for (int i = 0; i < NUM_INSTRUMENTS; i++)
    {
        const auto &cfg = INSTRUMENTS[i];
        if (cfg.kind == InstrumentKind::CONTINUOUS && cfg.voiceIndex < MAX_VOICES)
        {
            envelopes_[cfg.voiceIndex].noteOn();
        }
    }
}

// =====================================================================
// Main update: turn snapshot into sound
// =====================================================================

void SoundEngine::processSnapshot(const SensorSnapshot &snap)
{
    updateBass();

    for (int i = 0; i < NUM_INSTRUMENTS; i++)
    {
        const auto &cfg = INSTRUMENTS[i];
        const uint8_t v = cfg.voiceIndex;
        if (v >= MAX_VOICES)
            continue;

        if (cfg.kind == InstrumentKind::TRIGGER)
        {
            if (sensorTriggered(snap, cfg.source))
            {
                envelopes_[v].noteOn();
            }
        }
        else
        { // CONTINUOUS
            const float x = sensorValue(snap, cfg.source);
            auto &st = contState_[v];

            const float targetAmp = cfg.amplitudeLow + x * (cfg.amplitudeHigh - cfg.amplitudeLow);
            st.smoothedAmp += (targetAmp - st.smoothedAmp) * cfg.smoothingAlpha;
            voices_[v].amplitude(st.smoothedAmp);

            const float targetFreq = logLerp(cfg.frequencyLow, cfg.frequencyHigh, x);
            st.smoothedFreq += (targetFreq - st.smoothedFreq) * cfg.smoothingAlpha;
            voices_[v].frequency(st.smoothedFreq);
        }
    }
}

// =====================================================================
// Master controls
// =====================================================================

void SoundEngine::setMasterVolume(float v)
{
    v = constrain(v, 0.0f, 1.0f);
    finalL_.gain(0, DRY_GAIN * v);
    finalL_.gain(1, WET_GAIN * v);
    finalL_.gain(2, 0.0f);
    finalL_.gain(3, 0.0f);
    finalR_.gain(0, DRY_GAIN * v);
    finalR_.gain(1, WET_GAIN * v);
    finalR_.gain(2, 0.0f);
    finalR_.gain(3, 0.0f);
}

void SoundEngine::setReverb(float roomSize, float damping)
{
    roomSize = constrain(roomSize, 0.0f, 1.0f);
    damping = constrain(damping, 0.0f, 1.0f);
    reverbL_.roomsize(roomSize);
    reverbL_.damping(damping);
    reverbR_.roomsize(roomSize);
    reverbR_.damping(damping);
}

void SoundEngine::setFilter(float cutoff, float resonance)
{
    cutoff = constrain(cutoff, 100.0f, 15000.0f);
    resonance = constrain(resonance, 0.5f, 5.0f);
    filterL_.setLowpass(0, cutoff, resonance);
    filterR_.setLowpass(0, cutoff, resonance);
}

// =====================================================================
// Speaker test (call from setup(), not loop())
// =====================================================================

void SoundEngine::testSpeakers(uint8_t which, float freq, float amp)
{
    // NOTE: This replaces the normal audio path with a raw tone.
    // Use it as the very first thing after AudioMemory, before begin().
    // For which: 0 = speaker 1 only, 1 = speaker 2 only, 2 = both.
    static AudioConnection *t1a = nullptr;
    static AudioConnection *t1b = nullptr;
    static AudioConnection *t2a = nullptr;
    static AudioConnection *t2b = nullptr;

    if (t1a)
    {
        delete t1a;
        t1a = nullptr;
    }
    if (t1b)
    {
        delete t1b;
        t1b = nullptr;
    }
    if (t2a)
    {
        delete t2a;
        t2a = nullptr;
    }
    if (t2b)
    {
        delete t2b;
        t2b = nullptr;
    }

    testOsc_.begin(amp, freq, WAVEFORM_SINE);

    if (which == 0 || which == 2)
    {
        t1a = new AudioConnection(testOsc_, 0, out1_, 0);
        t1b = new AudioConnection(testOsc_, 0, out1_, 1);
    }
    if (which == 1 || which == 2)
    {
        t2a = new AudioConnection(testOsc_, 0, out2_, 0);
        t2b = new AudioConnection(testOsc_, 0, out2_, 1);
    }
}