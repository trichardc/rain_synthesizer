#pragma once
#include <Arduino.h>

constexpr uint8_t NUM_PIEZOS = 6;

// All continuous values are normalized to 0.0 .. 1.0.
// Piezos also carry a "triggered" flag for rising-edge detection.
struct SensorSnapshot
{
    float piezoValue[NUM_PIEZOS];    // 0.0 or 1.0 (digital for now)
    bool piezoTriggered[NUM_PIEZOS]; // true only on the rising edge

    float temperature; // 0.0 .. 1.0  (0–40 °C)
    float humidity;    // 0.0 .. 1.0  (0–100 %)
    float light;       // 0.0 .. 1.0  (0–10 000 lux)

    // Raw values, useful for debug prints
    float temperatureC;
    float humidityPct;
    float lightLux;
};

class SensorHub
{
public:
    void begin();
    void update();
    const SensorSnapshot &snapshot() const { return snapshot_; }

    bool temperatureOk() const { return tempOk_; }
    bool lightOk() const { return lightOk_; }

private:
    SensorSnapshot snapshot_{};
    bool tempOk_ = false;
    bool lightOk_ = false;
    bool prevPiezo_[NUM_PIEZOS] = {};
    uint32_t lastTriggerMs_[NUM_PIEZOS] = {};
    uint32_t lastEnvMs_ = 0;

    static float normalize(float raw, float lo, float hi);
    static float normalizeLog(float raw, float lo, float hi); // NEW
};