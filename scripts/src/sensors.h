#pragma once
#include <Arduino.h>
#include "config.h"

struct SensorSnapshot
{
    // Per-piezo hit events (valid for 1 loop iteration)
    bool piezoTriggered[Config::NUM_PIEZOS];
    float piezoVelocity[Config::NUM_PIEZOS];   // 0.0 .. 1.0
    int16_t piezoRawDelta[Config::NUM_PIEZOS]; // Live deviation from baseline (for serial debugging)

    // Rolling rain intensity (0.0 = dry, 1.0 = steady rain >= 4 drops/sec)
    float rainDensity;

    // Normalized environmental streams (0.0 .. 1.0)
    float temperature;
    float humidity;
    float light;

    // Raw environmental values
    float temperatureC;
    float humidityPct;
    float lightLux;
};

class SensorHub
{
public:
    void begin();
    void update();
    void recalibrateBaselines();

    // Inject a synthetic hit (used by Serial desk-test mode)
    void injectTestHit(uint8_t sector, float velocity);

    const SensorSnapshot &snapshot() const { return snap_; }
    bool temperatureOk() const { return tempOk_; }
    bool lightOk() const { return lightOk_; }

private:
    SensorSnapshot snap_{};
    bool tempOk_ = false;
    bool lightOk_ = false;

    // Analog baseline & peak-capture state
    float baseline_[Config::NUM_PIEZOS] = {};
    int16_t peakDelta_[Config::NUM_PIEZOS] = {};
    uint32_t peakStartMs_[Config::NUM_PIEZOS] = {};
    bool capturing_[Config::NUM_PIEZOS] = {};
    uint32_t lastTriggerMs_[Config::NUM_PIEZOS] = {};
    bool prevDigital_[Config::NUM_PIEZOS] = {};

    // Rain density leaky integrator
    float dropRateAccum_ = 0.0f;
    uint32_t lastDensityMs_ = 0;
    uint32_t lastEnvMs_ = 0;

    void pollPiezosAnalog(uint32_t now);
    void pollPiezosDigital(uint32_t now);
    void pollEnvironment(uint32_t now);
    void updateRainDensity(uint32_t now, uint8_t newHits);

    static float normalize(float raw, float lo, float hi);
    static float normalizeLog(float raw, float lo, float hi);
};