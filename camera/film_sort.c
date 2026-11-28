/* SPDX-License-Identifier: GPL-2.0-or-later */
/* GPL-2.0-or-later. Sort: pixel sorting (see film_sort.h).
 *
 * A line (a row of pairs, or a column of them) is cut into runs: pairs
 * whose brightness is in the range, next to each other, and no longer than
 * the streak length (which varies by half either way, so streaks end
 * raggedly as in the classic look). Edges takes every pair and cuts where
 * the brightness jumps by more than the amount allows. Each run is sorted
 * by its key, stably, so equal keys keep their order and a shot comes out
 * the same on the camera and in the browser.
 *
 * Short runs (most of them in Short and with Low) use an insertion sort;
 * longer ones a counting sort over the 256 keys, which costs a few
 * instructions a pair whatever the run's length. The camera's frame is
 * uncached memory (unless FRAMECACHE.TXT is set), so each pair is read from
 * it once and written once: a row is copied into the workspace, sorted
 * there and copied back; columns are gathered eight pairs (32 bytes, one
 * cache line) wide, so every line a cached frame loads is used whole. */
#include "film_sort.h"

static const char *pick(const char *const *n, unsigned count, unsigned v) { return v < count ? n[v] : "?"; }
const char *film_sort_direction_name(unsigned v)
{
    static const char *const n[FILM_SORT_DIRECTIONS] = {"Right", "Left", "Down", "Up"};
    return pick(n, FILM_SORT_DIRECTIONS, v);
}
const char *film_sort_key_name(unsigned v)
{
    static const char *const n[FILM_SORT_KEYS] = {"Brightness", "Hue", "Saturation"};
    return pick(n, FILM_SORT_KEYS, v);
}
const char *film_sort_range_name(unsigned v)
{
    static const char *const n[FILM_SORT_RANGES] = {"Highlights", "Shadows", "Midtones", "Edges"};
    return pick(n, FILM_SORT_RANGES, v);
}
const char *film_sort_amount_name(unsigned v)
{
    static const char *const n[FILM_SORT_AMOUNTS] = {"Low", "Mid", "High", "Max"};
    return pick(n, FILM_SORT_AMOUNTS, v);
}
const char *film_sort_length_name(unsigned v)
{
    static const char *const n[FILM_SORT_LENGTHS] = {"Short", "Medium", "Long", "Full"};
    return pick(n, FILM_SORT_LENGTHS, v);
}
int film_sort_valid(const film_sort_settings *s)
{
    return s && s->direction < FILM_SORT_DIRECTIONS && s->key < FILM_SORT_KEYS && s->range < FILM_SORT_RANGES &&
           s->amount < FILM_SORT_AMOUNTS && s->length < FILM_SORT_LENGTHS;
}

/* ---- Ranges ---------------------------------------------------------------
 * Brightness bounds for each amount, Low to Max: each step takes in about
 * an eighth more of the tones. Edges: the largest step in brightness, from
 * one pair to the next, that a run carries over. */
static const unsigned char high_lo[FILM_SORT_AMOUNTS] = {200, 168, 136, 104};
static const unsigned char shadow_hi[FILM_SORT_AMOUNTS] = {56, 88, 120, 152};
static const unsigned char mid_lo[FILM_SORT_AMOUNTS] = {96, 72, 48, 24};
static const unsigned char mid_hi[FILM_SORT_AMOUNTS] = {160, 184, 208, 232};
static const unsigned char edge_step[FILM_SORT_AMOUNTS] = {12, 24, 40, 64};
static void bounds(unsigned range, unsigned amount, unsigned *lo, unsigned *hi)
{
    if (amount >= FILM_SORT_AMOUNTS) amount = FILM_SORT_AMOUNTS - 1;
    switch (range) {
    case FILM_SORT_HIGHLIGHTS: *lo = high_lo[amount]; *hi = 255; return;
    case FILM_SORT_SHADOWS: *lo = 0; *hi = shadow_hi[amount]; return;
    case FILM_SORT_MIDTONES: *lo = mid_lo[amount]; *hi = mid_hi[amount]; return;
    default: *lo = 0; *hi = 255; return;
    }
}
int film_sort_in_range(unsigned range, unsigned amount, unsigned b)
{
    unsigned lo, hi;
    bounds(range, amount, &lo, &hi);
    return b >= lo && b <= hi;
}

/* ---- Keys -----------------------------------------------------------------
 * Hue without a divide per pixel: a 32 x 32 table over U and V (their top
 * five bits) is built for each shot from an octant and a 33-entry arctangent
 * (atan(i / 32) in 2048ths of a turn). The angle is turned so red is 0:
 * red sits at 618/2048 of a turn from +U in BT.601's U, V plane. */
static const unsigned short atan32[33] = {0, 10, 20, 30, 41, 51, 60, 70, 80, 89, 99, 108, 117, 126, 134, 143, 151,
                                          159, 167, 175, 182, 189, 196, 203, 210, 216, 222, 228, 234, 240, 245, 251, 256};
#define HUE_RED 618u
static unsigned hue_of(int u, int v)
{
    unsigned au = (unsigned)(u < 0 ? -u : u), av = (unsigned)(v < 0 ? -v : v), a, t;
    if (!au && !av) return 0;
    /* a: the angle from the nearer axis, 0..256 (an eighth of a turn) */
    if (au >= av) { t = (av * 32u + au / 2u) / au; a = atan32[t]; }
    else { t = (au * 32u + av / 2u) / av; a = 512u - atan32[t]; }
    /* the quadrant: +U +V, -U +V, -U -V, +U -V */
    if (u < 0 && v >= 0) a = 1024u - a;
    else if (u < 0) a = 1024u + a;
    else if (v < 0) a = 2048u - a;
    return ((a + 2048u - HUE_RED) & 2047u) >> 3;
}
static void hue_table(unsigned char *t)
{
    int iu, iv;
    for (iu = 0; iu < 32; iu++)
        for (iv = 0; iv < 32; iv++) {
            int su = iu < 16 ? iu : iu - 32, sv = iv < 16 ? iv : iv - 32;
            t[iu << 5 | iv] = (unsigned char)hue_of(su * 8 + 4, sv * 8 + 4);
        }
}
#define HUE_INDEX(u, v) ((((unsigned)(u) >> 3) & 31u) << 5 | (((unsigned)(v) >> 3) & 31u))
static unsigned sat_of(int u, int v)
{
    unsigned au = (unsigned)(u < 0 ? -u : u), av = (unsigned)(v < 0 ? -v : v);
    unsigned mx = au > av ? au : av, mn = au > av ? av : au, s = mx + (mn >> 1);   /* within 12% of the distance */
    s += s >> 2;
    return s > 255u ? 255u : s;
}
unsigned film_sort_key(unsigned key, unsigned y0, unsigned y1, int u, int v)
{
    switch (key) {
    case FILM_SORT_HUE: return hue_of((u >> 3) * 8 + 4, (v >> 3) * 8 + 4);   /* the table's cell, as the kernel reads it */
    case FILM_SORT_SATURATION: return sat_of(u, v);
    default: return (y0 + y1) >> 1;
    }
}

/* ---- Lines ---------------------------------------------------------------- */
#define GATHER 8u                   /* pairs a column strip spans: one cache line */
#define INSERTION_MAX 32u           /* runs up to this long use the insertion sort */
typedef struct {
    unsigned *tmp, *hist;
    unsigned char *b, *k;
    const unsigned char *hue;
    unsigned key, range, lo, hi, step, base, desc, pair_order, rng;
} sorter;

/* The next run's longest length: base, give or take a half. */
static unsigned next_limit(sorter *c)
{
    unsigned r;
    if (!c->base) return 0xffffffffu;           /* Full */
    c->rng = c->rng * 1664525u + 1013904223u;
    r = c->rng >> 16;
    return (c->base >> 1) + ((r * c->base) >> 16);
}

static void sort_run(sorter *c, unsigned *w, unsigned char *k, unsigned n)
{
    unsigned i;
    if (n <= INSERTION_MAX) {
        for (i = 1; i < n; i++) {
            unsigned kk = k[i], ww = w[i], j = i;
            if (c->desc) while (j && k[j - 1] < kk) { k[j] = k[j - 1]; w[j] = w[j - 1]; j--; }
            else while (j && k[j - 1] > kk) { k[j] = k[j - 1]; w[j] = w[j - 1]; j--; }
            k[j] = (unsigned char)kk; w[j] = ww;
        }
    } else {
        unsigned *h = c->hist, pos = 0;
        for (i = 0; i < 256; i++) h[i] = 0;
        for (i = 0; i < n; i++) h[k[i]]++;
        if (c->desc) for (i = 256; i--;) { unsigned t = h[i]; h[i] = pos; pos += t; }
        else for (i = 0; i < 256; i++) { unsigned t = h[i]; h[i] = pos; pos += t; }
        for (i = 0; i < n; i++) c->tmp[h[k[i]]++] = w[i];
        for (i = 0; i < n; i++) w[i] = c->tmp[i];
    }
    /* Along a row the pair's two lumas follow the run's order too. */
    if (c->pair_order)
        for (i = 0; i < n; i++) {
            unsigned x = w[i], y0 = (x >> 8) & 255u, y1 = x >> 24;
            if (c->desc ? y0 < y1 : y0 > y1) w[i] = (x & 0x00ff00ffu) | y1 << 8 | y0 << 24;
        }
}

/* One line of n pairs (words: U | Y0 << 8 | V << 16 | Y1 << 24). */
static void sort_line(sorter *c, unsigned *w, unsigned n)
{
    unsigned char *b = c->b, *k = c->k;
    unsigned i, lo = c->lo, hi = c->hi, step = c->step;
    switch (c->key) {
    case FILM_SORT_HUE:
        for (i = 0; i < n; i++) {
            unsigned x = w[i];
            b[i] = (unsigned char)((((x >> 8) & 255u) + (x >> 24)) >> 1);
            k[i] = c->hue[HUE_INDEX(x, x >> 16)];
        }
        break;
    case FILM_SORT_SATURATION:
        for (i = 0; i < n; i++) {
            unsigned x = w[i];
            b[i] = (unsigned char)((((x >> 8) & 255u) + (x >> 24)) >> 1);
            k[i] = (unsigned char)sat_of((signed char)(x & 255u), (signed char)((x >> 16) & 255u));
        }
        break;
    default:
        for (i = 0; i < n; i++) {
            unsigned x = w[i];
            b[i] = k[i] = (unsigned char)((((x >> 8) & 255u) + (x >> 24)) >> 1);
        }
    }
    i = 0;
    if (c->range == FILM_SORT_EDGES) {
        while (i < n) {
            unsigned start = i, lim = next_limit(c);
            for (i++; i < n && i - start < lim; i++) {
                int d = (int)b[i] - (int)b[i - 1];
                if ((unsigned)(d < 0 ? -d : d) > step) break;
            }
            if (i - start > 1) sort_run(c, w + start, k + start, i - start);
        }
        return;
    }
    while (i < n) {
        unsigned start, lim;
        if (b[i] < lo || b[i] > hi) { i++; continue; }
        start = i; lim = next_limit(c);
        for (i++; i < n && i - start < lim && b[i] >= lo && b[i] <= hi; i++) {}
        if (i - start > 1) sort_run(c, w + start, k + start, i - start);
    }
}

/* ---- The frame ------------------------------------------------------------ */
/* At L, in pixels along the line: Short, Medium, Long (Full: no limit). */
static const unsigned short length_px[FILM_SORT_LENGTHS] = {96, 384, 1536, 0};
#define ALIGN4(n) (((n) + 3u) & ~(size_t)3u)
static size_t line_max(unsigned width, unsigned height) { return width / 2u > height ? width / 2u : height; }
/* The strip: a row, or eight columns. */
static size_t strip_words(unsigned width, unsigned height)
{
    size_t cols = (size_t)GATHER * height;
    return width / 2u > cols ? width / 2u : cols;
}
size_t film_sort_work_size(unsigned width, unsigned height)
{
    size_t lines = line_max(width, height);
    return 4u * (strip_words(width, height) + lines + 256u) + ALIGN4(lines) * 2u + 1024u;
}

int film_sort_render(unsigned char *frame, unsigned width, unsigned height, unsigned stride,
                     const film_sort_settings *s, unsigned seed,
                     void *work, size_t work_bytes, void (*progress)(unsigned, unsigned))
{
    sorter c;
    unsigned char *p = (unsigned char *)work;
    unsigned *strip, pairs = width / 2u, y, scale;
    size_t lines;
    unsigned char *hue;
    if (!frame || !work || !film_sort_valid(s) || width < 2 || (width & 1u) || !height || (stride & 3u) ||
        stride < width * 2u || ((size_t)frame & 3u) || ((size_t)work & 3u) || work_bytes < film_sort_work_size(width, height))
        return -1;
    lines = line_max(width, height);
    strip = (unsigned *)p; p += 4u * strip_words(width, height);
    c.tmp = (unsigned *)p; p += 4u * lines;
    c.hist = (unsigned *)p; p += 4u * 256u;
    c.b = p; p += ALIGN4(lines);
    c.k = p; p += ALIGN4(lines);
    hue = p;
    c.key = s->key; c.range = s->range;
    bounds(s->range, s->amount, &c.lo, &c.hi);
    c.step = edge_step[s->amount];
    /* Lengths follow the frame's size (M1, M2 and S are shrunk L frames):
     * in pairs along a row, in rows down a column. */
    scale = (width * 65536u + 1824u) / 3648u;
    c.base = length_px[s->length] ? (unsigned)length_px[s->length] * scale >> 16 : 0;
    if (s->direction <= FILM_SORT_LEFT) c.base >>= 1;
    if (length_px[s->length] && c.base < 4u) c.base = 4u;
    c.desc = s->direction == FILM_SORT_LEFT || s->direction == FILM_SORT_UP;
    c.pair_order = s->direction <= FILM_SORT_LEFT;
    c.rng = seed * 2654435761u + 0x7f4a7c15u;
    if (s->key == FILM_SORT_HUE) hue_table(hue);
    c.hue = hue;
    if (s->direction <= FILM_SORT_LEFT) {
        for (y = 0; y < height; y++) {
            unsigned *row = (unsigned *)(void *)(frame + (size_t)y * stride), x;
            for (x = 0; x < pairs; x++) strip[x] = row[x];
            sort_line(&c, strip, pairs);
            for (x = 0; x < pairs; x++) row[x] = strip[x];
            if (progress && (y & 31u) == 31u) progress(y + 1u, height);
        }
    } else {
        unsigned x0, groups = 0;
        for (x0 = 0; x0 < pairs; x0 += GATHER) {
            unsigned g = pairs - x0 < GATHER ? pairs - x0 : GATHER, j;
            for (y = 0; y < height; y++) {
                const unsigned *row = (const unsigned *)(const void *)(frame + (size_t)y * stride) + x0;
                for (j = 0; j < g; j++) strip[j * height + y] = row[j];
            }
            for (j = 0; j < g; j++) sort_line(&c, strip + j * height, height);
            for (y = 0; y < height; y++) {
                unsigned *row = (unsigned *)(void *)(frame + (size_t)y * stride) + x0;
                for (j = 0; j < g; j++) row[j] = strip[j * height + y];
            }
            if (progress && (++groups & 3u) == 0) progress((x0 + g) * height / pairs, height);
        }
    }
    if (progress) progress(height, height);
    return 0;
}
