#pragma once
#include <stdint.h>
#include <math.h>

static constexpr int NUM_PIEZOS = 8;
static constexpr int NUM_PAD_VOICES = 3;

enum PresetId : int32_t
{
    PRESET_LOFI_RHODES = 0,
    PRESET_WARM_KALIMBA = 1,
    PRESET_RAIN_CHIMES = 2,
    PRESET_COUNT = 3
};

enum WaveformType : int32_t
{
    WAVE_SINE = 0,
    WAVE_TRIANGLE = 1,
    WAVE_RHODES = 2,
    WAVE_BELL = 3
};

struct SensorSnapshot
{
    float piezoVelocity[NUM_PIEZOS]; // 0.0 if idle, 0.05..1.0 on trigger
    float temperatureC;              // 0..40 C
    float humidityPct;               // 0..100 %
    float lightLux;                  // 0..10000 lux
    float dtSec;                     // seconds since last update
};

struct VoiceTrigger
{
    int32_t trigger; // 1 = trigger now, 0 = none
    float frequencyHz;
    float velocity;   // 0..1
    float pan;        // -1.0 (left) .. +1.0 (right)
    int32_t waveform; // WaveformType
    float attackMs;
    float decayMs;
};

struct AudioControlFrame
{
    VoiceTrigger drops[NUM_PIEZOS];

    // Continuous 3-voice ambient chord pad
    float padFreqHz[NUM_PAD_VOICES];
    float padAmp; // auto-ducks in heavy rain

    // Breathing sub-bass
    int32_t bassTrigger;
    float bassFreqHz;
    float bassAmp;

    // Master FX targets
    float filterCutoffHz; // controlled by Light
    float reverbRoom;     // controlled by Humidity
    float reverbWet;      // 0..0.6

    // Telemetry
    float rainDensity;  // smoothed drops/sec
    int32_t chordIndex; // 0..3
};

class RainMusicCore
{
public:
    RainMusicCore() { reset(); }

    void reset()
    {
        preset_ = PRESET_LOFI_RHODES;
        rainDensity_ = 0.0f;
        chordTimer_ = 0.0f;
        bassTimer_ = 0.0f;
        chordIdx_ = 0;
        smoothCutoff_ = 1600.0f;
        smoothRoom_ = 0.65f;
        smoothPadAmp_ = 0.28f;
    }

    void setPreset(int32_t p)
    {
        if (p >= 0 && p < PRESET_COUNT)
            preset_ = p;
    }

    int32_t getPreset() const { return preset_; }

    void update(const SensorSnapshot &in, AudioControlFrame &out)
    {
        const float dt = (in.dtSec > 0.0f && in.dtSec < 1.0f) ? in.dtSec : 0.01f;

        // 1. Rolling rain density (drops/sec, ~3s decay)
        float hitsThisFrame = 0.0f;
        for (int i = 0; i < NUM_PIEZOS; ++i)
        {
            if (in.piezoVelocity[i] > 0.0f)
                hitsThisFrame += 1.0f;
        }
        rainDensity_ = rainDensity_ * expf(-dt / 3.0f) + hitsThisFrame / 3.0f;

        // 2. Slow chord progression (every 8s)
        // Warm (>= 18 C): Fmaj7 -> G6 -> Em7 -> Am9
        // Cool (<  18 C): Dm9   -> Bbmaj7 -> Gm7 -> A7sus4
        const bool warmMood = (in.temperatureC >= 18.0f);
        chordTimer_ += dt;
        if (chordTimer_ >= 8.0f)
        {
            chordTimer_ -= 8.0f;
            chordIdx_ = (chordIdx_ + 1) % 4;
        }

        static const float WARM_PADS[4][3] = {
            {174.61f, 220.00f, 329.63f},
            {196.00f, 246.94f, 329.63f},
            {164.81f, 246.94f, 293.66f},
            {220.00f, 261.63f, 329.63f}};
        static const float WARM_BASS[4] = {87.31f, 98.00f, 82.41f, 110.00f};

        static const float COOL_PADS[4][3] = {
            {146.83f, 220.00f, 329.63f},
            {116.54f, 174.61f, 220.00f},
            {196.00f, 233.08f, 293.66f},
            {110.00f, 164.81f, 293.66f}};
        static const float COOL_BASS[4] = {73.42f, 116.54f, 98.00f, 110.00f};

        static const float WARM_SCALE[8] = {
            261.63f, 293.66f, 329.63f, 392.00f, 440.00f, 523.25f, 587.33f, 659.25f};
        static const float COOL_SCALE[8] = {
            220.00f, 261.63f, 293.66f, 329.63f, 349.23f, 440.00f, 523.25f, 587.33f};
        static const float SECTOR_PAN[8] = {
            -0.85f, -0.60f, -0.35f, -0.10f, 0.10f, 0.35f, 0.60f, 0.85f};

        // Preset timbre settings
        int32_t wave = WAVE_RHODES;
        float attackMs = 8.0f, decayMs = 1100.0f, octaveMult = 1.0f;
        if (preset_ == PRESET_WARM_KALIMBA)
        {
            wave = WAVE_TRIANGLE;
            attackMs = 3.0f;
            decayMs = 650.0f;
        }
        else if (preset_ == PRESET_RAIN_CHIMES)
        {
            wave = WAVE_BELL;
            attackMs = 12.0f;
            decayMs = 1800.0f;
            octaveMult = 2.0f;
        }

        // 3. Process 8 piezo triggers
        for (int i = 0; i < NUM_PIEZOS; ++i)
        {
            float vel = in.piezoVelocity[i];
            out.drops[i].pan = SECTOR_PAN[i];
            out.drops[i].waveform = wave;
            out.drops[i].attackMs = attackMs;
            out.drops[i].decayMs = decayMs;
            if (vel > 0.0f)
            {
                out.drops[i].trigger = 1;
                out.drops[i].frequencyHz = (warmMood ? WARM_SCALE[i] : COOL_SCALE[i]) * octaveMult;
                out.drops[i].velocity = clampf(vel, 0.05f, 1.0f);
            }
            else
            {
                out.drops[i].trigger = 0;
                out.drops[i].frequencyHz = 0.0f;
                out.drops[i].velocity = 0.0f;
            }
        }

        // 4. Ambient chord pad (auto-ducks during heavier rain)
        for (int v = 0; v < NUM_PAD_VOICES; ++v)
        {
            out.padFreqHz[v] = warmMood ? WARM_PADS[chordIdx_][v] : COOL_PADS[chordIdx_][v];
        }
        float duck = clampf(rainDensity_ / 8.0f, 0.0f, 1.0f);
        float targetPadAmp = 0.32f - 0.16f * duck;
        smoothPadAmp_ += (targetPadAmp - smoothPadAmp_) * clampf(dt * 1.5f, 0.0f, 1.0f);
        out.padAmp = smoothPadAmp_;

        // 5. Breathing sub-bass (every 4s)
        bassTimer_ += dt;
        if (bassTimer_ >= 4.0f)
        {
            bassTimer_ -= 4.0f;
            out.bassTrigger = 1;
        }
        else
        {
            out.bassTrigger = 0;
        }
        out.bassFreqHz = warmMood ? WARM_BASS[chordIdx_] : COOL_BASS[chordIdx_];
        out.bassAmp = 0.35f;

        // 6. Light (log scale) -> Master LPF cutoff (800..3800 Hz)
        float luxClamped = clampf(in.lightLux, 1.0f, 5000.0f);
        float luxNorm = log10f(luxClamped) / log10f(5000.0f);
        float targetCutoff = 800.0f + luxNorm * 3000.0f;
        smoothCutoff_ += (targetCutoff - smoothCutoff_) * clampf(dt * 2.5f, 0.0f, 1.0f);
        out.filterCutoffHz = smoothCutoff_;

        // 7. Humidity -> Reverb room size & wet mix
        float humNorm = clampf(in.humidityPct / 100.0f, 0.0f, 1.0f);
        float targetRoom = 0.35f + 0.55f * humNorm;
        smoothRoom_ += (targetRoom - smoothRoom_) * clampf(dt * 2.0f, 0.0f, 1.0f);
        out.reverbRoom = smoothRoom_;
        out.reverbWet = 0.15f + 0.35f * humNorm;

        out.rainDensity = rainDensity_;
        out.chordIndex = chordIdx_;
    }

private:
    static float clampf(float v, float lo, float hi)
    {
        return v < lo ? lo : (v > hi ? hi : v);
    }

    int32_t preset_;
    float rainDensity_;
    float chordTimer_;
    float bassTimer_;
    int32_t chordIdx_;
    float smoothCutoff_;
    float smoothRoom_;
    float smoothPadAmp_;
};