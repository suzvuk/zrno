/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Glitch kernels (camera/film_glitch.c): the rows' names and ranges; Sort
 * mode is film_sort's; Bitcrush gives only its levels; Split keeps every
 * luma and moves the colour; Drag stretches whole bands; Blocks breaks the
 * frame after its first spot; every mode the same for the same seed,
 * writing only the rows' pixels, at every size. Run under AddressSanitizer. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "film_glitch.h"

static void make_frame(unsigned char *f, unsigned w, unsigned h, unsigned stride)
{
    unsigned x, y, r = w * 7u + h;
    for (y = 0; y < h; y++) {
        memset(f + (size_t)y * stride, 0xee, stride);
        for (x = 0; x < w; x += 2) {
            unsigned char *p = f + (size_t)y * stride + 2 * x;
            int Y = (int)((x * 255 / w + y * 128 / h) % 256);
            r = r * 1664525u + 1013904223u;
            p[0] = (unsigned char)(signed char)((int)(x * 100 / w) - 50 + (int)(r >> 29));
            p[2] = (unsigned char)(signed char)((int)(y * 80 / h) - 40);
            p[1] = (unsigned char)Y; p[3] = (unsigned char)(Y > 2 ? Y - 2 : Y);
        }
    }
}
static film_glitch_settings mode(unsigned m)
{
    film_glitch_settings s;
    film_glitch_defaults(&s);
    s.v[FILM_GLITCH_MODE] = (unsigned char)m;
    return s;
}
static int render(unsigned char *f, unsigned w, unsigned h, unsigned stride, const film_glitch_settings *s, unsigned seed)
{
    size_t n = film_glitch_work_size(w, h);
    void *work = malloc(n);
    int rc = film_glitch_render(f, w, h, stride, s, seed, work, n, 0);
    free(work);
    return rc;
}

static void test_rows(void)
{
    film_glitch_settings s;
    unsigned f;
    film_glitch_defaults(&s);
    assert(film_glitch_valid(&s) && s.v[FILM_GLITCH_MODE] == FILM_GLITCH_SORT);
    assert(!strcmp(film_glitch_value_name(FILM_GLITCH_MODE, FILM_GLITCH_BITCRUSH), "Bitcrush"));
    assert(!strcmp(film_glitch_value_name(FILM_GLITCH_SORT_RANGE, FILM_SORT_EDGES), "Edges"));
    assert(!strcmp(film_glitch_value_name(FILM_GLITCH_CRUSH_LEVELS, 3), "4"));
    assert(!strcmp(film_glitch_value_name(FILM_GLITCH_DRAG_START, 2), "Bright"));
    assert(!strcmp(film_glitch_value_name(FILM_GLITCH_DRAG_START, 3), "?"));
    assert(!strcmp(film_glitch_value_name(FILM_GLITCH_FIELDS, 0), "?"));
    for (f = 0; f < FILM_GLITCH_FIELDS; f++) {
        assert(film_glitch_values(f) >= 2);
        assert(f == FILM_GLITCH_MODE ? film_glitch_field_mode(f) == FILM_GLITCH_MODES : film_glitch_field_mode(f) < FILM_GLITCH_MODES);
        s.v[f] = (unsigned char)film_glitch_values(f); assert(!film_glitch_valid(&s));
        film_glitch_defaults(&s);
    }
    assert(film_glitch_stops(FILM_GLITCH_SORT_AMOUNT) && !film_glitch_stops(FILM_GLITCH_MODE) && !film_glitch_stops(FILM_GLITCH_DRAG_DIRECTION));
    assert(!film_glitch_valid(0));
}

/* Sort mode is film_sort's own render. */
static void test_sort(void)
{
    enum { W = 320, H = 240 };
    static unsigned char a[W * 2 * H], b[W * 2 * H];
    film_glitch_settings s = mode(FILM_GLITCH_SORT);
    film_sort_settings ss = {FILM_SORT_DOWN, FILM_SORT_BRIGHTNESS, FILM_SORT_HIGHLIGHTS, 1, 2};
    size_t n = film_sort_work_size(W, H);
    void *work = malloc(n);
    make_frame(a, W, H, W * 2); memcpy(b, a, sizeof(a));
    assert(render(a, W, H, W * 2, &s, 5) == 0);
    assert(film_sort_render(b, W, H, W * 2, &ss, 5, work, n, 0) == 0);
    assert(!memcmp(a, b, sizeof(a)));
    free(work);
}

/* Bitcrush: lumas only at their levels' middles, colour on its steps (or
 * none); Off wrap keeps the order of tones. */
static void test_bitcrush(void)
{
    enum { W = 320, H = 240 };
    static unsigned char a[W * 2 * H];
    unsigned lv, col, i;
    for (lv = 0; lv < 4; lv++)
        for (col = 0; col < 4; col++) {
            film_glitch_settings s = mode(FILM_GLITCH_BITCRUSH);
            unsigned step = 256u >> (5 - lv);
            s.v[FILM_GLITCH_CRUSH_LEVELS] = (unsigned char)lv; s.v[FILM_GLITCH_CRUSH_COLOUR] = (unsigned char)col;
            s.v[FILM_GLITCH_CRUSH_WRAP] = 0;
            make_frame(a, W, H, W * 2);
            assert(render(a, W, H, W * 2, &s, 1) == 0);
            for (i = 0; i < sizeof(a); i += 4) {
                assert(a[i + 1] % step == step / 2 && a[i + 3] % step == step / 2);
                if (col == 3) assert(!a[i] && !a[i + 2]);
                if (col == 2) assert((signed char)a[i] % 64 == 0 && (signed char)a[i + 2] % 64 == 0);
            }
        }
}

/* Split: every luma where it was; the colour moved (Across: U right, V left). */
static void test_split(void)
{
    enum { W = 640, H = 480 };
    static unsigned char a[W * 2 * H], b[W * 2 * H];
    unsigned dir, i;
    for (dir = 0; dir < 3; dir++) {
        film_glitch_settings s = mode(FILM_GLITCH_SPLIT);
        s.v[FILM_GLITCH_SPLIT_DIRECTION] = (unsigned char)dir;
        make_frame(a, W, H, W * 2); memcpy(b, a, sizeof(a));
        assert(render(b, W, H, W * 2, &s, 1) == 0);
        for (i = 0; i < sizeof(a); i += 4) assert(a[i + 1] == b[i + 1] && a[i + 3] == b[i + 3]);
        assert(memcmp(a, b, sizeof(a)));
        if (dir == 0) {
            /* U at pair p is the old U from a few pairs to the left; V from the right. */
            unsigned y = 100, p = 100, d, found = 0;
            for (d = 1; d < 20 && !found; d++)
                found = b[y * W * 2 + 4 * p] == a[y * W * 2 + 4 * (p - d)] && b[y * W * 2 + 4 * p + 2] == a[y * W * 2 + 4 * (p + d) + 2];
            assert(found);
        }
    }
}

/* Drag with Full length down from the middle: in every dragged band the
 * rows below the start are the start row. Some columns change, some don't. */
static void test_drag(void)
{
    enum { W = 640, H = 480 };
    static unsigned char a[W * 2 * H], b[W * 2 * H];
    film_glitch_settings s = mode(FILM_GLITCH_DRAG);
    unsigned p, changed = 0, kept = 0;
    s.v[FILM_GLITCH_DRAG_DIRECTION] = 0; s.v[FILM_GLITCH_DRAG_LENGTH] = 3; s.v[FILM_GLITCH_DRAG_START] = 0;
    make_frame(a, W, H, W * 2); memcpy(b, a, sizeof(a));
    assert(render(b, W, H, W * 2, &s, 3) == 0);
    for (p = 0; p < W / 2; p++) {
        const unsigned *bot = (const unsigned *)(const void *)(b + (H - 1) * W * 2) + p, *mid = (const unsigned *)(const void *)(b + (H - 2) * W * 2) + p;
        const unsigned *orig = (const unsigned *)(const void *)(a + (H - 1) * W * 2) + p;
        if (*bot != *orig) { assert(*bot == *mid); changed++; } else kept++;
    }
    assert(changed > 10 && kept > 10);
    /* The top quarter is never touched by a drag down from the middle. */
    assert(!memcmp(a, b, (size_t)W * 2 * H / 4));
}

/* Every mode and setting: the same seed gives the same frame, nothing past
 * a row is written, at several sizes; another seed changes Blocks and Drag. */
static void test_all(unsigned w, unsigned h, unsigned stride)
{
    size_t bytes = (size_t)stride * h;
    unsigned char *a = malloc(bytes), *b = malloc(bytes), *c = malloc(bytes);
    unsigned m, f, v, y, x;
    make_frame(a, w, h, stride);
    for (m = 0; m < FILM_GLITCH_MODES; m++)
        for (f = 1; f < FILM_GLITCH_FIELDS; f++) {
            if (film_glitch_field_mode(f) != m) continue;
            for (v = 0; v < film_glitch_values(f); v++) {
                film_glitch_settings s = mode(m);
                s.v[f] = (unsigned char)v;
                memcpy(b, a, bytes); memcpy(c, a, bytes);
                assert(render(b, w, h, stride, &s, 21) == 0);
                assert(render(c, w, h, stride, &s, 21) == 0);
                assert(!memcmp(b, c, bytes));
                for (y = 0; y < h; y++)
                    for (x = w * 2; x < stride; x++) assert(b[(size_t)y * stride + x] == 0xee);
                if (w >= 320 && (m == FILM_GLITCH_BLOCKS || m == FILM_GLITCH_DRAG) && v == 0) {
                    assert(memcmp(a, b, bytes));
                    memcpy(c, a, bytes);
                    assert(render(c, w, h, stride, &s, 22) == 0);
                    assert(memcmp(b, c, bytes));
                }
            }
        }
    free(a); free(b); free(c);
}

static void test_arguments(void)
{
    enum { W = 64, H = 16 };
    static unsigned frame[W * H / 2 + 1];
    unsigned char *f = (unsigned char *)frame;
    film_glitch_settings s = mode(FILM_GLITCH_BLOCKS), bad = s;
    bad.v[FILM_GLITCH_BLOCK_SIZE] = 3;
    assert(film_glitch_render(f, W, H, W * 2, &s, 1, 0, 0, 0) == 0);          /* no workspace needed but for Sort */
    assert(film_glitch_render(f, W, H, W * 2, &bad, 1, 0, 0, 0) == -1);
    assert(film_glitch_render(f, W - 1, H, W * 2, &s, 1, 0, 0, 0) == -1);
    assert(film_glitch_render(f, W, H, W * 2 + 2, &s, 1, 0, 0, 0) == -1);
    assert(film_glitch_render(f + 2, W, H, W * 2, &s, 1, 0, 0, 0) == -1);
    assert(film_glitch_render(0, W, H, W * 2, &s, 1, 0, 0, 0) == -1);
    s = mode(FILM_GLITCH_SORT);
    assert(film_glitch_render(f, W, H, W * 2, &s, 1, 0, 0, 0) == -1);          /* Sort without its workspace */
}

int main(void)
{
    test_rows();
    test_arguments();
    test_sort();
    test_bitcrush();
    test_split();
    test_drag();
    test_all(3648, 2736, 7296);
    test_all(1600, 1200, 3208);
    test_all(642, 482, 1288);
    test_all(64, 16, 128);
    printf("film_glitch: all tests passed\n");
    return 0;
}
