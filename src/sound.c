#include "sound.h"

#include <raylib.h>
#include <math.h>

#define RATE 44100
#define LENGTH (RATE * 3 / 20)

static Sound stone;
static bool opened;

// a stone on wood: a short click over a few tones that die out quickly, the low ones last
static Sound make_stone(void) {
    static const float tones[][3] = { { 310.0f, 0.34f, 0.026f }, { 1150.0f, 0.3f, 0.012f }, { 2700.0f, 0.2f, 0.006f } }; // hz, loudness, seconds
    static short samples[LENGTH];
    for (int i = 0; i < LENGTH; i++) {
        float t = (float)i / (float)RATE;
        float sum = 0.16f * (float)GetRandomValue(-1000, 1000) / 1000.0f * expf(-t / 0.002f);
        for (int j = 0; j < 3; j++) sum += tones[j][1] * sinf(2.0f * PI * tones[j][0] * t) * expf(-t / tones[j][2]);
        samples[i] = (short)(20000.0f * sum); // sum stays between -1 and 1
    }

    return LoadSoundFromWave((Wave){ .frameCount = LENGTH, .sampleRate = RATE, .sampleSize = 16, .channels = 1, .data = samples });
}

void moku_sound_init(void) {
    if (opened) {
        return;
    }
    opened = true;
    InitAudioDevice();
    if (IsAudioDeviceReady()) stone = make_stone();
}

void moku_sound_shutdown(void) {
    if (!IsAudioDeviceReady()) {
        return;
    }
    UnloadSound(stone);
    CloseAudioDevice();
}

void moku_sound_play(void) {
    moku_sound_init();
    if (!IsAudioDeviceReady()) {
        return;
    }
    SetSoundPitch(stone, (float)GetRandomValue(94, 106) / 100.0f); // no two stones sound the same
    PlaySound(stone);
}
