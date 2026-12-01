#include <Arduino.h>
#include "config.h"
#include "sensors.h"
#include "instruments.h"
#include "sound_engine.h"

namespace
{
    SensorHub sensors;
    InstrumentMapper mapper;
    SoundEngine engine;

    bool piezoMonitorMode = false;
    bool deskRainSim = false;
    uint32_t lastPrintMs = 0;
    uint32_t nextSimDropMs = 0;

    void handleSerialCommands(uint32_t now)
    {
        while (Serial.available())
        {
            const char cmd = Serial.read();
            if (cmd >= '1' && cmd < ('1' + NUM_PRESETS))
            {
                mapper.setPreset(cmd - '1');
                engine.applyPreset(mapper.preset());
                Serial.print(F("[Preset] "));
                Serial.println(mapper.preset().name);
            }
            else if (cmd == 't' || cmd == 'T')
            {
                engine.playSpeakerTest();
            }
            else if (cmd == 'p' || cmd == 'P')
            {
                piezoMonitorMode = !piezoMonitorMode;
                Serial.println(piezoMonitorMode ? F("[Monitor] Piezo ADC ON") : F("[Monitor] Piezo ADC OFF"));
            }
            else if (cmd == 'c' || cmd == 'C')
            {
                sensors.recalibrateBaselines();
                Serial.println(F("[Calibrate] Baselines reset"));
            }
            else if (cmd == 'r' || cmd == 'R')
            {
                deskRainSim = !deskRainSim;
                Serial.println(deskRainSim ? F("[Sim] Desk rain ON") : F("[Sim] Desk rain OFF"));
            }
        }

        if (deskRainSim && now >= nextSimDropMs)
        {
            nextSimDropMs = now + random(250, 1200);
            sensors.injectTestHit(random(0, Config::NUM_PIEZOS), random(35, 95) / 100.0f);
        }
    }
} // namespace

void setup()
{
    Serial.begin(115200);
    while (!Serial && millis() < 2500)
    {
    }

    sensors.begin();
    mapper.setPreset(Config::DEFAULT_PRESET_INDEX);
    engine.begin(mapper.preset());

    Serial.println(F("=== Rain Synthesizer Ready ==="));
    Serial.println(sensors.temperatureOk() ? F("SHT31: OK") : F("SHT31: N/A (using default 16C/78%)"));
    Serial.println(sensors.lightOk() ? F("VEML7700: OK") : F("VEML7700: N/A (using default 180 lux)"));
    Serial.println(F("Keys: [1-3] Presets | [t] L/R Speaker Test | [p] Piezo Monitor | [c] Calibrate | [r] Desk Rain Sim"));

    engine.playSpeakerTest();
}

void loop()
{
    const uint32_t now = millis();
    sensors.update();
    handleSerialCommands(now);

    const auto &snap = sensors.snapshot();
    const MusicFrame frame = mapper.map(snap, now);
    engine.process(frame, now);

    if (piezoMonitorMode && (now - lastPrintMs >= 100))
    {
        lastPrintMs = now;
        for (uint8_t i = 0; i < Config::NUM_PIEZOS; ++i)
        {
            Serial.print('P');
            Serial.print(i + 1);
            Serial.print(':');
            Serial.print(snap.piezoRawDelta[i]);
            Serial.print('\t');
        }
        Serial.println();
    }
    else if (!piezoMonitorMode && (now - lastPrintMs >= 2000))
    {
        lastPrintMs = now;
        Serial.print(F("Preset="));
        Serial.print(mapper.preset().name);
        Serial.print(F(" | T="));
        Serial.print(snap.temperatureC, 1);
        Serial.print(F("C"));
        Serial.print(F(" H="));
        Serial.print(snap.humidityPct, 0);
        Serial.print(F("%"));
        Serial.print(F(" L="));
        Serial.print(snap.lightLux, 0);
        Serial.print(F("lux"));
        Serial.print(F(" | Rain="));
        Serial.print(snap.rainDensity, 2);
        Serial.print(F(" | AudioMemMax="));
        Serial.println(AudioMemoryUsageMax());
    }
}