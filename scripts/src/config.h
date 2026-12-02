#pragma once
#include <Arduino.h>

namespace Config
{

    constexpr uint8_t NUM_PIEZOS = 8;
    constexpr uint8_t ACTIVE_PIEZOS = 2; // Change to 8 once all 8 piezos are wired

    // Matches schematic_draft.kicad_sch (avoids I2C pins 18/19 and I2S pins 2,3,4,7,8,20,21)
    constexpr uint8_t PIEZO_PINS[NUM_PIEZOS] = {14, 15, 16, 17, 22, 23, 24, 25};

    // Set to true for op-amp analog outputs (recommended); false for digital comparator inputs
    constexpr bool PIEZO_MODE_ANALOG = true;

    // Analog piezo detection tuning (12-bit ADC: 0..4095, resting VBIAS ~ 2048)
    constexpr int16_t PIEZO_TRIGGER_DELTA = 150;  // Deviation from baseline (~36 mV) to detect light drops
    constexpr int16_t PIEZO_MAX_DELTA = 500;      // Deviation mapped to full velocity (1.0)
    constexpr uint32_t PIEZO_PEAK_WINDOW_MS = 4;  // Window to capture peak velocity & resolve rib crosstalk
    constexpr uint32_t PIEZO_RETRIGGER_MS = 150;  // Per-sector lockout to prevent double triggers
    constexpr bool SUPPRESS_RIB_CROSSTALK = true; // Only fire strongest sector if multiple trigger within 4 ms

    // Environmental sensor polling
    constexpr uint32_t ENV_INTERVAL_MS = 800; // 2 Hz I2C polling (non-intrusive)
    constexpr float TEMP_MIN_C = 0.0f;
    constexpr float TEMP_MAX_C = 35.0f;
    constexpr float HUM_MIN_PCT = 20.0f;
    constexpr float HUM_MAX_PCT = 100.0f;
    constexpr float LUX_MIN = 1.0f;
    constexpr float LUX_MAX = 5000.0f;

    // Master audio
    constexpr float DEFAULT_MASTER_VOLUME = 0.85f;
    constexpr uint8_t DEFAULT_PRESET_INDEX = 0; // 0: Lo-Fi Rhodes, 1: Warm Kalimba, 2: Soft Rain Chimes

} // namespace Config