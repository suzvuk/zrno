/* SPDX-License-Identifier: GPL-2.0-or-later */
/* GPL-2.0-or-later. Glitch (see film_glitch.h). Sizes are given at L
 * (3648 pixels across) and follow the frame's width for M1, M2 and S. */
#include "film_glitch.h"

/* ---- Rows ----------------------------------------------------------------- */
static const char *const mode_names[] = {"Sort", "Drag", "Bitcrush", "Split", "Blocks"};
static const char *const amount4[] = {"Low", "Mid", "High", "Max"};
static const char *const size3[] = {"Small", "Medium", "Large"};
static const char *const low3[] = {"Low", "Mid", "High"};
static const char *const levels[] = {"32", "16", "8", "4"};
static const char *const crush_colour[] = {"Full", "Coarse", "Harsh", "Grey"};
static const char *const wrap[] = {"Off", "Once", "Twice"};
static const char *const split_dir[] = {"Across", "Down", "Diagonal"};
static const char *const drag_dir[] = {"Down", "Up", "Right", "Left"};
static const char *const bands[] = {"Few", "Some", "Many"};
static const char *const lengths[] = {"Short", "Medium", "Long", "Full"};
static const char *const starts[] = {"Middle", "Random", "Bright"};
static const struct { unsigned char count, stops, mode; const char *const *names; } fields[FILM_GLITCH_FIELDS] = {
    {FILM_GLITCH_MODES, 0, FILM_GLITCH_MODES, mode_names},
    {FILM_SORT_DIRECTIONS, 0, FILM_GLITCH_SORT, 0}, {FILM_SORT_KEYS, 0, FILM_GLITCH_SORT, 0},
    {FILM_SORT_RANGES, 0, FILM_GLITCH_SORT, 0}, {FILM_SORT_AMOUNTS, 1, FILM_GLITCH_SORT, 0},
    {FILM_SORT_LENGTHS, 1, FILM_GLITCH_SORT, 0},
    {4, 1, FILM_GLITCH_BLOCKS, amount4}, {3, 0, FILM_GLITCH_BLOCKS, size3}, {3, 1, FILM_GLITCH_BLOCKS, low3},
    {4, 1, FILM_GLITCH_BITCRUSH, levels}, {4, 0, FILM_GLITCH_BITCRUSH, crush_colour}, {3, 1, FILM_GLITCH_BITCRUSH, wrap},
    {3, 1, FILM_GLITCH_SPLIT, size3}, {3, 0, FILM_GLITCH_SPLIT, split_dir},
    {4, 0, FILM_GLITCH_DRAG, drag_dir}, {3, 1, FILM_GLITCH_DRAG, bands}, {4, 1, FILM_GLITCH_DRAG, lengths},
    {3, 0, FILM_GLITCH_DRAG, starts}};
unsigned film_glitch_values(unsigned f) { return f < FILM_GLITCH_FIELDS ? fields[f].count : 0; }
int film_glitch_stops(unsigned f) { return f < FILM_GLITCH_FIELDS && fields[f].stops; }
unsigned film_glitch_field_mode(unsigned f) { return f < FILM_GLITCH_FIELDS ? fields[f].mode : FILM_GLITCH_MODES; }
const char *film_glitch_value_name(unsigned f, unsigned v)
{
    if (f >= FILM_GLITCH_FIELDS || v >= fields[f].count) return "?";
    switch (f) {
    case FILM_GLITCH_SORT_DIRECTION: return film_sort_direction_name(v);
    case FILM_GLITCH_SORT_KEY: return film_sort_key_name(v);
    case FILM_GLITCH_SORT_RANGE: return film_sort_range_name(v);
    case FILM_GLITCH_SORT_AMOUNT: return film_sort_amount_name(v);
    case FILM_GLITCH_SORT_LENGTH: return film_sort_length_name(v);
    default: return fields[f].names[v];
    }
}
int film_glitch_valid(const film_glitch_settings *s)
{
    unsigned f;
    if (!s) return 0;
    for (f = 0; f < FILM_GLITCH_FIELDS; f++)
        if (s->v[f] >= fields[f].count) return 0;
    return 1;
}
void film_glitch_defaults(film_glitch_settings *s)
{
    static const unsigned char d[FILM_GLITCH_FIELDS] = {FILM_GLITCH_SORT, FILM_SORT_DOWN, FILM_SORT_BRIGHTNESS, FILM_SORT_HIGHLIGHTS, 1, 2,
                                                        1, 1, 1,   1, 1, 1,   1, 0,   0, 1, 2, 0};
    unsigned f;
    for (f = 0; f < FILM_GLITCH_FIELDS; f++) s->v[f] = d[f];
}
size_t film_glitch_work_size(unsigned width, unsigned height) { return film_sort_work_size(width, height); }

/* ---- Common --------------------------------------------------------------- */
typedef struct {
    unsigned char *frame;
    unsigned w, h, stride, pairs, scale;   /* scale: the frame's width over L's, Q16 */
    unsigned rng;
    void (*progress)(unsigned, unsigned);
} glitch;
static unsigned rnd(glitch *g)
{
    unsigned x = g->rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return g->rng = x;
}
static unsigned below(glitch *g, unsigned n) { return ((rnd(g) >> 16) * n) >> 16; }
/* Near-normal, standard deviation about 148. */
static int gauss(glitch *g)
{
    unsigned r = rnd(g);
    return (int)(r & 255u) + (int)((r >> 8) & 255u) + (int)((r >> 16) & 255u) + (int)(r >> 24) - 510;
}
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static unsigned *row_of(glitch *g, unsigned y) { return (unsigned *)(void *)(g->frame + (size_t)y * g->stride); }
/* A length given in pixels at L, for this frame (at least min). */
static unsigned at_l(glitch *g, unsigned px, unsigned min) { unsigned v = (px * g->scale) >> 16; return v < min ? min : v; }
/* A pair with Y, U and V moved by dy, du, dv (clamped). */
static unsigned shifted(unsigned x, int dy, int du, int dv)
{
    int u = (signed char)(x & 255u), y0 = (int)((x >> 8) & 255u), v = (signed char)((x >> 16) & 255u), y1 = (int)(x >> 24);
    u = clampi(u + du, -128, 127); v = clampi(v + dv, -128, 127);
    y0 = clampi(y0 + dy, 0, 255); y1 = clampi(y1 + dy, 0, 255);
    return ((unsigned)u & 255u) | (unsigned)y0 << 8 | ((unsigned)v & 255u) << 16 | (unsigned)y1 << 24;
}

/* ---- Blocks: a broken JPEG ------------------------------------------------ */
/* The frame as a grid of square blocks in raster order, as a decoder reads
 * them. At each corrupt spot the decoder loses its place: every block after
 * it comes from a few blocks earlier (the picture slips sideways and steps
 * down the rows) and every block after it is a little brighter or darker
 * and off in colour, to the end of the frame. A few single blocks smear
 * their top line down, as a block whose detail was lost. */
#define MAX_SPOTS 7
static void blocks(glitch *g, const unsigned char *v)
{
    static const unsigned char spots_of[4] = {1, 2, 4, 7};
    static const unsigned short block_px[3] = {16, 32, 64}, cast[3] = {10, 25, 45};
    unsigned B = at_l(g, block_px[v[FILM_GLITCH_BLOCK_SIZE]], 8) & ~1u, Bp = B / 2, gw = g->pairs / Bp, gh = g->h / B, N = gw * gh;
    unsigned n = spots_of[v[FILM_GLITCH_BLOCK_AMOUNT]], at[MAX_SPOTS], slip[MAX_SPOTS], i, k, smears;
    int dy[MAX_SPOTS], du[MAX_SPOTS], dv[MAX_SPOTS], c = cast[v[FILM_GLITCH_BLOCK_COLOUR]];
    if (gw < 2 || gh < 1 || N < 8) return;
    for (k = 0; k < n; k++) {
        at[k] = N / 8 + below(g, N - N / 8);
        slip[k] = 1 + below(g, gw / 3 + 1);
        du[k] = gauss(g) * c / 148; dv[k] = gauss(g) * c / 148; dy[k] = gauss(g) * c / 296;
    }
    for (k = 1; k < n; k++) {                 /* in order along the frame */
        unsigned j = k;
        while (j && at[j - 1] > at[j]) {
            unsigned t = at[j]; at[j] = at[j - 1]; at[j - 1] = t;
            t = slip[j]; slip[j] = slip[j - 1]; slip[j - 1] = t;
            { int s = du[j]; du[j] = du[j - 1]; du[j - 1] = s; s = dv[j]; dv[j] = dv[j - 1]; dv[j - 1] = s; s = dy[j]; dy[j] = dy[j - 1]; dy[j - 1] = s; }
            j--;
        }
    }
    /* From the last block back: each block's source lies before it, and is
     * not yet written. */
    {
        unsigned total = 0;
        int sy = 0, su = 0, sv = 0;
        for (k = 0; k < n; k++) { total += slip[k]; sy += dy[k]; su += du[k]; sv += dv[k]; }
        k = n;
        for (i = N; i-- > at[0];) {
            unsigned src, bx, by, sx, sby, r;
            while (k && i < at[k - 1]) { k--; total -= slip[k]; sy -= dy[k]; su -= du[k]; sv -= dv[k]; }
            src = i >= total ? i - total : 0;
            bx = i % gw; by = i / gw; sx = src % gw; sby = src / gw;
            for (r = 0; r < B; r++) {
                unsigned *d = row_of(g, by * B + r) + bx * Bp, *s = row_of(g, sby * B + r) + sx * Bp, p;
                if (sy || su || sv) for (p = 0; p < Bp; p++) d[p] = shifted(s[p], sy, su, sv);
                else for (p = 0; p < Bp; p++) d[p] = s[p];
            }
            if (g->progress && !(i & 255u)) g->progress(g->h - i * g->h / N, g->h);   /* i x h < 2^32 for any frame up to 4096 square */
        }
    }
    smears = N / 80 + N * v[FILM_GLITCH_BLOCK_AMOUNT] / 120;
    for (k = 0; k < smears; k++) {
        unsigned b = below(g, N), bx = b % gw, by = b / gw, r, p;
        const unsigned *top = row_of(g, by * B) + bx * Bp;
        for (r = 1; r < B; r++) {
            unsigned *d = row_of(g, by * B + r) + bx * Bp;
            for (p = 0; p < Bp; p++) d[p] = top[p];
        }
    }
}

/* ---- Bitcrush ------------------------------------------------------------- */
/* Brightness cut to 32, 16, 8 or 4 levels (each at its middle), after
 * shifting it up one or two bits so that bright tones wrap round to dark;
 * colour cut to coarse steps, or taken out. Two small tables. */
static void bitcrush(glitch *g, const unsigned char *v)
{
    static const unsigned char shift_of[4] = {3, 4, 5, 6}, colour_step[4] = {1, 24, 64, 0};
    unsigned char ytab[256], ctab[256];
    unsigned s = shift_of[v[FILM_GLITCH_CRUSH_LEVELS]], wraps = v[FILM_GLITCH_CRUSH_WRAP], step = colour_step[v[FILM_GLITCH_CRUSH_COLOUR]], i, y;
    for (i = 0; i < 256; i++) {
        unsigned t = (i << wraps) & 255u;
        int c = (signed char)i, q;
        ytab[i] = (unsigned char)(((t >> s) << s) + (1u << (s - 1)));
        q = !step ? 0 : step == 1 ? c : (c >= 0 ? (c + (int)step / 2) / (int)step : -((-c + (int)step / 2) / (int)step)) * (int)step;
        ctab[i] = (unsigned char)(signed char)clampi(q, -128, 127);
    }
    for (y = 0; y < g->h; y++) {
        unsigned *r = row_of(g, y), p;
        for (p = 0; p < g->pairs; p++) {
            unsigned x = r[p];
            r[p] = ctab[x & 255u] | (unsigned)ytab[(x >> 8) & 255u] << 8 | (unsigned)ctab[(x >> 16) & 255u] << 16 | (unsigned)ytab[x >> 24] << 24;
        }
        if (g->progress && (y & 63u) == 63u) g->progress(y + 1, g->h);
    }
}

/* ---- Split ---------------------------------------------------------------- */
/* U slid one way and V the other, away from the brightness: across, down
 * or both. Each is moved in place, reading pairs not yet written: rows in
 * the direction away from the source, and along a row likewise when the
 * move is sideways only. */
static void move_channel(glitch *g, unsigned byte, int dx, int dy)
{
    int y, h = (int)g->h, n = (int)g->pairs, up = dy > 0, right = dx > 0;
    for (y = up ? h - 1 : 0; up ? y >= 0 : y < h; y += up ? -1 : 1) {
        unsigned char *d = (unsigned char *)row_of(g, (unsigned)y);
        const unsigned char *s = (const unsigned char *)row_of(g, (unsigned)clampi(y - dy, 0, h - 1));
        int p;
        if (!dy && right) for (p = n - 1; p >= 0; p--) d[4 * p + byte] = s[4 * clampi(p - dx, 0, n - 1) + byte];
        else for (p = 0; p < n; p++) d[4 * p + byte] = s[4 * clampi(p - dx, 0, n - 1) + byte];
    }
}
static void split(glitch *g, const unsigned char *v)
{
    static const unsigned short px[3] = {12, 32, 72};
    unsigned d = at_l(g, px[v[FILM_GLITCH_SPLIT_AMOUNT]], 2), dir = v[FILM_GLITCH_SPLIT_DIRECTION];
    int dx = dir == 1 ? 0 : (int)(dir == 2 ? d * 181 / 256 : d) / 2, dy = dir == 0 ? 0 : (int)(dir == 2 ? d * 181 / 256 : d);
    if (dx < 1 && dir != 1) dx = 1;
    move_channel(g, 0, dx, dy);              /* U: right and down */
    if (g->progress) g->progress(g->h / 2, g->h);
    move_channel(g, 2, -dx, -dy);            /* V: left and up */
}

/* ---- Drag ----------------------------------------------------------------- */
/* Bands of columns (Down, Up) or rows (Right, Left), each of random width;
 * in a share of them the picture is stretched from one line to a random
 * length (or the edge). The line is the middle of the frame give or take,
 * anywhere, or where the band first turns bright. */
static void drag(glitch *g, const unsigned char *v)
{
    static const unsigned char share[3] = {77, 141, 218};          /* of 256: Few, Some, Many */
    unsigned dir = v[FILM_GLITCH_DRAG_DIRECTION], len = v[FILM_GLITCH_DRAG_LENGTH], start = v[FILM_GLITCH_DRAG_START];
    int vertical = dir <= 1, forward = dir == 0 || dir == 2;
    unsigned across = vertical ? g->pairs : g->h, along = vertical ? g->h : g->pairs, pos = 0;
    unsigned maxw = across / 40 > 3 ? across / 40 : 3;
    while (pos < across) {
        unsigned w = 2 + below(g, maxw - 1), k, j;
        int from, to, l;
        if (pos + w > across) w = across - pos;
        if ((rnd(g) >> 24) >= share[v[FILM_GLITCH_DRAG_BANDS]]) { pos += w; continue; }
        if (start == 2) {
            /* Bright: along the drag, the first line where the band's mean
             * brightness reaches 170 of 255. */
            from = -1;
            for (j = 0; j < along && from < 0; j++) {
                unsigned line = forward ? j : along - 1 - j, sum = 0;
                for (k = 0; k < w; k++) {
                    unsigned x = vertical ? row_of(g, line)[pos + k] : row_of(g, pos + k)[line];
                    sum += ((x >> 8) & 255u) + (x >> 24);
                }
                if (sum >= 340u * w) from = (int)line;
            }
            if (from < 0) { pos += w; continue; }
        } else if (start == 1) {
            from = (int)below(g, along * 4 / 5);
            if (!forward) from = (int)along - 1 - from;
        } else {
            from = (int)(forward ? along * 42 / 100 : along * 58 / 100) + gauss(g) * (int)along / (148 * 20);
            from = clampi(from, 0, (int)along - 1);
        }
        {
            static const unsigned char lo[4] = {10, 20, 33, 0}, hi[4] = {25, 50, 100, 0};     /* % of the frame */
            l = len == 3 ? (int)along : (int)(along * (lo[len] + below(g, hi[len] - lo[len] + 1u)) / 100u);
        }
        to = forward ? clampi(from + l, 0, (int)along - 1) : clampi(from - l, 0, (int)along - 1);
        if (vertical) {
            const unsigned *src = row_of(g, (unsigned)from) + pos;
            int y;
            for (y = forward ? from + 1 : from - 1; forward ? y <= to : y >= to; y += forward ? 1 : -1) {
                unsigned *d = row_of(g, (unsigned)y) + pos;
                for (k = 0; k < w; k++) d[k] = src[k];
            }
        } else {
            for (k = 0; k < w; k++) {
                unsigned *r = row_of(g, pos + k), x = r[from];
                int p;
                for (p = forward ? from + 1 : from - 1; forward ? p <= to : p >= to; p += forward ? 1 : -1) r[p] = x;
            }
        }
        pos += w;
        if (g->progress) g->progress(pos * g->h / across, g->h);
    }
}

/* ---- The frame ------------------------------------------------------------ */
int film_glitch_render(unsigned char *frame, unsigned width, unsigned height, unsigned stride,
                       const film_glitch_settings *s, unsigned seed,
                       void *work, size_t work_bytes, void (*progress)(unsigned, unsigned))
{
    glitch g;
    if (!frame || !film_glitch_valid(s) || width < 2 || (width & 1u) || !height || (stride & 3u) || stride < width * 2u ||
        ((size_t)frame & 3u))
        return -1;
    if (s->v[FILM_GLITCH_MODE] == FILM_GLITCH_SORT) {
        film_sort_settings ss;
        ss.direction = s->v[FILM_GLITCH_SORT_DIRECTION]; ss.key = s->v[FILM_GLITCH_SORT_KEY]; ss.range = s->v[FILM_GLITCH_SORT_RANGE];
        ss.amount = s->v[FILM_GLITCH_SORT_AMOUNT]; ss.length = s->v[FILM_GLITCH_SORT_LENGTH];
        return film_sort_render(frame, width, height, stride, &ss, seed, work, work_bytes, progress);
    }
    g.frame = frame; g.w = width; g.h = height; g.stride = stride; g.pairs = width / 2;
    g.scale = (width * 65536u + 1824u) / 3648u;
    g.rng = seed * 2654435761u ^ 0x2545f491u;
    if (!g.rng) g.rng = 1;
    g.progress = progress;
    switch (s->v[FILM_GLITCH_MODE]) {
    case FILM_GLITCH_BLOCKS: blocks(&g, s->v); break;
    case FILM_GLITCH_BITCRUSH: bitcrush(&g, s->v); break;
    case FILM_GLITCH_SPLIT: split(&g, s->v); break;
    default: drag(&g, s->v); break;
    }
    if (progress) progress(height, height);
    return 0;
}
