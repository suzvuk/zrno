/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Sort kernels (camera/film_sort.c): every pair is kept, only moved; the
 * pairs out of range stay where they were; each run comes out sorted the
 * way the direction says; Edges sorts across smooth tones; the hue key's
 * order of colours; seeds; frame sizes whose columns do not fill the last
 * strip, a stride wider than the row, and bad arguments. Run under
 * AddressSanitizer with the workspace allocated to its exact size. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "film_sort.h"

/* A test frame: diagonal luma waves, chroma varying slowly, so there are
 * runs of every length in every range. */
static void make_frame(unsigned char *f, unsigned w, unsigned h, unsigned stride, unsigned seed)
{
    unsigned x, y, r = seed * 747796405u + 1u;
    for (y = 0; y < h; y++) {
        memset(f + (size_t)y * stride, 0xee, stride);           /* the padding past the row */
        for (x = 0; x < w; x += 2) {
            unsigned char *p = f + (size_t)y * stride + 2 * x;
            int t = (int)((x * 3 + y * 5) % 512), Y = t < 256 ? t : 511 - t;
            r = r * 1664525u + 1013904223u;
            Y += (int)(r >> 28) - 8;
            if (Y < 0) Y = 0;
            if (Y > 255) Y = 255;
            p[0] = (unsigned char)(signed char)((int)((x / 7 + y / 3) % 200) - 100 + (int)((r >> 20) & 15u) - 8);
            p[2] = (unsigned char)(signed char)((int)((x / 5 + y / 11) % 180) - 90 + (int)((r >> 12) & 15u) - 8);
            p[1] = (unsigned char)Y;
            p[3] = (unsigned char)(Y > 3 ? Y - 3 : Y + 3);
        }
    }
}

static unsigned pair_at(const unsigned char *f, unsigned stride, unsigned px, unsigned y)
{
    const unsigned char *p = f + (size_t)y * stride + 4 * px;
    return (unsigned)p[0] | (unsigned)p[1] << 8 | (unsigned)p[2] << 16 | (unsigned)p[3] << 24;
}
static unsigned bright(unsigned x) { return (((x >> 8) & 255u) + (x >> 24)) >> 1; }
static unsigned key_of(unsigned key, unsigned x)
{
    return film_sort_key(key, (x >> 8) & 255u, x >> 24, (signed char)(x & 255u), (signed char)((x >> 16) & 255u));
}
/* The pair with its lumas in order: what a row's sort may change. */
static unsigned canon(unsigned x)
{
    unsigned y0 = (x >> 8) & 255u, y1 = x >> 24;
    return y0 <= y1 ? x : (x & 0x00ff00ffu) | y1 << 8 | y0 << 24;
}
static int cmp(const void *a, const void *b)
{
    unsigned x = *(const unsigned *)a, y = *(const unsigned *)b;
    return x < y ? -1 : x > y;
}

static int render(unsigned char *f, unsigned w, unsigned h, unsigned stride, const film_sort_settings *s, unsigned seed)
{
    size_t n = film_sort_work_size(w, h);
    void *work = malloc(n);
    int rc;
    assert(work);
    rc = film_sort_render(f, w, h, stride, s, seed, work, n, 0);
    free(work);
    return rc;
}

/* Each line keeps its pairs (rows: lumas within a pair may swap); the
 * padding past each row is never written. */
static void check_kept(const unsigned char *a, const unsigned char *b, unsigned w, unsigned h, unsigned stride, int rows)
{
    unsigned pairs = w / 2, n = rows ? pairs : h, lines = rows ? h : pairs, i, l;
    unsigned *x = malloc(4 * n), *y = malloc(4 * n);
    for (l = 0; l < lines; l++) {
        for (i = 0; i < n; i++) {
            unsigned px = rows ? i : l, py = rows ? l : i;
            x[i] = canon(pair_at(a, stride, px, py));
            y[i] = canon(pair_at(b, stride, px, py));
        }
        qsort(x, n, 4, cmp); qsort(y, n, 4, cmp);
        assert(!memcmp(x, y, 4 * n));
    }
    for (l = 0; l < h; l++)
        for (i = w * 2; i < stride; i++) assert(b[(size_t)l * stride + i] == 0xee);
    free(x); free(y);
}

/* Full length: out-of-range pairs stay put and each in-range run is
 * sorted by the key, rising along the direction. */
static void check_runs(const unsigned char *a, const unsigned char *b, unsigned w, unsigned h, unsigned stride,
                       const film_sort_settings *s)
{
    int rows = s->direction <= FILM_SORT_LEFT, desc = s->direction == FILM_SORT_LEFT || s->direction == FILM_SORT_UP;
    unsigned pairs = w / 2, n = rows ? pairs : h, lines = rows ? h : pairs, i, l, runs = 0;
    for (l = 0; l < lines; l++)
        for (i = 0; i < n; i++) {
            unsigned px = rows ? i : l, py = rows ? l : i, before = pair_at(a, stride, px, py), after = pair_at(b, stride, px, py);
            int in = film_sort_in_range(s->range, s->amount, bright(before));
            assert(in == film_sort_in_range(s->range, s->amount, bright(after)));
            if (!in) { assert(before == after); continue; }
            if (i) {
                unsigned qx = rows ? i - 1 : l, qy = rows ? l : i - 1, prev = pair_at(b, stride, qx, qy);
                if (film_sort_in_range(s->range, s->amount, bright(pair_at(a, stride, qx, qy)))) {
                    unsigned k0 = key_of(s->key, prev), k1 = key_of(s->key, after);
                    assert(desc ? k0 >= k1 : k0 <= k1);
                    runs++;
                }
            }
            if (rows) {
                /* Only a run of two or more is sorted. */
                unsigned y0 = (after >> 8) & 255u, y1 = after >> 24;
                int prev_in = i && film_sort_in_range(s->range, s->amount, bright(pair_at(a, stride, i - 1, l)));
                int next_in = i + 1 < n && film_sort_in_range(s->range, s->amount, bright(pair_at(a, stride, i + 1, l)));
                if (prev_in || next_in) assert(desc ? y0 >= y1 : y0 <= y1);
            }
        }
    assert(runs > 0);
}

static void test_names(void)
{
    film_sort_settings s = {0, 0, 0, 0, 0};
    assert(!strcmp(film_sort_direction_name(FILM_SORT_UP), "Up"));
    assert(!strcmp(film_sort_key_name(FILM_SORT_HUE), "Hue"));
    assert(!strcmp(film_sort_range_name(FILM_SORT_EDGES), "Edges"));
    assert(!strcmp(film_sort_amount_name(3), "Max"));
    assert(!strcmp(film_sort_length_name(3), "Full"));
    assert(!strcmp(film_sort_length_name(4), "?"));
    assert(film_sort_valid(&s));
    s.length = FILM_SORT_LENGTHS; assert(!film_sort_valid(&s)); s.length = 0;
    s.key = FILM_SORT_KEYS; assert(!film_sort_valid(&s));
    assert(!film_sort_valid(0));
    /* Each amount takes in more tones than the one before. */
    for (unsigned r = 0; r < FILM_SORT_EDGES; r++) {
        unsigned last = 0;
        for (unsigned a = 0; a < FILM_SORT_AMOUNTS; a++) {
            unsigned b, count = 0;
            for (b = 0; b < 256; b++) count += (unsigned)film_sort_in_range(r, a, b);
            assert(count > last);
            last = count;
        }
    }
}

/* Hue: red, yellow, green, cyan, blue and magenta in order round the
 * circle from 0 (BT.601 U, V of each, scaled to 112). */
static void test_hue(void)
{
    static const int uv[6][2] = {{-38, 112}, {-112, 18}, {-74, -94}, {38, -112}, {112, -18}, {74, 94}};
    unsigned last = 0, i;
    for (i = 0; i < 6; i++) {
        unsigned hk = film_sort_key(FILM_SORT_HUE, 128, 128, uv[i][0], uv[i][1]), want = i * 256 / 6;
        int d = (int)hk - (int)want;
        if (d > 128) d -= 256;
        if (d < -128) d += 256;
        assert(d >= -12 && d <= 12);
        assert(!i || ((hk - last) & 255u) - 1u < 127u);   /* onward round the circle */
        last = hk;
    }
    assert(film_sort_key(FILM_SORT_SATURATION, 128, 128, 0, 0) == 0);
    assert(film_sort_key(FILM_SORT_SATURATION, 128, 128, 100, 0) > film_sort_key(FILM_SORT_SATURATION, 128, 128, 40, 30));
    assert(film_sort_key(FILM_SORT_SATURATION, 0, 0, -128, -128) <= 255);
    assert(film_sort_key(FILM_SORT_BRIGHTNESS, 10, 21, 5, 5) == 15);
}

static void test_frame(unsigned w, unsigned h, unsigned stride)
{
    size_t bytes = (size_t)stride * h;
    unsigned char *a = malloc(bytes), *b = malloc(bytes), *c = malloc(bytes);
    unsigned dir, key, range, amount, length;
    make_frame(a, w, h, stride, w ^ h);
    for (dir = 0; dir < FILM_SORT_DIRECTIONS; dir++)
        for (key = 0; key < FILM_SORT_KEYS; key++)
            for (range = 0; range < FILM_SORT_RANGES; range++) {
                film_sort_settings s = {(unsigned char)dir, (unsigned char)key, (unsigned char)range, 1, 3};
                memcpy(b, a, bytes);
                assert(render(b, w, h, stride, &s, 7) == 0);
                check_kept(a, b, w, h, stride, dir <= FILM_SORT_LEFT);
                if (w >= 64) assert(memcmp(a, b, bytes));
                if (w >= 64 && range != FILM_SORT_EDGES) check_runs(a, b, w, h, stride, &s);
            }
    /* Every amount and length, rows and columns: pairs kept, the same
     * seed the same picture, another seed another one (where lengths vary). */
    for (amount = 0; amount < FILM_SORT_AMOUNTS; amount++)
        for (length = 0; length < FILM_SORT_LENGTHS; length++)
            for (dir = 0; dir < FILM_SORT_DIRECTIONS; dir += 2) {
                film_sort_settings s = {(unsigned char)dir, 0, FILM_SORT_EDGES, (unsigned char)amount, (unsigned char)length};
                memcpy(b, a, bytes); memcpy(c, a, bytes);
                assert(render(b, w, h, stride, &s, 11) == 0);
                assert(render(c, w, h, stride, &s, 11) == 0);
                assert(!memcmp(b, c, bytes));
                check_kept(a, b, w, h, stride, dir <= FILM_SORT_LEFT);
                if (w >= 64 && length == 0 && amount == 3) {   /* Short: runs end by length, not by the frame */
                    memcpy(c, a, bytes);
                    assert(render(c, w, h, stride, &s, 12) == 0);
                    assert(memcmp(b, c, bytes));
                }
            }
    free(a); free(b); free(c);
}

/* Edges over a smooth ramp: no step is large, so with Full length each
 * row is one run and comes out sorted end to end. Right and Left are
 * mirror images of the order. */
static void test_edges(void)
{
    enum { W = 320, H = 8 };
    unsigned char f[W * 2 * H], g[W * 2 * H];
    unsigned x, y;
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x += 2) {
            unsigned char *p = f + y * W * 2 + 2 * x;     /* a triangle: up, then down, in steps of 1 */
            p[0] = (unsigned char)x; p[2] = (unsigned char)y; p[1] = p[3] = (unsigned char)(x < W / 2 ? x / 2 : (W - x) / 2);
        }
    {
        film_sort_settings s = {FILM_SORT_RIGHT, 0, FILM_SORT_EDGES, 0, 3};
        memcpy(g, f, sizeof(f));
        assert(render(g, W, H, W * 2, &s, 1) == 0);
        for (y = 0; y < H; y++)
            for (x = 1; x < W / 2; x++) assert(bright(pair_at(g, W * 2, x - 1, y)) <= bright(pair_at(g, W * 2, x, y)));
        s.direction = FILM_SORT_LEFT;
        memcpy(g, f, sizeof(f));
        assert(render(g, W, H, W * 2, &s, 1) == 0);
        for (y = 0; y < H; y++)
            for (x = 1; x < W / 2; x++) assert(bright(pair_at(g, W * 2, x - 1, y)) >= bright(pair_at(g, W * 2, x, y)));
    }
    /* A hard step stops a run: two flat halves stay as they are. */
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x += 2) {
            unsigned char *p = f + y * W * 2 + 2 * x;
            p[0] = (unsigned char)x; p[2] = 0; p[1] = p[3] = x < W / 2 ? 200 : 20;
        }
    {
        film_sort_settings s = {FILM_SORT_RIGHT, 0, FILM_SORT_EDGES, 3, 3};
        memcpy(g, f, sizeof(f));
        assert(render(g, W, H, W * 2, &s, 1) == 0);
        assert(!memcmp(f, g, sizeof(f)));
    }
}

static unsigned progress_calls, progress_last;
static void progress(unsigned done, unsigned total)
{
    assert(done <= total && done >= progress_last);
    progress_last = done; progress_calls++;
}
static void test_arguments(void)
{
    enum { W = 64, H = 16 };
    static unsigned frame[W * H / 2];
    unsigned char *f = (unsigned char *)frame;
    film_sort_settings s = {FILM_SORT_DOWN, 0, 0, 0, 0}, bad = {0, 0, 0, 9, 0};
    size_t n = film_sort_work_size(W, H);
    void *work = malloc(n + 8);
    assert(film_sort_render(f, W, H, W * 2, &s, 1, work, n, 0) == 0);
    assert(film_sort_render(f, W, H, W * 2, &s, 1, work, n - 1, 0) == -1);
    assert(film_sort_render(f, W, H, W * 2, &bad, 1, work, n, 0) == -1);
    assert(film_sort_render(f, W - 1, H, W * 2, &s, 1, work, n, 0) == -1);
    assert(film_sort_render(f, W, H, W * 2 - 4, &s, 1, work, n, 0) == -1);
    assert(film_sort_render(f, W, H, W * 2 + 2, &s, 1, work, n, 0) == -1);
    assert(film_sort_render(f + 2, W, H, W * 2, &s, 1, work, n, 0) == -1);
    assert(film_sort_render(f, W, H, W * 2, &s, 1, (char *)work + 1, n, 0) == -1);
    assert(film_sort_render(0, W, H, W * 2, &s, 1, work, n, 0) == -1);
    assert(film_sort_render(f, W, 0, W * 2, &s, 1, work, n, 0) == -1);
    progress_calls = progress_last = 0;
    assert(film_sort_render(f, W, H, W * 2, &s, 1, work, n, progress) == 0);
    assert(progress_calls && progress_last == H);
    free(work);
}

int main(void)
{
    test_names();
    test_hue();
    test_edges();
    test_arguments();
    test_frame(320, 240, 640);
    test_frame(1820, 64, 3640);         /* 910 pairs: the last column strip is 6 wide */
    test_frame(150, 100, 320);          /* a stride wider than the row */
    test_frame(2, 3, 4);                /* one pair */
    printf("film_sort: all tests passed\n");
    return 0;
}
