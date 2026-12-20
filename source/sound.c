// See sound.h.
#include "sound.h"
#include "settings.h"
#include <SDL.h>
#include <math.h>
#include <stdlib.h>

#define PI_F 3.14159265f

/* One tone: a frequency that slides from f0 to f1, an amplitude, and a decay (per second). */
typedef struct { float start, len, f0, f1, amp, decay; } Tone;

static const Tone T_MOVE[]   = { { 0, 0.030f, 1500, 1500, 0.16f, 140 }, { 0, 0.030f, 3000, 3000, 0.05f, 220 } };
static const Tone T_EDGE[]   = { { 0, 0.070f, 240, 150, 0.30f, 55 } };
static const Tone T_SELECT[] = { { 0, 0.050f, 880, 1320, 0.18f, 45 }, { 0.040f, 0.070f, 1320, 1320, 0.14f, 50 } };
static const Tone T_BACK[]   = { { 0, 0.050f, 1100, 740, 0.17f, 50 }, { 0.040f, 0.060f, 740, 740, 0.12f, 60 } };
static const Tone T_OPEN[]   = { { 0, 0.060f, 660, 660, 0.15f, 30 }, { 0.055f, 0.060f, 990, 990, 0.15f, 30 },
                                 { 0.110f, 0.120f, 1320, 1320, 0.14f, 22 } };

static const struct { const Tone *t; int n; } SOUNDS[SND_COUNT] = {
    { T_MOVE, 2 }, { T_EDGE, 1 }, { T_SELECT, 2 }, { T_BACK, 2 }, { T_OPEN, 3 },
};

int sound_make(int id, int16_t *out, int max)
{
    if (id < 0 || id >= SND_COUNT || !out || max <= 0) return 0;
    const Tone *t = SOUNDS[id].t;
    float end = 0;
    for (int i = 0; i < SOUNDS[id].n; i++)
        if (t[i].start + t[i].len > end) end = t[i].start + t[i].len;
    int n = (int)(end * SND_RATE) + 1;
    if (n > max) n = max;
    for (int k = 0; k < n; k++) {
        float v = 0;
        for (int i = 0; i < SOUNDS[id].n; i++) {
            float x = (float)k / SND_RATE - t[i].start;
            if (x < 0 || x >= t[i].len) continue;
            /* The phase of a linear slide is the integral of the frequency. */
            float ph = 2 * PI_F * (t[i].f0 * x + (t[i].f1 - t[i].f0) * x * x / (2 * t[i].len));
            float env = expf(-t[i].decay * x);
            float a = x / 0.002f, r = (t[i].len - x) / 0.004f;   /* 2 ms in, 4 ms out: no clicks */
            if (a < 1) env *= a;
            if (r < 1) env *= r;
            v += t[i].amp * env * sinf(ph);
        }
        if (v > 0.95f) v = 0.95f;
        if (v < -0.95f) v = -0.95f;
        out[k] = (int16_t)lroundf(v * 32767.0f);
    }
    return n;
}

static SDL_AudioDeviceID s_dev;
static int16_t *s_buf[SND_COUNT];
static int s_len[SND_COUNT];
static bool s_audio_on;

void sound_init(void)
{
    if (s_dev) return;
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) return;
    s_audio_on = true;
    SDL_AudioSpec want = { 0 }, have;
    want.freq = SND_RATE;
    want.format = AUDIO_S16SYS;
    want.channels = 1;
    want.samples = 512;
    s_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);   /* SDL converts to what the device takes */
    if (!s_dev) return;
    for (int i = 0; i < SND_COUNT; i++) {
        int max = SND_RATE / 2;
        s_buf[i] = malloc((size_t)max * sizeof(int16_t));
        s_len[i] = s_buf[i] ? sound_make(i, s_buf[i], max) : 0;
    }
    SDL_PauseAudioDevice(s_dev, 0);
}

void sound_play(int id)
{
    if (!s_dev || !g_set.sounds || id < 0 || id >= SND_COUNT || !s_buf[id] || s_len[id] <= 0) return;
    SDL_ClearQueuedAudio(s_dev);   /* a new sound cuts the last one short, like a quick tap should */
    SDL_QueueAudio(s_dev, s_buf[id], (Uint32)((size_t)s_len[id] * sizeof(int16_t)));
}

void sound_exit(void)
{
    if (s_dev) SDL_CloseAudioDevice(s_dev);
    s_dev = 0;
    for (int i = 0; i < SND_COUNT; i++) { free(s_buf[i]); s_buf[i] = NULL; s_len[i] = 0; }
    if (s_audio_on) SDL_QuitSubSystem(SDL_INIT_AUDIO);
    s_audio_on = false;
}
