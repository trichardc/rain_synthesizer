#include "sensors.h"
#include <Wire.h>
#include <Adafruit_SHT31.h>
#include <Adafruit_VEML7700.h>

namespace
{
    constexpr uint8_t PIEZO_PINS[NUM_PIEZOS] = {14, 15, 16, 17, 22, 23};
    constexpr uint32_t PIEZO_RETRIGGER_MS = 100;
    constexpr uint32_t ENV_INTERVAL_MS = 200; // was 1000 - now 5 Hz
    constexpr float LUX_MIN_LOG = 1.0f;       // 1 lux floor for log math
    constexpr float LUX_MAX_LOG = 5000.0f;

    constexpr float TEMP_MIN_C = 0.0f;
    constexpr float TEMP_MAX_C = 40.0f;
    constexpr float HUM_MIN_PCT = 0.0f;
    constexpr float HUM_MAX_PCT = 100.0f;
    constexpr float LUX_MIN = 0.0f;
    constexpr float LUX_MAX = 10000.0f;

    Adafruit_SHT31 sht31;
    Adafruit_VEML7700 veml;
}

float SensorHub::normalize(float raw, float lo, float hi)
{
    if (!isfinite(raw) || hi <= lo)
        return 0.0f;
    return constrain((raw - lo) / (hi - lo), 0.0f, 1.0f);
}

float SensorHub::normalizeLog(float raw, float lo, float hi)
{
    if (!isfinite(raw) || hi <= lo || lo <= 0.0f)
        return 0.0f;
    const float clamped = constrain(raw, lo, hi);
    return constrain(log10f(clamped / lo) / log10f(hi / lo), 0.0f, 1.0f);
}

void SensorHub::begin()
{
    for (uint8_t i = 0; i < NUM_PIEZOS; i++)
    {
        pinMode(PIEZO_PINS[i], INPUT);
        lastTriggerMs_[i] = millis() - PIEZO_RETRIGGER_MS;
    }
    Wire.begin();
    Wire.setClock(100000);
    tempOk_ = sht31.begin(0x44);
    lightOk_ = veml.begin();
    if (lightOk_)
    {
        veml.setGain(VEML7700_GAIN_1);
        veml.setIntegrationTime(VEML7700_IT_25MS);
    }
}

void SensorHub::update()
{
    const uint32_t now = millis();

    // --- Piezos ---
    for (uint8_t i = 0; i < NUM_PIEZOS; i++)
    {
        const bool raw = (digitalRead(PIEZO_PINS[i]) == HIGH);
        const bool rising = raw && !prevPiezo_[i];
        const bool debounced = (now - lastTriggerMs_[i]) >= PIEZO_RETRIGGER_MS;

        snapshot_.piezoTriggered[i] = rising && debounced;
        if (snapshot_.piezoTriggered[i])
        {
            lastTriggerMs_[i] = now;
            snapshot_.piezoValue[i] = 1.0f;
        }
        else
        {
            snapshot_.piezoValue[i] = raw ? 1.0f : 0.0f;
        }
        prevPiezo_[i] = raw;
    }

    // --- Environmental sensors, once per second ---
    if (now - lastEnvMs_ >= ENV_INTERVAL_MS)
    {
        lastEnvMs_ = now;

        if (tempOk_)
        {
            const float t = sht31.readTemperature();
            const float h = sht31.readHumidity();
            if (isfinite(t))
            {
                snapshot_.temperatureC = t;
                snapshot_.temperature = normalize(t, TEMP_MIN_C, TEMP_MAX_C);
            }
            if (isfinite(h))
            {
                snapshot_.humidityPct = h;
                snapshot_.humidity = normalize(h, HUM_MIN_PCT, HUM_MAX_PCT);
            }
        }
        if (lightOk_)
        {
            const float l = veml.readLux();
            if (isfinite(l))
            {
                snapshot_.lightLux = l;
                snapshot_.light = normalizeLog(l, LUX_MIN_LOG, LUX_MAX_LOG);
            }
        }
    }
}