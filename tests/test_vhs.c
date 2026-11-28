/* SPDX-License-Identifier: GPL-2.0-or-later */
/* VHS kernels (camera/film_vhs.c): names and the date line; every frame
 * size the camera makes (L, M1, M2, S) and the extremes; the same seed
 * the same picture and another seed another one; a flat grey stays near
 * grey (the tone curve, no colour cast beyond the Colour row's own); the
 * display only changes its corners; worse tape is noisier; bad arguments.
 * Run under AddressSanitizer with the workspace allocated to its exact
 * size, the frame with a guard past each row. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "film_vhs.h"

static void make_frame(unsigned char *f, unsigned w, unsigned h, unsigned stride)
{
    unsigned x, y, r = w * 31u + h;
    for (y = 0; y < h; y++) {
        memset(f + (size_t)y * stride, 0xee, stride);
        for (x = 0; x < w; x += 2) {
            unsigned char *p = f + (size_t)y * stride + 2 * x;
            int Y = (int)((x * 255 / w + y * 64 / h) % 256);
            r = r * 1664525u + 1013904223u;
            if (((x / 64) + (y / 48)) & 1) Y = 255 - Y;            /* edges for the peaking */
            p[0] = (unsigned char)(signed char)((int)(x * 100 / w) - 50);
            p[2] = (unsigned char)(signed char)((int)(y * 80 / h) - 40 + (int)(r >> 29));
            p[1] = (unsigned char)Y; p[3] = (unsigned char)(Y ^ 1);
        }
    }
}
static int render(unsigned char *f, unsigned w, unsigned h, unsigned stride, const film_vhs_settings *s,
                  const film_vhs_date *d, unsigned seed)
{
    size_t n = film_vhs_work_size();
    void *work = malloc(n);
    int rc;
    assert(work);
    rc = film_vhs_render(f, w, h, stride, s, d, seed, work, n, 0);
    free(work);
    return rc;
}
static const film_vhs_date nov12 = {2026, 11, 12, 15, 42};

static void test_names(void)
{
    char t[2][16];
    film_vhs_settings s = {0, 0, 0, 0, 0};
    film_vhs_date d = {2026, 11, 3, 0, 5};
    assert(!strcmp(film_vhs_tape_name(FILM_VHS_CHEWED), "Chewed"));
    assert(!strcmp(film_vhs_speed_name(2), "EP"));
    assert(!strcmp(film_vhs_colour_name(FILM_VHS_FADED), "Faded"));
    assert(!strcmp(film_vhs_display_name(FILM_VHS_DISPLAY_TIME), "Date + time"));
    assert(!strcmp(film_vhs_display_name(5), "?"));
    assert(!strcmp(film_vhs_style_name(FILM_VHS_STYLE_US_SHORT), "US short"));
    assert(film_vhs_valid(&s));
    s.display = FILM_VHS_DISPLAYS; assert(!film_vhs_valid(&s)); s.display = 0;
    s.style = FILM_VHS_STYLES; assert(!film_vhs_valid(&s)); s.style = 0;
    s.tape = FILM_VHS_TAPES; assert(!film_vhs_valid(&s));
    assert(!film_vhs_valid(0));
    /* The camcorders' own: Sony "JUL. 4 1991", JVC "DEC 25.96", Europe "25.12.1996". */
    assert(film_vhs_date_lines(&nov12, FILM_VHS_STYLE_US, 0, t) == 1 && !strcmp(t[0], "NOV. 12 2026"));
    assert(film_vhs_date_lines(&nov12, FILM_VHS_STYLE_US_SHORT, 0, t) == 1 && !strcmp(t[0], "NOV 12.26"));
    assert(film_vhs_date_lines(&nov12, FILM_VHS_STYLE_EUROPE, 0, t) == 1 && !strcmp(t[0], "12.11.2026"));
    assert(film_vhs_date_lines(&d, FILM_VHS_STYLE_US, 0, t) == 1 && !strcmp(t[0], "NOV. 3 2026"));
    assert(film_vhs_date_lines(&d, FILM_VHS_STYLE_US_SHORT, 0, t) == 1 && !strcmp(t[0], "NOV 3.26"));
    assert(film_vhs_date_lines(&d, FILM_VHS_STYLE_EUROPE, 0, t) == 1 && !strcmp(t[0], "03.11.2026"));
    /* The time above: 12-hour with AM/PM first in the US styles, 24-hour in Europe. */
    assert(film_vhs_date_lines(&nov12, FILM_VHS_STYLE_US, 1, t) == 2 && !strcmp(t[0], "PM 3:42") && !strcmp(t[1], "NOV. 12 2026"));
    assert(film_vhs_date_lines(&d, FILM_VHS_STYLE_US_SHORT, 1, t) == 2 && !strcmp(t[0], "AM 12:05"));
    assert(film_vhs_date_lines(&nov12, FILM_VHS_STYLE_EUROPE, 1, t) == 2 && !strcmp(t[0], "15:42"));
    d.hour = 12; assert(film_vhs_date_lines(&d, FILM_VHS_STYLE_US, 1, t) == 2 && !strcmp(t[0], "PM 12:05"));
    d.hour = 24; assert(film_vhs_date_lines(&d, FILM_VHS_STYLE_US, 1, t) == 1);   /* no time known: the date alone */
    d.month = 1; d.day = 31; d.year = 1999; assert(film_vhs_date_lines(&d, FILM_VHS_STYLE_US_SHORT, 0, t) == 1 && !strcmp(t[0], "JAN 31.99"));
    d.month = 0; assert(!film_vhs_date_lines(&d, 0, 1, t));
    d.month = 13; assert(!film_vhs_date_lines(&d, 0, 1, t));
    d.month = 5; d.day = 0; assert(!film_vhs_date_lines(&d, 0, 1, t));
    assert(!film_vhs_date_lines(0, 0, 0, t));
}

/* Every size: runs, writes only the row, is the same for the same seed. */
static void test_sizes(void)
{
    static const unsigned sizes[][3] = {{3648, 2736, 7296}, {2816, 2112, 5632}, {1600, 1200, 3200}, {640, 480, 1280},
                                        {642, 482, 1288}, {4096, 4096, 8192}, {1002, 777, 2008}};
    unsigned i, t;
    for (i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        unsigned w = sizes[i][0], h = sizes[i][1], stride = sizes[i][2], y, x;
        size_t bytes = (size_t)stride * h;
        unsigned char *a = malloc(bytes), *b = malloc(bytes), *c = malloc(bytes);
        make_frame(a, w, h, stride);
        for (t = 0; t < FILM_VHS_TAPES; t++) {
            film_vhs_settings s = {(unsigned char)t, (unsigned char)t, (unsigned char)t, (unsigned char)(t + 2), (unsigned char)t};
            memcpy(b, a, bytes); memcpy(c, a, bytes);
            assert(render(b, w, h, stride, &s, &nov12, 5) == 0);
            assert(render(c, w, h, stride, &s, &nov12, 5) == 0);
            assert(!memcmp(b, c, bytes));
            assert(memcmp(a, b, bytes));
            for (y = 0; y < h; y++)
                for (x = w * 2; x < stride; x++) assert(b[(size_t)y * stride + x] == 0xee);
            if (t == FILM_VHS_WORN) {
                memcpy(c, a, bytes);
                assert(render(c, w, h, stride, &s, &nov12, 6) == 0);
                assert(memcmp(b, c, bytes));
            }
        }
        free(a); free(b); free(c);
    }
}

/* Flat mid grey through a good tape: still grey, a little lifted, noise
 * small; the Natural colour's cast is a few levels at most. */
static void test_grey(void)
{
    enum { W = 1600, H = 1200 };
    unsigned char *f = malloc((size_t)W * 2 * H);
    film_vhs_settings s = {FILM_VHS_GOOD, 0, FILM_VHS_NATURAL, FILM_VHS_DISPLAY_OFF, 0};
    unsigned x, y;
    double sum = 0, sq = 0, us = 0, vs = 0;
    long n = 0;
    for (x = 0; x < (unsigned)W * 2 * H; x += 4) { f[x] = 0; f[x + 1] = 128; f[x + 2] = 0; f[x + 3] = 128; }
    assert(render(f, W, H, W * 2, &s, &nov12, 9) == 0);
    for (y = 100; y < H - 100; y++)                       /* clear of the head-switching lines */
        for (x = 0; x < W * 2; x += 4) {
            unsigned char *p = f + (size_t)y * W * 2 + x;
            sum += p[1]; sq += (double)p[1] * p[1]; us += (signed char)p[0]; vs += (signed char)p[2]; n++;
        }
    sum /= n; sq = sq / n - sum * sum; us /= n; vs /= n;
    assert(sum > 118 && sum < 135);                       /* 18 + 0.86 x 128 = 128, less a little between the lines */
    assert(sq < 25);                                      /* noise: a few levels */
    assert(us > -6 && us < 2 && vs > -1 && vs < 6);
    free(f);
}

/* The display: with the same seed, PLAY and the date with its time differ
 * from Off only near the top-left and bottom-right corners (the date is
 * recorded into the tape, so its softening and colour reach a little past
 * its cells). */
static void test_display(void)
{
    enum { W = 1600, H = 1200 };
    size_t bytes = (size_t)W * 2 * H;
    unsigned char *a = malloc(bytes), *b = malloc(bytes), *c = malloc(bytes);
    film_vhs_settings off = {FILM_VHS_WORN, 0, 0, FILM_VHS_DISPLAY_OFF, 0}, on = off;
    unsigned x, y, d, changed;
    make_frame(a, W, H, W * 2);
    memcpy(b, a, bytes);
    assert(render(b, W, H, W * 2, &off, &nov12, 3) == 0);
    for (d = FILM_VHS_DISPLAY_PLAY; d < FILM_VHS_DISPLAYS; d++) {
        unsigned tl = 0, br = 0;
        on.display = (unsigned char)d;
        memcpy(c, a, bytes);
        assert(render(c, W, H, W * 2, &on, &nov12, 3) == 0);
        changed = 0;
        for (y = 0; y < H; y++)
            for (x = 0; x < W * 2; x++)
                if (b[(size_t)y * W * 2 + x] != c[(size_t)y * W * 2 + x]) {
                    unsigned px = x / 2;
                    int top_left = px < W * 3 / 10 && y < H / 5, bottom_right = px > W / 3 && y > H * 3 / 5;
                    assert(top_left || bottom_right);
                    tl += (unsigned)top_left; br += (unsigned)bottom_right; changed++;
                }
        assert(changed > 1000);
        assert((tl > 0) == (d == FILM_VHS_DISPLAY_PLAY || d == FILM_VHS_DISPLAY_BOTH));
        assert((br > 0) == (d != FILM_VHS_DISPLAY_PLAY));
    }
    /* No date known: Date shows nothing. */
    {
        film_vhs_date none = {0, 0, 0, 0, 0};
        on.display = FILM_VHS_DISPLAY_TIME;
        memcpy(c, a, bytes);
        assert(render(c, W, H, W * 2, &on, &none, 3) == 0);
        assert(!memcmp(b, c, bytes));
    }
    free(a); free(b); free(c);
}

/* Worse tape, more noise: the spread of a flat grey grows with wear. */
static double grey_spread(unsigned tape)
{
    enum { W = 1600, H = 1200 };
    unsigned char *f = malloc((size_t)W * 2 * H);
    film_vhs_settings s = {(unsigned char)tape, 0, 0, 0, 0};
    unsigned x, y;
    double sum = 0, sq = 0;
    long n = 0;
    for (x = 0; x < (unsigned)W * 2 * H; x += 4) { f[x] = 0; f[x + 1] = 100; f[x + 2] = 0; f[x + 3] = 100; }
    assert(render(f, W, H, W * 2, &s, &nov12, 4) == 0);
    for (y = 0; y < H * 5 / 10; y++)
        for (x = 1; x < W * 2; x += 2) { sum += f[(size_t)y * W * 2 + x]; sq += (double)f[(size_t)y * W * 2 + x] * f[(size_t)y * W * 2 + x]; n++; }
    free(f);
    sum /= n;
    return sq / n - sum * sum;
}
static void test_wear(void)
{
    double g = grey_spread(FILM_VHS_GOOD), w = grey_spread(FILM_VHS_WORN), c = grey_spread(FILM_VHS_CHEWED);
    assert(g < w && w < c);
}

static unsigned progress_last, progress_calls;
static void progress(unsigned done, unsigned total)
{
    assert(done <= total && done >= progress_last);
    progress_last = done; progress_calls++;
}
static void test_arguments(void)
{
    enum { W = 640, H = 480 };
    static unsigned frame[W * H / 2 + 1];
    unsigned char *f = (unsigned char *)frame;
    film_vhs_settings s = {0, 0, 0, 0, 0}, bad = {0, 3, 0, 0, 0};
    size_t n = film_vhs_work_size();
    void *work = malloc(n + 8);
    assert(film_vhs_render(f, W, H, W * 2, &s, &nov12, 1, work, n, 0) == 0);
    assert(film_vhs_render(f, W, H, W * 2, &s, 0, 1, work, n, 0) == 0);        /* no date: none shown */
    assert(film_vhs_render(f, W, H, W * 2, &s, &nov12, 1, work, n - 1, 0) == -1);
    assert(film_vhs_render(f, W, H, W * 2, &bad, &nov12, 1, work, n, 0) == -1);
    assert(film_vhs_render(f, W - 2, H, W * 2, &s, &nov12, 1, work, n, 0) == -1);
    assert(film_vhs_render(f, W, H - 1, W * 2, &s, &nov12, 1, work, n, 0) == -1);
    assert(film_vhs_render(f, W + 1, H, W * 2 + 4, &s, &nov12, 1, work, n, 0) == -1);
    assert(film_vhs_render(f, W, H, W * 2 + 2, &s, &nov12, 1, work, n, 0) == -1);
    assert(film_vhs_render(f + 2, W, H, W * 2, &s, &nov12, 1, work, n, 0) == -1);
    assert(film_vhs_render(f, W, H, W * 2, &s, &nov12, 1, (char *)work + 1, n, 0) == -1);
    assert(film_vhs_render(0, W, H, W * 2, &s, &nov12, 1, work, n, 0) == -1);
    assert(film_vhs_render(f, 4098, H, 8196, &s, &nov12, 1, work, n, 0) == -1);
    progress_last = progress_calls = 0;
    assert(film_vhs_render(f, W, H, W * 2, &s, &nov12, 1, work, n, progress) == 0);
    assert(progress_calls > 4 && progress_last == H);
    free(work);
}

int main(void)
{
    test_names();
    test_arguments();
    test_grey();
    test_display();
    test_wear();
    test_sizes();
    printf("film_vhs: all tests passed\n");
    return 0;
}
