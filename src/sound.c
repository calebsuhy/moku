#include "sound.h"

#include <raylib.h>
#include <math.h>

#define RATE 44100
#define LENGTH (RATE * 3 / 20)
#define LOUDNESS 3.0f
#define STONES 5 // that sound a little different from each other

static Sound stones[STONES];
static bool opened;

// a stone on wood: a burst of noise that dies out in a few milliseconds, with some pitches louder than others; a clear
// tone would sound like metal or a pipe
static Sound make_stone(void) {
    static const float bands[][3] = { { 240.0f, 2.0f, 2.0f }, { 680.0f, 3.0f, 2.4f }, { 1500.0f, 2.0f, 1.0f }, { 2900.0f, 2.5f, 1.0f }, { 4600.0f, 2.5f, 0.7f } }; // hz, narrowness, loudness
    static float noise[LENGTH];
    static float sum[LENGTH];
    static short samples[LENGTH];
    for (int i = 0; i < LENGTH; i++) {
        float t = (float)i / (float)RATE;
        noise[i] = (float)GetRandomValue(-1000, 1000) / 1000.0f * (expf(-t / 0.0035f) + 0.28f * expf(-t / 0.013f));
        sum[i] = 0.0f;
    }
    for (int j = 0; j < 5; j++) {
        // a band-pass filter, which lets through what is close to its pitch
        float w = 2.0f * PI * bands[j][0] / (float)RATE;
        float width = sinf(w) / (2.0f * bands[j][1]);
        float last = 0.0f;
        float before = 0.0f;
        for (int i = 0; i < LENGTH; i++) {
            float in = (i < 2) ? noise[i] : noise[i] - noise[i - 2];
            float out = (width * in + 2.0f * cosf(w) * last - (1.0f - width) * before) / (1.0f + width);
            before = last;
            last = out;
            sum[i] += bands[j][2] * out;
        }
    }

    float energy = 0.0f;
    for (int i = 0; i < LENGTH; i++) energy += sum[i] * sum[i];
    float gain = LOUDNESS / sqrtf(energy + 1e-9f); // the noise is different each time, but not how loud it is
    for (int i = 0; i < LENGTH; i++) samples[i] = (short)(32000.0f * fmaxf(fminf(sum[i] * gain, 1.0f), -1.0f));

    return LoadSoundFromWave((Wave){ .frameCount = LENGTH, .sampleRate = RATE, .sampleSize = 16, .channels = 1, .data = samples });
}

void moku_sound_init(void) {
    if (opened) {
        return;
    }
    opened = true;
    InitAudioDevice();
    for (int i = 0; i < STONES && IsAudioDeviceReady(); i++) stones[i] = make_stone();
}

void moku_sound_shutdown(void) {
    if (!IsAudioDeviceReady()) {
        return;
    }
    for (int i = 0; i < STONES; i++) UnloadSound(stones[i]);
    CloseAudioDevice();
}

void moku_sound_play(void) {
    moku_sound_init();
    if (!IsAudioDeviceReady()) {
        return;
    }
    PlaySound(stones[GetRandomValue(0, STONES - 1)]);
}
