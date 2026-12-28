#include "edit.h"

#include <stddef.h>
#include <string.h>

int moku_edit_next(const char* text, int i, int* codepoint) {
    const unsigned char* s = (const unsigned char*)text + i;
    int n = (s[0] < 0x80) ? 1 : (s[0] >= 0xc2 && s[0] < 0xe0) ? 2 : (s[0] >= 0xe0 && s[0] < 0xf0) ? 3
        : (s[0] >= 0xf0 && s[0] < 0xf5) ? 4 : 0;
    int c = (n <= 1) ? s[0] : s[0] & (0xff >> (n + 1));
    for (int k = 1; k < n; k++) {
        if ((s[k] & 0xc0) != 0x80) {
            n = 0; // cut short, which the '\0' at the end of the text is too
            break;
        }
        c = c << 6 | (s[k] & 0x3f);
    }
    *codepoint = (n == 0) ? '?' : c;

    return i + ((n == 0) ? 1 : n);
}

int moku_edit_prev(const char* text, int i) {
    // the longest character that ends at i, if there is one
    for (int n = (i < 4) ? i : 4; n > 1; n--) {
        int c;
        if (moku_edit_next(text, i - n, &c) == i) {
            return i - n;
        }
    }

    return (i > 0) ? i - 1 : 0;
}

void moku_edit_selection(const moku_edit* e, int* from, int* to) {
    *from = (e->cursor < e->anchor) ? e->cursor : e->anchor;
    *to = (e->cursor < e->anchor) ? e->anchor : e->cursor;
}

bool moku_edit_insert(moku_edit* e, const char* bytes, int n) {
    int from;
    int to;
    moku_edit_selection(e, &from, &to);
    if (n >= MOKU_EDIT_MAX - (e->length - (to - from))) {
        return false;
    }
    e->changed = e->changed || n > 0 || to > from;
    memmove(e->text + from + n, e->text + to, (size_t)(e->length - to) + 1); // the '\0' too
    memcpy(e->text + from, bytes, (size_t)n);
    e->length += n - (to - from);
    e->cursor = from + n;
    e->anchor = e->cursor;

    return true;
}

void moku_edit_move(moku_edit* e, int to, bool select) {
    e->cursor = to;
    if (!select) {
        e->anchor = to;
    }
}

int moku_edit_line_after(const moku_edit* e, int start, float max, moku_edit_width width) {
    float x = 0.0f;
    int space = -1; // where the line can break
    int i = start;
    while (i < e->length) {
        int c;
        int next = moku_edit_next(e->text, i, &c);
        if (c == '\n') {
            return next;
        }
        x += width(c);
        if (c == ' ') {
            space = next; // may hang past the edge
        }
        else if (x > max && i > start) {
            return (space > 0) ? space : i;
        }
        i = next;
    }

    return -1;
}

int moku_edit_find(const moku_edit* e, int i, float max, moku_edit_width width, int* line, float* x) {
    int start = 0;
    *line = 0;
    int next;
    while ((next = moku_edit_line_after(e, start, max, width)) != -1 && next <= i) {
        start = next;
        (*line)++;
    }
    *x = 0.0f;
    int c;
    for (int k = start; k < i;) {
        k = moku_edit_next(e->text, k, &c);
        *x += width(c);
    }

    return start;
}

int moku_edit_at(const moku_edit* e, int line, float x, float max, moku_edit_width width) {
    int start = 0;
    int next = moku_edit_line_after(e, start, max, width);
    while (line > 0 && next != -1) {
        start = next;
        next = moku_edit_line_after(e, start, max, width);
        line--;
    }

    // stop before the line break, or before the last character of a line that was broken to fit, since the position
    // after it belongs to the next line
    int end = (next == -1) ? e->length : moku_edit_prev(e->text, next);
    int i = start;
    while (i < end) {
        int c;
        int after = moku_edit_next(e->text, i, &c);
        float w = width(c);
        if (x < w / 2.0f) {
            break;
        }
        x -= w;
        i = after;
    }

    return i;
}
