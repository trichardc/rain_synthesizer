#pragma once
#include <Arduino.h>

namespace Music
{

    struct ChordVoicing
    {
        const char *name;
        float padFreqs[3];  // 3-voice ambient pad chord (Hz)
        float bassFreq;     // Sub-bass root (Hz)
        float rainScale[8]; // 8 harmonically locked raindrop notes (Hz), low -> high
    };

    // Temperature smoothly selects between 3 harmonically compatible Lo-Fi voicings (A minor / C major family)
    // so transitions never clash.
    constexpr uint8_t NUM_VOICINGS = 3;

    constexpr ChordVoicing VOICINGS[NUM_VOICINGS] = {
        // Cold (< 12 C): Dreamy Dmin9 / A Dorian
        {
            "Dmin9 (Cool)",
            {146.83f, 220.00f, 329.63f}, // D3, A3, E4
            73.42f,                      // D2
            {220.00f, 261.63f, 293.66f, 329.63f, 392.00f, 440.00f, 523.25f, 659.25f}},
        // Mild (12..22 C): Warm Fmaj7 (classic Lo-Fi rain vibe)
        {
            "Fmaj7 (Mild)",
            {174.61f, 220.00f, 329.63f}, // F3, A3, E4
            87.31f,                      // F2
            {220.00f, 261.63f, 329.63f, 349.23f, 392.00f, 440.00f, 523.25f, 659.25f}},
        // Warm (> 22 C): Lush Cmaj9
        {
            "Cmaj9 (Warm)",
            {130.81f, 196.00f, 293.66f}, // C3, G3, D4
            65.41f,                      // C2
            {261.63f, 293.66f, 329.63f, 392.00f, 440.00f, 523.25f, 587.33f, 659.25f}}};

    inline uint8_t voicingForTemperature(float tempC)
    {
        if (tempC < 12.0f)
            return 0;
        if (tempC < 22.0f)
            return 1;
        return 2;
    }

} // namespace Music