#include <Arduino.h>
#include "config.h"
#include "sensors.h"

namespace
{
    SensorHub sensors;
    uint32_t lastEnvSendMs = 0;

    void sendLine(const char *line)
    {
        Serial.println(line);  // USB -> Laptop live_player.py
        Serial1.println(line); // Pin 1 (TX1) -> Future ESP8266
    }
}

void setup()
{
    pinMode(LED_BUILTIN, OUTPUT);
    digitalWrite(LED_BUILTIN, HIGH);

    Serial.begin(115200);
    Serial1.begin(115200);
    while (!Serial && millis() < 2000)
    {
    }

    sensors.begin();
    Serial.println(F("# Rain Synth USB + UART Streamer Ready"));
}

void loop()
{
    const uint32_t now = millis();
    sensors.update();
    const auto &snap = sensors.snapshot();

    // Handle calibration command from laptop if needed
    while (Serial.available())
    {
        char c = Serial.read();
        if (c == 'c' || c == 'C')
        {
            sensors.recalibrateBaselines();
            Serial.println(F("# Baselines recalibrated"));
        }
    }

    char buf[64];

    // 1. Stream piezo hits immediately
    for (uint8_t i = 0; i < Config::NUM_PIEZOS; ++i)
    {
        if (snap.piezoTriggered[i])
        {
            snprintf(buf, sizeof(buf), "H,%u,%.2f", i, snap.piezoVelocity[i]);
            sendLine(buf);
        }
    }

    // 2. Stream temperature / humidity / light at 2 Hz
    if (now - lastEnvSendMs >= 500)
    {
        lastEnvSendMs = now;
        snprintf(buf, sizeof(buf), "E,%.1f,%.1f,%.1f",
                 snap.temperatureC, snap.humidityPct, snap.lightLux);
        sendLine(buf);
    }
}