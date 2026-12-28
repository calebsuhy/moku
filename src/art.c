#include "art.h"
#include "board.h"

#include <math.h>
#include <stddef.h>

#define WOOD_SIZE 1024
#define STONE_SIZE 256
#define SHADOW_SIZE 128

static Texture2D wood;
static Texture2D stones[3]; // by color
static Texture2D shadow;

static float mix(float a, float b, float t) {
    return a + (b - a) * t;
}

static Color mix_colors(Color a, Color b, float t) {
    return (Color){ (unsigned char)mix(a.r, b.r, t), (unsigned char)mix(a.g, b.g, t), (unsigned char)mix(a.b, b.b, t), 255 };
}

// 0 below low, 1 above high, and smooth in between
static float ramp(float low, float high, float x) {
    float t = fminf(fmaxf((x - low) / (high - low), 0.0f), 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// a random number from 0 to 1 that is always the same for a grid point
static float dot(int x, int y) {
    unsigned h = (unsigned)x * 374761393u + (unsigned)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xffff) / 65535.0f;
}

// random numbers that change smoothly between grid points
static float noise(float x, float y) {
    int col = (int)floorf(x);
    int row = (int)floorf(y);
    float tx = ramp(0.0f, 1.0f, x - (float)col);
    float ty = ramp(0.0f, 1.0f, y - (float)row);
    return mix(mix(dot(col, row), dot(col + 1, row), tx), mix(dot(col, row + 1), dot(col + 1, row + 1), tx), ty);
}

// turns pixels into a texture that stays smooth when it is drawn small
static Texture2D finish(Image image) {
    Texture2D texture = LoadTextureFromImage(image);
    UnloadImage(image);
    GenTextureMipmaps(&texture);
    SetTextureFilter(texture, TEXTURE_FILTER_TRILINEAR);
    SetTextureWrap(texture, TEXTURE_WRAP_CLAMP);
    return texture;
}

static Texture2D paint_wood(void) {
    static const Color light = { 224, 187, 118, 255 };
    static const Color dark = { 196, 150, 84, 255 };
    Image image = GenImageColor(WOOD_SIZE, WOOD_SIZE, BLANK);
    Color* pixels = image.data;
    float corner = 8.0f;
    for (int y = 0; pixels != NULL && y < WOOD_SIZE; y++) {
        for (int x = 0; x < WOOD_SIZE; x++) {
            // the grain runs from top to bottom and bends a little: wide bands, lines, and fine fibers
            float bend = (float)x + 26.0f * noise((float)y / 420.0f, 7.0f) + 5.0f * noise((float)y / 90.0f, 3.0f);
            float bands = noise(bend / 85.0f, (float)y / 900.0f);
            float lines = noise(bend / 9.0f, (float)y / 500.0f + 40.0f);
            float fibers = noise(bend / 1.7f, (float)y / 60.0f + 90.0f);
            float shade = 0.45f * bands + 0.33f * lines + 0.22f * fibers;
            Color c = mix_colors(light, dark, 0.15f + 0.7f * shade);

            float edge = (float)WOOD_SIZE / 2.0f - corner;
            float dx = fmaxf(fabsf((float)x + 0.5f - (float)WOOD_SIZE / 2.0f) - edge, 0.0f);
            float dy = fmaxf(fabsf((float)y + 0.5f - (float)WOOD_SIZE / 2.0f) - edge, 0.0f);
            c.a = (unsigned char)(255.0f * fminf(fmaxf(corner + 0.5f - hypotf(dx, dy), 0.0f), 1.0f));
            pixels[y * WOOD_SIZE + x] = c;
        }
    }

    return finish(image);
}

// a round stone with light from the top left: three colors, from the brightest spot to the farthest edge
static Texture2D paint_stone(const Color colors[3], float middle) {
    Image image = GenImageColor(STONE_SIZE, STONE_SIZE, BLANK);
    Color* pixels = image.data;
    float half = (float)STONE_SIZE / 2.0f;
    for (int y = 0; pixels != NULL && y < STONE_SIZE; y++) {
        for (int x = 0; x < STONE_SIZE; x++) {
            float px = ((float)x + 0.5f) / (float)STONE_SIZE;
            float py = ((float)y + 0.5f) / (float)STONE_SIZE;
            float t = hypotf(px - 0.34f, py - 0.30f) / 0.96f;
            Color c = (t < middle) ? mix_colors(colors[0], colors[1], t / middle) : mix_colors(colors[1], colors[2], fminf((t - middle) / (1.0f - middle), 1.0f));
            c.a = (unsigned char)(255.0f * fminf(fmaxf(half - 0.5f - hypotf((float)x + 0.5f - half, (float)y + 0.5f - half), 0.0f), 1.0f));
            pixels[y * STONE_SIZE + x] = c;
        }
    }

    return finish(image);
}

static Texture2D paint_shadow(void) {
    Image image = GenImageColor(SHADOW_SIZE, SHADOW_SIZE, BLANK);
    Color* pixels = image.data;
    float half = (float)SHADOW_SIZE / 2.0f;
    for (int i = 0; pixels != NULL && i < SHADOW_SIZE * SHADOW_SIZE; i++) {
        float d = hypotf((float)(i % SHADOW_SIZE) + 0.5f - half, (float)(i / SHADOW_SIZE) + 0.5f - half) / half;
        pixels[i] = (Color){ 40, 22, 0, (unsigned char)(130.0f * (1.0f - ramp(0.62f, 1.0f, d))) };
    }

    return finish(image);
}

void moku_art_init(void) {
    static const Color black[3] = { { 106, 109, 115, 255 }, { 42, 44, 49, 255 }, { 11, 12, 14, 255 } };
    static const Color white[3] = { { 255, 255, 255, 255 }, { 243, 240, 232, 255 }, { 200, 194, 180, 255 } };
    wood = paint_wood();
    stones[MOKU_BLACK] = paint_stone(black, 0.38f);
    stones[MOKU_WHITE] = paint_stone(white, 0.45f);
    shadow = paint_shadow();
}

void moku_art_shutdown(void) {
    UnloadTexture(wood);
    UnloadTexture(stones[MOKU_BLACK]);
    UnloadTexture(stones[MOKU_WHITE]);
    UnloadTexture(shadow);
}

// draws all of t in r
static void draw(Texture2D t, Rectangle r, Color tint) {
    DrawTexturePro(t, (Rectangle){ 0.0f, 0.0f, (float)t.width, (float)t.height }, r, (Vector2){ 0.0f, 0.0f }, 0.0f, tint);
}

void moku_art_board(Rectangle r) {
    for (int i = 0; i < 10; i++) {
        float grow = 2.0f * (float)i;
        DrawRectangleRounded((Rectangle){ r.x - grow, r.y - grow + 8.0f, r.width + 2.0f * grow, r.height + 2.0f * grow }, 0.05f, 8, Fade(BLACK, 0.045f));
    }
    draw(wood, r, WHITE);
}

void moku_art_stone(Vector2 center, float radius, int color, float alpha) {
    if (color == MOKU_BLACK || color == MOKU_WHITE) {
        draw(stones[color], (Rectangle){ center.x - radius, center.y - radius, 2.0f * radius, 2.0f * radius }, Fade(WHITE, alpha));
    }
}

void moku_art_shadow(Vector2 center, float radius, float height, float alpha) {
    float size = radius * (1.32f + 0.4f * height);
    float x = center.x + radius * (0.1f + 0.45f * height);
    float y = center.y + radius * (0.15f + 0.6f * height);
    draw(shadow, (Rectangle){ x - size, y - size, 2.0f * size, 2.0f * size }, Fade(WHITE, alpha * (1.0f - 0.5f * height)));
}
