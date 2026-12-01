#include <Arduino.h>
#include <Audio.h>

// ---- Audio graph: sends test beeps & piezo hits to BOTH I2S1 and I2S2 ----
AudioSynthWaveform osc;
AudioEffectEnvelope env;
AudioOutputI2S i2s1;  // Speaker 1: DIN=7, LRCLK=20, BCLK=21
AudioOutputI2S2 i2s2; // Speaker 2: DIN=2, LRCLK=3,  BCLK=4

AudioConnection c1(osc, env);
AudioConnection c2(env, 0, i2s1, 0);
AudioConnection c3(env, 0, i2s1, 1);
AudioConnection c4(env, 0, i2s2, 0);
AudioConnection c5(env, 0, i2s2, 1);

constexpr uint8_t PIEZO_PINS[2] = {14, 15}; // A0, A1
constexpr int HIT_THRESHOLD = 150;          // ~0.12V deviation from baseline

float baseline[2] = {2048.0f, 2048.0f};
int winMin[2] = {4095, 4095};
int winMax[2] = {0, 0};

uint32_t lastLedMs = 0;
uint32_t lastBeepMs = 0;
uint32_t lastPrintMs = 0;
uint32_t lastHitMs[2] = {0, 0};
bool ledState = false;

void playTone(float freqHz, float amp = 0.50f)
{
    osc.frequency(freqHz);
    osc.amplitude(amp);
    env.noteOn();
}

void setup()
{
    pinMode(LED_BUILTIN, OUTPUT);
    digitalWrite(LED_BUILTIN, HIGH);

    Serial.begin(115200);
    while (!Serial && millis() < 2500)
    {
    }

    analogReadResolution(12); // 0..4095 (0..3.3V)
    analogReadAveraging(4);

    AudioMemory(20);
    osc.begin(0.50f, 440.0f, WAVEFORM_SINE);
    env.delay(0);
    env.attack(5.0f);
    env.hold(80.0f);
    env.decay(250.0f);
    env.sustain(0.0f);
    env.release(50.0f);

    // Measure resting baseline for 200ms
    long sum[2] = {0, 0};
    for (int n = 0; n < 200; ++n)
    {
        sum[0] += analogRead(PIEZO_PINS[0]);
        sum[1] += analogRead(PIEZO_PINS[1]);
        delay(1);
    }
    baseline[0] = sum[0] / 200.0f;
    baseline[1] = sum[1] / 200.0f;

    Serial.println(F("\n=== RAIN SYNTH HARDWARE DIAGNOSTIC ==="));
    Serial.printf("Resting Baselines -> P1: %.0f (%.2fV) | P2: %.0f (%.2fV)\n",
                  baseline[0], baseline[0] * 3.3f / 4095.0f,
                  baseline[1], baseline[1] * 3.3f / 4095.0f);
    Serial.println(F("Expected resting voltage is ~1.65V (~2048 ADC)."));
    Serial.println(F("A 440Hz beep plays every 3s. Tap P1 (523Hz) or P2 (659Hz).\n"));

    playTone(440.0f);
    lastBeepMs = millis();
}

void loop()
{
    const uint32_t now = millis();

    // 1. Heartbeat LED every 500ms
    if (now - lastLedMs >= 500)
    {
        lastLedMs = now;
        ledState = !ledState;
        digitalWrite(LED_BUILTIN, ledState);
    }

    // 2. Periodic speaker test beep every 3s
    if (now - lastBeepMs >= 3000)
    {
        lastBeepMs = now;
        Serial.println(F("[SPEAKER TEST] Playing 440Hz beep on I2S1 & I2S2"));
        playTone(440.0f);
    }

    // 3. Continuously sample both piezos
    for (int i = 0; i < 2; ++i)
    {
        int v = analogRead(PIEZO_PINS[i]);
        if (v < winMin[i])
            winMin[i] = v;
        if (v > winMax[i])
            winMax[i] = v;

        int dev = abs(v - (int)baseline[i]);
        if (dev > HIT_THRESHOLD && (now - lastHitMs[i] > 150))
        {
            lastHitMs[i] = now;
            Serial.printf(">>> PIEZO %d HIT! dev=%d (raw=%d, %.2fV)\n",
                          i + 1, dev, v, v * 3.3f / 4095.0f);
            playTone(i == 0 ? 523.25f : 659.25f, 0.65f);
        }
    }

    // 4. Print live ADC window every 250ms
    if (now - lastPrintMs >= 250)
    {
        lastPrintMs = now;
        float v1 = ((winMin[0] + winMax[0]) * 0.5f) * 3.3f / 4095.0f;
        float v2 = ((winMin[1] + winMax[1]) * 0.5f) * 3.3f / 4095.0f;
        Serial.printf("P1: %.2fV (min=%4d max=%4d swing=%4d) | P2: %.2fV (min=%4d max=%4d swing=%4d)\n",
                      v1, winMin[0], winMax[0], winMax[0] - winMin[0],
                      v2, winMin[1], winMax[1], winMax[1] - winMin[1]);
        winMin[0] = winMin[1] = 4095;
        winMax[0] = winMax[1] = 0;
    }
}