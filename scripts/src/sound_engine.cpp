#include "sound_engine.h"
#include <math.h>

SoundEngine::SoundEngine()
    : c_rOscEnv_{
          AudioConnection(rainOsc_[0], 0, rainEnv_[0], 0),
          AudioConnection(rainOsc_[1], 0, rainEnv_[1], 0),
          AudioConnection(rainOsc_[2], 0, rainEnv_[2], 0),
          AudioConnection(rainOsc_[3], 0, rainEnv_[3], 0),
          AudioConnection(rainOsc_[4], 0, rainEnv_[4], 0),
          AudioConnection(rainOsc_[5], 0, rainEnv_[5], 0),
          AudioConnection(rainOsc_[6], 0, rainEnv_[6], 0),
          AudioConnection(rainOsc_[7], 0, rainEnv_[7], 0)},
      c_rEnvMix_{
          AudioConnection(rainEnv_[0], 0, rainMixL_, 0),
          AudioConnection(rainEnv_[1], 0, rainMixL_, 1),
          AudioConnection(rainEnv_[2], 0, rainMixL_, 2),
          AudioConnection(rainEnv_[3], 0, rainMixL_, 3),
          AudioConnection(rainEnv_[4], 0, rainMixR_, 0),
          AudioConnection(rainEnv_[5], 0, rainMixR_, 1),
          AudioConnection(rainEnv_[6], 0, rainMixR_, 2),
          AudioConnection(rainEnv_[7], 0, rainMixR_, 3)},
      c_pad0_(padOsc_[0], 0, padMix_, 0),
      c_pad1_(padOsc_[1], 0, padMix_, 1),
      c_pad2_(padOsc_[2], 0, padMix_, 2),
      c_bassOscEnv_(bassOsc_, 0, bassEnv_, 0),
      c_bassToPad_(bassEnv_, 0, padMix_, 3),

      c_mixLToBusL_(rainMixL_, 0, busL_, 0),
      c_mixRToBusR_(rainMixR_, 0, busR_, 0),
      c_mixLToBusR_(rainMixL_, 0, busR_, 1),
      c_mixRToBusL_(rainMixR_, 0, busL_, 1),
      c_padToBusL_(padMix_, 0, busL_, 2),
      c_padToBusR_(padMix_, 0, busR_, 2),

      c_busLToLpf_(busL_, 0, masterLpfL_, 0),
      c_busRToLpf_(busR_, 0, masterLpfR_, 0),
      c_lpfLToRev_(masterLpfL_, 0, reverbL_, 0),
      c_lpfRToRev_(masterLpfR_, 0, reverbR_, 0),

      c_lpfLToOut_(masterLpfL_, 0, outMixL_, 0),
      c_revLToOut_(reverbL_, 0, outMixL_, 1),
      c_lpfRToOut_(masterLpfR_, 0, outMixR_, 0),
      c_revRToOut_(reverbR_, 0, outMixR_, 1),

      c_outL0_(outMixL_, 0, out1_, 0),
      c_outL1_(outMixL_, 0, out1_, 1),
      c_outR0_(outMixR_, 0, out2_, 0),
      c_outR1_(outMixR_, 0, out2_, 1)
{
}

void SoundEngine::buildRhodesWavetable()
{
    // Warm Rhodes-style electric piano harmonic profile
    for (int i = 0; i < 256; ++i)
    {
        const float ph = 2.0f * PI * i / 256.0f;
        float s = 1.00f * sinf(ph) + 0.24f * sinf(2.0f * ph) + 0.08f * sinf(3.0f * ph) + 0.03f * sinf(4.0f * ph);
        s /= 1.35f;
        rhodesTable_[i] = (int16_t)(s * 32767.0f);
    }
}

void SoundEngine::begin(const InstrumentPreset &preset)
{
    AudioMemory(160);
    buildRhodesWavetable();

    for (uint8_t i = 0; i < 4; ++i)
    {
        rainMixL_.gain(i, 0.55f); // was 0.85
        rainMixR_.gain(i, 0.55f); // was 0.85
    }

    busL_.gain(0, 0.85f); // Primary Left rain (was 0.95)
    busL_.gain(1, 0.25f); // Crossfeed Right rain (was 0.35)
    busL_.gain(2, 0.45f); // Centered Ambient Pad + Bass (was 0.25)
    busL_.gain(3, 0.0f);

    busR_.gain(0, 0.85f);
    busR_.gain(1, 0.25f);
    busR_.gain(2, 0.45f);
    busR_.gain(3, 0.0f);

    padMix_.gain(0, 0.25f);
    padMix_.gain(1, 0.23f);
    padMix_.gain(2, 0.21f);
    padMix_.gain(3, 0.45f); // Bass

    // Bass voice setup
    bassOsc_.begin(0.55f, 87.31f, WAVEFORM_TRIANGLE);
    bassEnv_.delay(0);
    bassEnv_.attack(220.0f);
    bassEnv_.hold(60.0f);
    bassEnv_.decay(1800.0f);
    bassEnv_.sustain(0.0f);
    bassEnv_.release(400.0f);
    bassEnv_.releaseNoteOn(40.0f);

    applyPreset(preset);
    setMasterVolume(Config::DEFAULT_MASTER_VOLUME);
    lastSmoothMs_ = millis();
}

void SoundEngine::applyPreset(const InstrumentPreset &preset)
{
    activePreset_ = preset;
    AudioNoInterrupts();

    for (uint8_t i = 0; i < Config::NUM_PIEZOS; ++i)
    {
        rainOsc_[i].arbitraryWaveform(rhodesTable_, 172.0f);
        rainOsc_[i].begin(0.6f, 220.0f, preset.rain.waveform);
        rainEnv_[i].delay(0);
        rainEnv_[i].attack(preset.rain.attackMs);
        rainEnv_[i].hold(preset.rain.holdMs);
        rainEnv_[i].decay(preset.rain.decayMs);
        rainEnv_[i].sustain(0.0f);
        rainEnv_[i].release(preset.rain.releaseMs);
        rainEnv_[i].releaseNoteOn(12.0f);
    }

    for (uint8_t c = 0; c < 3; ++c)
    {
        const float detune = 1.0f + ((float)c - 1.0f) * preset.ambient.detuneRatio;
        padOsc_[c].begin(preset.ambient.baseGain, curPadFreq_[c] * detune, preset.ambient.waveform);
    }

    masterLpfL_.setLowpass(0, curCutoffHz_, 0.707f);
    masterLpfR_.setLowpass(0, curCutoffHz_, 0.707f);
    reverbL_.roomsize(curReverbRoom_);
    reverbL_.damping(0.55f);
    reverbR_.roomsize(curReverbRoom_);
    reverbR_.damping(0.55f);

    AudioInterrupts();
    updateOutputMix();
}

void SoundEngine::setMasterVolume(float vol)
{
    masterVol_ = constrain(vol, 0.0f, 1.0f);
    updateOutputMix();
}

void SoundEngine::updateOutputMix()
{
    const float dry = (1.0f - curReverbWet_ * 0.5f) * masterVol_;
    const float wet = curReverbWet_ * masterVol_;
    outMixL_.gain(0, dry);
    outMixL_.gain(1, wet);
    outMixL_.gain(2, 0.0f);
    outMixL_.gain(3, 0.0f);
    outMixR_.gain(0, dry);
    outMixR_.gain(1, wet);
    outMixR_.gain(2, 0.0f);
    outMixR_.gain(3, 0.0f);
}

void SoundEngine::process(const MusicFrame &frame, uint32_t nowMs)
{
    // 1. Trigger raindrop notes
    for (uint8_t i = 0; i < Config::NUM_PIEZOS; ++i)
    {
        if (frame.triggerVoice[i])
        {
            baseVoiceFreq_[i] = frame.voiceFreq[i];
            voiceTrigMs_[i] = nowMs;
            voiceSweepActive_[i] = (activePreset_.rain.pitchSweepRatio > 0.0f);

            const float startFreq = baseVoiceFreq_[i] * (1.0f + activePreset_.rain.pitchSweepRatio);
            rainOsc_[i].frequency(startFreq);
            rainOsc_[i].amplitude(constrain(frame.voiceAmp[i], 0.1f, 0.95f));
            rainEnv_[i].noteOn();
        }
        else if (voiceSweepActive_[i])
        {
            const float t = (float)(nowMs - voiceTrigMs_[i]) / activePreset_.rain.pitchSweepMs;
            if (t >= 1.0f)
            {
                rainOsc_[i].frequency(baseVoiceFreq_[i]);
                voiceSweepActive_[i] = false;
            }
            else
            {
                const float f = baseVoiceFreq_[i] * (1.0f + activePreset_.rain.pitchSweepRatio * (1.0f - t));
                rainOsc_[i].frequency(f);
            }
        }
    }

    // 2. Trigger ambient bass pulse
    if (frame.triggerBass)
    {
        bassOsc_.frequency(frame.bassFreq);
        bassOsc_.amplitude(constrain(frame.bassAmp, 0.1f, 0.85f));
        bassEnv_.noteOn();
    }

    if (nowMs - lastSmoothMs_ >= 50)
    {
        lastSmoothMs_ = nowMs;
        constexpr float alpha = 0.06f;

        curCutoffHz_ += (frame.filterCutoffHz - curCutoffHz_) * alpha;
        curReverbRoom_ += (frame.reverbRoom - curReverbRoom_) * alpha;
        curReverbWet_ += (frame.reverbWet - curReverbWet_) * alpha;
        curPadLevel_ += (frame.padLevel - curPadLevel_) * alpha;

        const bool updateLpf = fabsf(curCutoffHz_ - appliedCutoffHz_) >= 20.0f;
        const bool updateRev = fabsf(curReverbRoom_ - appliedReverbRoom_) >= 0.015f;
        const bool updatePad = fabsf(curPadLevel_ - appliedPadLevel_) >= 0.003f;

        AudioNoInterrupts();
        if (updateLpf)
        {
            appliedCutoffHz_ = curCutoffHz_;
            masterLpfL_.setLowpass(0, curCutoffHz_, 0.707f);
            masterLpfR_.setLowpass(0, curCutoffHz_, 0.707f);
        }
        if (updateRev)
        {
            appliedReverbRoom_ = curReverbRoom_;
            reverbL_.roomsize(curReverbRoom_);
            reverbR_.roomsize(curReverbRoom_);
        }
        for (uint8_t c = 0; c < 3; ++c)
        {
            const float diff = frame.padFreq[c] - curPadFreq_[c];
            if (fabsf(diff) >= 0.15f)
            {
                curPadFreq_[c] += diff * 0.03f;
                const float detune = 1.0f + ((float)c - 1.0f) * activePreset_.ambient.detuneRatio;
                padOsc_[c].frequency(curPadFreq_[c] * detune);
            }
            if (updatePad)
            {
                padOsc_[c].amplitude(curPadLevel_);
            }
        }
        if (updatePad)
        {
            appliedPadLevel_ = curPadLevel_;
        }
        AudioInterrupts();

        if (updateRev)
        {
            updateOutputMix();
        }
    }
}

void SoundEngine::playSpeakerTest()
{
    Serial.println(F("[Test] Speaker 1 (Left / I2S1)..."));
    rainOsc_[0].frequency(329.63f);
    rainOsc_[0].amplitude(0.75f);
    rainEnv_[0].noteOn();
    delay(650);

    Serial.println(F("[Test] Speaker 2 (Right / I2S2)..."));
    rainOsc_[4].frequency(440.00f);
    rainOsc_[4].amplitude(0.75f);
    rainEnv_[4].noteOn();
    delay(650);
}