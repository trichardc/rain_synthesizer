#include "../src/music_core.h"

#ifdef _WIN32
#define EXPORT extern "C" __declspec(dllexport)
#else
#define EXPORT extern "C"
#endif

static RainMusicCore g_core;

EXPORT void sim_init()
{
    g_core.reset();
}

EXPORT void sim_set_preset(int32_t preset)
{
    g_core.setPreset(preset);
}

EXPORT void sim_update(const SensorSnapshot *in, AudioControlFrame *out)
{
    if (!in || !out)
        return;
    g_core.update(*in, *out);
}