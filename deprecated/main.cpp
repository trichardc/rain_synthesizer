#include <Arduino.h>
#include "sensors.h"
#include "instruments.h"
#include "sound_engine.h"

namespace
{
    SensorHub sensors;
    SoundEngine engine;

    uint32_t lastPrint = 0;
    uint32_t lastPiezoPrint = 0;
    int piezoTriggerCounts[NUM_PIEZOS] = {0};
    constexpr uint32_t PRINT_MS = 2000;
}

void setup()
{
    Serial.begin(115200);
    while (!Serial && millis() < 3000)
        ;

    sensors.begin();
    engine.begin();
    engine.setMasterVolume(0.85f);

    Serial.println(sensors.temperatureOk() ? "SHT31 OK" : "SHT31 N/A");
    Serial.println(sensors.lightOk() ? "VEML7700 OK" : "VEML7700 N/A");
    Serial.print(F("Instruments: "));
    Serial.println(NUM_INSTRUMENTS);
    Serial.print(F("AudioMemory max used: "));
    Serial.println(AudioMemoryUsageMax());
}

void loop()
{
    sensors.update();
    const auto &snap = sensors.snapshot();

    // Forward temperature to bass instrument
    engine.setTemperature(snap.temperatureC);

    // Count any piezo triggers before engine processes them
    for (int i = 0; i < NUM_PIEZOS; i++)
    {
        if (snap.piezoTriggered[i])
            piezoTriggerCounts[i]++;
    }

    engine.processSnapshot(snap);

    const uint32_t now = millis();

    // Print sensor state every 2s
    if (now - lastPrint >= PRINT_MS)
    {
        lastPrint = now;
        Serial.print(F("T="));
        Serial.print(snap.temperature, 2);
        Serial.print(F(" H="));
        Serial.print(snap.humidity, 2);
        Serial.print(F(" L="));
        Serial.print(snap.light, 2);
        Serial.print(F("  raw: "));
        Serial.print(snap.temperatureC, 1);
        Serial.print("C ");
        Serial.print(snap.humidityPct, 0);
        Serial.print("% ");
        Serial.print(snap.lightLux, 0);
        Serial.print("lux");
        Serial.println();
    }

    // Print piezo trigger counts every 2s
    if (now - lastPiezoPrint >= PRINT_MS)
    {
        lastPiezoPrint = now;
        Serial.print(F("Piezo triggers/2s: "));
        for (int i = 0; i < NUM_PIEZOS; i++)
        {
            Serial.print(F("P"));
            Serial.print(i);
            Serial.print(F("="));
            Serial.print(piezoTriggerCounts[i]);
            Serial.print(' ');
            piezoTriggerCounts[i] = 0;
        }
        Serial.println();
    }
}