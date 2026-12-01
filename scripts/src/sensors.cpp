#include "sensors.h"
#include <Wire.h>
#include <Adafruit_SHT31.h>
#include <Adafruit_VEML7700.h>
#include <math.h>

namespace
{
    Adafruit_SHT31 sht31;
    Adafruit_VEML7700 veml;
}

float SensorHub::normalize(float raw, float lo, float hi)
{
    if (!isfinite(raw) || hi <= lo)
        return 0.5f;
    return constrain((raw - lo) / (hi - lo), 0.0f, 1.0f);
}

float SensorHub::normalizeLog(float raw, float lo, float hi)
{
    if (!isfinite(raw) || hi <= lo || lo <= 0.0f)
        return 0.5f;
    const float clamped = constrain(raw, lo, hi);
    return constrain(log10f(clamped / lo) / log10f(hi / lo), 0.0f, 1.0f);
}

void SensorHub::begin()
{
    if (Config::PIEZO_MODE_ANALOG)
    {
        analogReadResolution(12);
        analogReadAveraging(4);
    }

    for (uint8_t i = 0; i < Config::NUM_PIEZOS; ++i)
    {
        pinMode(Config::PIEZO_PINS[i], (i < Config::ACTIVE_PIEZOS) ? INPUT : INPUT_PULLDOWN);
        lastTriggerMs_[i] = millis() - Config::PIEZO_RETRIGGER_MS;
    }

    // Sensible defaults if I2C sensors aren't connected yet
    snap_.temperatureC = 16.0f;
    snap_.humidityPct = 78.0f;
    snap_.lightLux = 180.0f;
    snap_.temperature = normalize(snap_.temperatureC, Config::TEMP_MIN_C, Config::TEMP_MAX_C);
    snap_.humidity = normalize(snap_.humidityPct, Config::HUM_MIN_PCT, Config::HUM_MAX_PCT);
    snap_.light = normalizeLog(snap_.lightLux, Config::LUX_MIN, Config::LUX_MAX);

    Wire.begin();
    Wire.setClock(100000);
    tempOk_ = sht31.begin(0x44);
    lightOk_ = veml.begin();
    if (lightOk_)
    {
        veml.setGain(VEML7700_GAIN_1);
        veml.setIntegrationTime(VEML7700_IT_25MS);
    }

    if (Config::PIEZO_MODE_ANALOG)
    {
        recalibrateBaselines();
    }

    lastDensityMs_ = millis();
    lastEnvMs_ = millis();
    pollEnvironment(millis());
}

void SensorHub::recalibrateBaselines()
{
    for (uint8_t i = 0; i < Config::NUM_PIEZOS; ++i)
    {
        uint32_t sum = 0;
        for (int s = 0; s < 32; ++s)
        {
            sum += analogRead(Config::PIEZO_PINS[i]);
            delayMicroseconds(100);
        }
        baseline_[i] = sum / 32.0f;
        capturing_[i] = false;
        peakDelta_[i] = 0;
    }
}

void SensorHub::injectTestHit(uint8_t sector, float velocity)
{
    if (sector >= Config::NUM_PIEZOS)
        return;
    snap_.piezoTriggered[sector] = true;
    snap_.piezoVelocity[sector] = constrain(velocity, 0.1f, 1.0f);
    dropRateAccum_ += 1.0f;
}

void SensorHub::update()
{
    const uint32_t now = millis();

    for (uint8_t i = 0; i < Config::NUM_PIEZOS; ++i)
    {
        snap_.piezoTriggered[i] = false;
        snap_.piezoVelocity[i] = 0.0f;
    }

    if (Config::PIEZO_MODE_ANALOG)
    {
        pollPiezosAnalog(now);
    }
    else
    {
        pollPiezosDigital(now);
    }

    uint8_t newHits = 0;
    for (uint8_t i = 0; i < Config::NUM_PIEZOS; ++i)
    {
        if (snap_.piezoTriggered[i])
            newHits++;
    }
    updateRainDensity(now, newHits);

    if (now - lastEnvMs_ >= Config::ENV_INTERVAL_MS)
    {
        lastEnvMs_ = now;
        pollEnvironment(now);
    }
}

void SensorHub::pollPiezosAnalog(uint32_t now)
{
    int8_t bestSector = -1;
    int16_t bestPeak = 0;

    for (uint8_t i = 0; i < Config::ACTIVE_PIEZOS; ++i)
    {
        const int16_t raw = analogRead(Config::PIEZO_PINS[i]);
        const int16_t delta = abs(raw - (int16_t)baseline_[i]);
        snap_.piezoRawDelta[i] = delta;

        const bool inLockout = (now - lastTriggerMs_[i]) < Config::PIEZO_RETRIGGER_MS;

        if (!capturing_[i])
        {
            if (!inLockout && delta >= Config::PIEZO_TRIGGER_DELTA)
            {
                capturing_[i] = true;
                peakStartMs_[i] = now;
                peakDelta_[i] = delta;
            }
            else if (delta < Config::PIEZO_TRIGGER_DELTA / 2)
            {
                // Slow DC baseline tracking (compensates for temperature/power drift)
                baseline_[i] += (raw - baseline_[i]) * 0.0005f;
            }
        }
        else
        {
            if (delta > peakDelta_[i])
            {
                peakDelta_[i] = delta;
            }
            if (now - peakStartMs_[i] >= Config::PIEZO_PEAK_WINDOW_MS)
            {
                capturing_[i] = false;
                if (Config::SUPPRESS_RIB_CROSSTALK)
                {
                    if (peakDelta_[i] > bestPeak)
                    {
                        bestPeak = peakDelta_[i];
                        bestSector = i;
                    }
                }
                else
                {
                    lastTriggerMs_[i] = now;
                    snap_.piezoTriggered[i] = true;
                    const float norm = (float)(peakDelta_[i] - Config::PIEZO_TRIGGER_DELTA) /
                                       (float)(Config::PIEZO_MAX_DELTA - Config::PIEZO_TRIGGER_DELTA);
                    snap_.piezoVelocity[i] = constrain(0.25f + 0.75f * norm, 0.25f, 1.0f);
                }
                peakDelta_[i] = 0;
            }
        }
    }

    if (Config::SUPPRESS_RIB_CROSSTALK && bestSector >= 0)
    {
        lastTriggerMs_[bestSector] = now;
        snap_.piezoTriggered[bestSector] = true;
        const float norm = (float)(bestPeak - Config::PIEZO_TRIGGER_DELTA) /
                           (float)(Config::PIEZO_MAX_DELTA - Config::PIEZO_TRIGGER_DELTA);
        snap_.piezoVelocity[bestSector] = constrain(0.25f + 0.75f * norm, 0.25f, 1.0f);
    }
}

void SensorHub::pollPiezosDigital(uint32_t now)
{
    for (uint8_t i = 0; i < Config::ACTIVE_PIEZOS; ++i)
    {
        const bool cur = (digitalRead(Config::PIEZO_PINS[i]) == HIGH);
        const bool rising = cur && !prevDigital_[i];
        prevDigital_[i] = cur;
        snap_.piezoRawDelta[i] = cur ? 1 : 0;

        if (rising && (now - lastTriggerMs_[i] >= Config::PIEZO_RETRIGGER_MS))
        {
            lastTriggerMs_[i] = now;
            snap_.piezoTriggered[i] = true;
            snap_.piezoVelocity[i] = 0.75f;
        }
    }
}

void SensorHub::updateRainDensity(uint32_t now, uint8_t newHits)
{
    dropRateAccum_ += (float)newHits;
    const uint32_t dtMs = now - lastDensityMs_;
    if (dtMs >= 50)
    {
        lastDensityMs_ = now;
        // 4-second exponential decay window
        const float decay = expf(-(float)dtMs / 4000.0f);
        dropRateAccum_ *= decay;
        // ~16 hits in the 4s window (~4 drops/sec) = density 1.0
        snap_.rainDensity = constrain(dropRateAccum_ / 16.0f, 0.0f, 1.0f);
    }
}

void SensorHub::pollEnvironment(uint32_t /*now*/)
{
    if (tempOk_)
    {
        const float t = sht31.readTemperature();
        const float h = sht31.readHumidity();
        if (isfinite(t))
        {
            snap_.temperatureC = t;
            snap_.temperature = normalize(t, Config::TEMP_MIN_C, Config::TEMP_MAX_C);
        }
        if (isfinite(h))
        {
            snap_.humidityPct = h;
            snap_.humidity = normalize(h, Config::HUM_MIN_PCT, Config::HUM_MAX_PCT);
        }
    }
    if (lightOk_)
    {
        const float l = veml.readLux();
        if (isfinite(l))
        {
            snap_.lightLux = l;
            snap_.light = normalizeLog(l, Config::LUX_MIN, Config::LUX_MAX);
        }
    }
}