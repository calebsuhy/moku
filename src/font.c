#include "font.h"

#include <stdlib.h>
#include <string.h>

#define FIRST_ADDED 0x500 // every character before this is there from the start, or not at all
#define LAST_ADDED 0xffff
#define ADDED_MAX 6000    // so a strange file can't make the texture too large

static const int base = 64;   // height the glyphs are made at; drawn sizes scale from it
static const int padding = 4; // between glyphs in the texture

static Font regular; // its glyphs grow, and belong to this file
static Font bold;
static unsigned char* others; // the font file with the characters that are added
static int others_size;
static bool known[LAST_ADDED + 1]; // whether a character was added or can't be
static int needed[ADDED_MAX];
static int n_needed;
static int n_added;

static const char* path_of(const char* name) {
    return TextFormat("%sassets/fonts/%s", GetApplicationDirectory(), name);
}

// makes the texture for the glyphs of font
static void make_texture(Font* font) {
    if (font->texture.id != 0) UnloadTexture(font->texture);
    MemFree(font->recs);
    Image atlas = GenImageFontAtlas(font->glyphs, &font->recs, font->glyphCount, base, padding, 0);
    font->texture = LoadTextureFromImage(atlas);
    UnloadImage(atlas);
    GenTextureMipmaps(&font->texture); // small text needs these to stay smooth
    SetTextureFilter(font->texture, TEXTURE_FILTER_TRILINEAR);
}

static Font load(const char* name) {
    // letters for most european languages, and the punctuation that programs like to put in
    static const int ranges[][2] = { { 0x20, 0x17f }, { 0x370, 0x3ff }, { 0x400, 0x45f }, { 0x2010, 0x2027 } };
    int characters[1024];
    int n = 0;
    for (int i = 0; i < 4; i++) {
        for (int c = ranges[i][0]; c <= ranges[i][1]; c++) characters[n++] = c;
    }
    int size;
    unsigned char* data = LoadFileData(path_of(name), &size);
    Font font = { .baseSize = base, .glyphPadding = padding };
    if (data != NULL) font.glyphs = LoadFontData(data, size, base, characters, n, FONT_DEFAULT, &font.glyphCount);
    UnloadFileData(data);
    if (font.glyphs == NULL) {
        return GetFontDefault(); // the file is missing: fall back so there is still text
    }

    // digits of the same width, so numbers don't move when they change
    int widest = 0;
    for (int i = '0' - 0x20; i <= '9' - 0x20; i++) {
        if (font.glyphs[i].advanceX > widest) widest = font.glyphs[i].advanceX;
    }
    for (int i = '0' - 0x20; i <= '9' - 0x20; i++) {
        font.glyphs[i].offsetX += (widest - font.glyphs[i].advanceX) / 2;
        font.glyphs[i].advanceX = widest;
    }
    make_texture(&font);

    return font;
}

void moku_font_init(void) {
    regular = load("Inter-Regular.ttf");
    bold = load("Inter-SemiBold.ttf");
    others = LoadFileData(path_of("DroidSansFallback.ttf"), &others_size);
}

void moku_font_shutdown(void) {
    if (regular.texture.id != GetFontDefault().texture.id) UnloadFont(regular);
    if (bold.texture.id != GetFontDefault().texture.id) UnloadFont(bold);
    UnloadFileData(others);
}

Font moku_font(void) {
    return regular;
}

Font moku_font_bold(void) {
    return bold;
}

void moku_font_need(const char* text) {
    while (*text != '\0') {
        int length;
        int c = GetCodepointNext(text, &length);
        text += length;
        if (c < FIRST_ADDED || c > LAST_ADDED || known[c] || n_added + n_needed >= ADDED_MAX) {
            continue;
        }
        known[c] = true;
        needed[n_needed++] = c;
    }
}

void moku_font_need_all(const moku_tree* t) {
    const moku_node* node = t->root;
    while (node != NULL) {
        for (const moku_prop* prop = node->props; prop != NULL; prop = prop->next) {
            for (const moku_value* value = prop->values; value != NULL; value = value->next) moku_font_need(value->text);
        }
        const moku_node* next = node->first_child;
        while (next == NULL && node != NULL) {
            next = node->next_sibling;
            node = node->parent;
        }
        node = next;
    }
}

bool moku_font_update(void) {
    if (n_needed == 0) {
        return false;
    }
    int n = 0;
    GlyphInfo* glyphs = NULL;
    if (others != NULL && regular.baseSize == base) {
        glyphs = LoadFontData(others, others_size, base, needed, n_needed, FONT_DEFAULT, &n);
    }
    n_needed = 0;
    if (glyphs == NULL) {
        return false;
    }
    GlyphInfo* all = MemRealloc(regular.glyphs, (unsigned int)(regular.glyphCount + n) * (unsigned int)sizeof(*all));
    if (all == NULL) {
        UnloadFontData(glyphs, n);
        return false;
    }
    memcpy(&all[regular.glyphCount], glyphs, (size_t)n * sizeof(*all));
    MemFree(glyphs); // the images in them belong to the font now
    regular.glyphs = all;
    regular.glyphCount += n;
    n_added += n;
    make_texture(&regular);

    return true;
}
