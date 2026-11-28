/* SPDX-License-Identifier: GPL-2.0-or-later */
/* GPL-2.0-or-later. VHS (see film_vhs.h).
 *
 * Three passes:
 *  1. Down to the tape: the frame is box-averaged to 640 x 480 lumas and
 *     160 x 480 colours. One read of every pixel.
 *  2. The tape, at 640 x 480: the camcorder's date written in; luma
 *     softened to the speed's bandwidth, the playback's peaking (a bright
 *     overshoot after each edge and a short damped ring), the tone curve;
 *     colour smeared wide, each line blended with the line above it in its
 *     field (the VCR's delay line), a little hue jitter per line; noise
 *     along the lines; dropouts; a slow wave in every line, the tracking
 *     band and the head-switching tear (kept as a sideways offset per line,
 *     applied in pass 3).
 *  3. Back up to the frame: each tape line stretched across once (with its
 *     offset, and the colour a little late), each frame row blended from
 *     the two tape lines around it, a touch darker between the lines. One
 *     write of every pixel. Then the VCR's PLAY, keyed over it clean.
 * Fixed point throughout: lumas in 1/16 in pass 2, positions in 1/65536.
 *
 * The figures follow the published VHS simulators (ntsc-rs, Jon
 * Campbell's composite-video-simulator) and the camcorder manuals: see
 * docs/VHS.md. */
#include "film_vhs.h"

static const char *pick(const char *const *n, unsigned count, unsigned v) { return v < count ? n[v] : "?"; }
const char *film_vhs_tape_name(unsigned v)
{
    static const char *const n[FILM_VHS_TAPES] = {"Good", "Worn", "Chewed"};
    return pick(n, FILM_VHS_TAPES, v);
}
const char *film_vhs_speed_name(unsigned v)
{
    static const char *const n[FILM_VHS_SPEEDS] = {"SP", "LP", "EP"};
    return pick(n, FILM_VHS_SPEEDS, v);
}
const char *film_vhs_colour_name(unsigned v)
{
    static const char *const n[FILM_VHS_COLOURS] = {"Natural", "Warm", "Faded"};
    return pick(n, FILM_VHS_COLOURS, v);
}
const char *film_vhs_display_name(unsigned v)
{
    static const char *const n[FILM_VHS_DISPLAYS] = {"Off", "Play", "Date", "Play + date", "Date + time"};
    return pick(n, FILM_VHS_DISPLAYS, v);
}
const char *film_vhs_style_name(unsigned v)
{
    static const char *const n[FILM_VHS_STYLES] = {"US", "US short", "Europe"};
    return pick(n, FILM_VHS_STYLES, v);
}
int film_vhs_valid(const film_vhs_settings *s)
{
    return s && s->tape < FILM_VHS_TAPES && s->speed < FILM_VHS_SPEEDS && s->colour < FILM_VHS_COLOURS &&
           s->display < FILM_VHS_DISPLAYS && s->style < FILM_VHS_STYLES;
}

/* ---- The camcorder's lines --------------------------------------------- */
static char *put_num(char *p, unsigned v, unsigned digits, char pad)
{
    char t[5];
    unsigned n = 0;
    do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v && n < 5);
    while (n < digits) t[n++] = pad;
    while (n) *p++ = t[--n];
    return p;
}
static char *put_str(char *p, const char *s) { while (*s) *p++ = *s++; return p; }
unsigned film_vhs_date_lines(const film_vhs_date *d, unsigned style, int with_time, char lines[2][16])
{
    static const char months[] = "JANFEBMARAPRMAYJUNJULAUGSEPOCTNOVDEC";
    char *p;
    unsigned n = 0;
    if (!d || d->month < 1 || d->month > 12 || !d->day || d->day > 31 || d->year > 9999 || style >= FILM_VHS_STYLES) return 0;
    if (with_time && d->hour < 24 && d->minute < 60) {
        p = lines[n++];
        if (style == FILM_VHS_STYLE_EUROPE) p = put_num(p, d->hour, 2, '0');
        else { p = put_str(p, d->hour < 12 ? "AM " : "PM "); p = put_num(p, d->hour % 12 ? d->hour % 12 : 12, 1, ' '); }
        *p++ = ':'; p = put_num(p, d->minute, 2, '0'); *p = 0;
    }
    p = lines[n++];
    if (style == FILM_VHS_STYLE_EUROPE) {
        p = put_num(p, d->day, 2, '0'); *p++ = '.'; p = put_num(p, d->month, 2, '0'); *p++ = '.'; p = put_num(p, d->year, 4, '0');
    } else {
        *p++ = months[(d->month - 1) * 3]; *p++ = months[(d->month - 1) * 3 + 1]; *p++ = months[(d->month - 1) * 3 + 2];
        if (style == FILM_VHS_STYLE_US) { p = put_str(p, ". "); p = put_num(p, d->day, 1, ' '); *p++ = ' '; p = put_num(p, d->year, 4, '0'); }
        else { *p++ = ' '; p = put_num(p, d->day, 1, ' '); *p++ = '.'; p = put_num(p, d->year % 100, 2, '0'); }
    }
    *p = 0;
    return n;
}

/* ---- Workspace --------------------------------------------------------- */
#define SW FILM_VHS_TAPE_W
#define SH FILM_VHS_TAPE_H
#define PAD 48                       /* tape lines are padded: a line's offset reads past its ends */
#define YS (SW + 2 * PAD)
#define CW (SW / 4)                  /* colour across: about 40 samples' worth of detail after the smear */
#define CH SH
#define CPAD 16
#define CS (CW + 2 * CPAD)
#define RPAD 16
#define RW (SW + 2 * RPAD)
#define JIT_MAX ((PAD - 2) * 16)     /* the largest offset, in 1/16 tape pixels */
#define SCRATCH (8 * (size_t)FILM_VHS_MAX)   /* the stretched lines' buffers, also the text's mask */
typedef struct {
    unsigned char *y;                /* SH lines of YS */
    signed char *u, *v;              /* CH lines of CS */
    int *ra, *rb, *rc;               /* a line's work, RW each */
    unsigned *yacc;                  /* SW */
    int *uacc, *vacc;                /* CW each */
    unsigned short *colb, *cb;       /* column bounds in the frame: SW + 1 pixels, CW + 1 pairs */
    unsigned *recip;                 /* 65536 / n, n < 256 */
    short *jit;                      /* SH, 1/16 tape pixels */
    unsigned char *tone;             /* 256 */
    unsigned *hy[2];                 /* a tape line stretched to the frame, two pixels a word, FILM_VHS_MAX / 2 words */
    unsigned *hc[2];                 /* its colour, U and V a word, FILM_VHS_MAX / 2 words */
    unsigned char *mask;             /* = hy[0]: SCRATCH bytes, free outside pass 3's lines */
    unsigned rng;
} vhs_ws;
#define A4(n) (((size_t)(n) + 3u) & ~(size_t)3u)
size_t film_vhs_work_size(void)
{
    return A4((size_t)YS * SH) + 2 * A4((size_t)CS * CH) + 3 * 4 * (size_t)RW + 4 * (size_t)SW + 8 * (size_t)CW +
           A4(2 * (SW + 1)) + A4(2 * (CW + 1)) + 4 * 256 + A4(2 * SH) + 256 + SCRATCH;
}
static void carve(vhs_ws *w, unsigned char *p)
{
    w->y = p; p += A4((size_t)YS * SH);
    w->u = (signed char *)p; p += A4((size_t)CS * CH);
    w->v = (signed char *)p; p += A4((size_t)CS * CH);
    w->ra = (int *)(void *)p; p += 4 * RW;
    w->rb = (int *)(void *)p; p += 4 * RW;
    w->rc = (int *)(void *)p; p += 4 * RW;
    w->yacc = (unsigned *)(void *)p; p += 4 * SW;
    w->uacc = (int *)(void *)p; p += 4 * CW;
    w->vacc = (int *)(void *)p; p += 4 * CW;
    w->colb = (unsigned short *)(void *)p; p += A4(2 * (SW + 1));
    w->cb = (unsigned short *)(void *)p; p += A4(2 * (CW + 1));
    w->recip = (unsigned *)(void *)p; p += 4 * 256;
    w->jit = (short *)(void *)p; p += A4(2 * SH);
    w->tone = p; p += 256;
    w->mask = p;
    w->hy[0] = (unsigned *)(void *)p; p += 2 * (size_t)FILM_VHS_MAX;
    w->hy[1] = (unsigned *)(void *)p; p += 2 * (size_t)FILM_VHS_MAX;
    w->hc[0] = (unsigned *)(void *)p; p += 2 * (size_t)FILM_VHS_MAX;
    w->hc[1] = (unsigned *)(void *)p;
}

/* ---- Noise -------------------------------------------------------------- */
static unsigned rnd(vhs_ws *w)
{
    unsigned x = w->rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return w->rng = x;
}
/* Near-normal, standard deviation about 148 (the sum of four bytes). */
static int gauss(vhs_ws *w)
{
    unsigned r = rnd(w);
    return (int)(r & 255u) + (int)((r >> 8) & 255u) + (int)((r >> 16) & 255u) + (int)(r >> 24) - 510;
}
static unsigned below(vhs_ws *w, unsigned n) { return ((rnd(w) >> 16) * n) >> 16; }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ---- The tape's character ---------------------------------------------- */
/* By tape (Good, Worn, Chewed): luma noise (Q12 of the smoothed noise),
 * colour noise (Q12), dropouts, the wave (smooth over about 20 lines: 0.2,
 * 0.45 and 0.9 tape pixels; and a little line-to-line jitter, Q12), how
 * worn the tracking is (Q8, 0: no band), hue jitter per line (0.026, 0.052
 * and 0.087 radians, Q12), lines that lose their colour. */
static const unsigned short luma_noise[FILM_VHS_TAPES] = {81, 149, 226};
static const unsigned short chroma_noise[FILM_VHS_TAPES] = {37, 75, 99};
static const unsigned short dropouts[FILM_VHS_TAPES] = {6, 30, 80};
static const unsigned short wave[FILM_VHS_TAPES] = {471, 1061, 2122}, wave_jitter = 22;
static const unsigned short tracking[FILM_VHS_TAPES] = {0, 205, 256};
static const unsigned short hue_jitter[FILM_VHS_TAPES] = {107, 214, 357};
static const unsigned char colour_loss[FILM_VHS_TAPES] = {0, 2, 5};
/* By speed (SP, LP, EP): passes of the 1-2-1 softening (3, 5 and 8: about
 * 240, 190 and 150 lines across), extra luma and colour noise (Q8), how
 * late the colour is (tape pixels). */
static const unsigned char soften[FILM_VHS_SPEEDS] = {3, 5, 8};
static const unsigned short speed_noise[FILM_VHS_SPEEDS] = {256, 330, 420};
static const unsigned char chroma_delay[FILM_VHS_SPEEDS] = {4, 5, 6};
/* By colour (Natural, Warm, Faded): U and V gains (Q8) and offsets (1/16). */
static const short colour_gain[FILM_VHS_COLOURS][2] = {{269, 302}, {243, 312}, {179, 192}};
static const short colour_offset[FILM_VHS_COLOURS][2] = {{-40, 32}, {-112, 112}, {-48, -32}};

static void tone_table(unsigned char *t, unsigned colour)
{
    int i, lift = colour == FILM_VHS_FADED ? 30 : 18, slope = colour == FILM_VHS_FADED ? 192 : 220;
    int knee = colour == FILM_VHS_FADED ? 190 : 200, soft = colour == FILM_VHS_FADED ? 128 : 141;
    for (i = 0; i < 256; i++) {
        int v = lift * 256 + slope * i;                 /* lifted blacks, less contrast */
        if (v > knee * 256) v = knee * 256 + ((v - knee * 256) * soft >> 8);   /* soft highlights */
        t[i] = (unsigned char)clampi((v + 128) >> 8, 0, 255);
    }
}

/* ---- Pass 1: down to the tape ------------------------------------------ */
static void downscale(vhs_ws *w, const unsigned char *frame, unsigned W, unsigned H, unsigned stride,
                      void (*progress)(unsigned, unsigned))
{
    unsigned r, c, P = W / 2;
    for (c = 0; c <= SW; c++) w->colb[c] = (unsigned short)(c * W / SW);
    for (c = 0; c <= CW; c++) w->cb[c] = (unsigned short)(c * P / CW);
    for (r = 0; r < SH; r++) {
        unsigned sy0 = r * H / SH, sy1 = (r + 1) * H / SH, y, rows = sy1 - sy0;
        unsigned char *out = w->y + (size_t)r * YS + PAD;
        signed char *u = w->u + (size_t)r * CS + CPAD, *v = w->v + (size_t)r * CS + CPAD;
        for (c = 0; c < SW; c++) w->yacc[c] = 0;
        for (c = 0; c < CW; c++) w->uacc[c] = w->vacc[c] = 0;
        for (y = sy0; y < sy1; y++) {
            const unsigned char *row = frame + (size_t)y * stride;
            unsigned x = 0, p = 0;
            for (c = 0; c < SW; c++) {
                unsigned x1 = w->colb[c + 1], s = 0;
                for (; x < x1; x++) s += row[2 * x + 1];
                w->yacc[c] += s;
            }
            for (c = 0; c < CW; c++) {
                unsigned p1 = w->cb[c + 1];
                int su = 0, sv = 0;
                for (; p < p1; p++) { su += (signed char)row[4 * p]; sv += (signed char)row[4 * p + 2]; }
                w->uacc[c] += su; w->vacc[c] += sv;
            }
        }
        for (c = 0; c < SW; c++)
            out[c] = (unsigned char)((w->yacc[c] * w->recip[(w->colb[c + 1] - w->colb[c]) * rows] + 32768u) >> 16);
        for (c = 0; c < CW; c++) {
            int k = (int)w->recip[(w->cb[c + 1] - w->cb[c]) * rows];
            u[c] = (signed char)clampi((w->uacc[c] * k + 32768) >> 16, -128, 127);
            v[c] = (signed char)clampi((w->vacc[c] * k + 32768) >> 16, -128, 127);
        }
        if (progress && (r & 31u) == 31u) progress((r + 1) * H / 1200u, H);
    }
}

/* ---- Text: the display chips' 12 x 18 dot cell -------------------------- */
/* The glyphs are drawn 5 x 7 and doubled with Scale2x to 10 x 14 dots, which
 * steps the diagonals and rounds the corners as the chips' fonts did; each
 * sits in a 12 x 18 cell. A dot is 2 x 2 tape pixels: a character 24 x 36,
 * a line of text 7.5% of the picture's height. '>' is the play triangle. */
#define DOT 2
#define CELL_W (12 * DOT)
#define CELL_H (18 * DOT)
static const unsigned char *glyph5(char ch)
{
    static const unsigned char digits[10][7] = {
        {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}, {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E},
        {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}, {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E},
        {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}, {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E},
        {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}, {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08},
        {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}, {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}};
    static const unsigned char letters[26][7] = {
        {0x0E, 0x11, 0x11, 0x11, 0x1F, 0x11, 0x11}, {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E},
        {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}, {0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C},
        {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}, {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10},
        {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F}, {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11},
        {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}, {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C},
        {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}, {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F},
        {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}, {0x11, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11},
        {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}, {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10},
        {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D}, {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11},
        {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}, {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04},
        {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}, {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04},
        {0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0A}, {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11},
        {0x11, 0x11, 0x11, 0x0A, 0x04, 0x04, 0x04}, {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F}};
    static const unsigned char dot[7] = {0, 0, 0, 0, 0, 0x0C, 0x0C}, colon[7] = {0, 0x0C, 0x0C, 0, 0x0C, 0x0C, 0},
                               dash[7] = {0, 0, 0, 0x1F, 0, 0, 0}, play[7] = {0x10, 0x18, 0x1C, 0x1E, 0x1C, 0x18, 0x10},
                               blank[7] = {0};
    if (ch >= '0' && ch <= '9') return digits[ch - '0'];
    if (ch >= 'A' && ch <= 'Z') return letters[ch - 'A'];
    return ch == '.' ? dot : ch == ':' ? colon : ch == '-' ? dash : ch == '>' ? play : blank;
}
static int g5(const unsigned char *g, int r, int c) { return r >= 0 && r < 7 && c >= 0 && c < 5 && (g[r] & (0x10u >> c)); }
/* Scale2x: glyph g's 10 x 14 dots, a row of bits each (bit 9 the left). */
static void glyph10(char ch, unsigned short *rows)
{
    const unsigned char *g = glyph5(ch);
    int r, c;
    for (r = 0; r < 14; r++) rows[r] = 0;
    for (r = 0; r < 7; r++)
        for (c = 0; c < 5; c++) {
            int E = g5(g, r, c), B = g5(g, r - 1, c), D = g5(g, r, c - 1), F = g5(g, r, c + 1), Hh = g5(g, r + 1, c);
            int e0 = B == D && B != F && D != Hh ? D : E, e1 = B == F && B != D && F != Hh ? F : E;
            int e2 = D == Hh && D != B && Hh != F ? D : E, e3 = Hh == F && D != Hh && B != F ? F : E;
            if (e0) rows[2 * r] |= (unsigned short)(0x200u >> (2 * c));
            if (e1) rows[2 * r] |= (unsigned short)(0x100u >> (2 * c));
            if (e2) rows[2 * r + 1] |= (unsigned short)(0x200u >> (2 * c));
            if (e3) rows[2 * r + 1] |= (unsigned short)(0x100u >> (2 * c));
        }
}
static unsigned text_len(const char *s) { unsigned n = 0; while (s[n]) n++; return n; }
/* A line of text as tape pixels: 2 lit, 1 its dark edge (two pixels
 * round), 0 clear. (mw, mh) = (n x CELL_W + 4, CELL_H + 4); the cells'
 * top-left at (2, 2). */
static void text_mask(const char *s, unsigned char *mask, unsigned *mw, unsigned *mh)
{
    unsigned n = text_len(s), k, r, c, W = n * CELL_W + 4, Hm = CELL_H + 4;
    for (k = 0; k < W * Hm; k++) mask[k] = 0;
    for (k = 0; k < n; k++) {
        unsigned short rows[14];
        glyph10(s[k], rows);
        for (r = 0; r < 14; r++)
            for (c = 0; c < 10; c++)
                if (rows[r] & (0x200u >> c)) {
                    unsigned px = 2 + k * CELL_W + (1 + c) * DOT, py = 2 + (2 + r) * DOT, dy, dx;
                    for (dy = 0; dy < DOT + 4; dy++)
                        for (dx = 0; dx < DOT + 4; dx++) {
                            unsigned char *m = mask + (py - 2 + dy) * W + px - 2 + dx;
                            if (!*m) *m = 1;
                        }
                    for (dy = 0; dy < DOT; dy++)
                        for (dx = 0; dx < DOT; dx++) mask[(py + dy) * W + px + dx] = 2;
                }
    }
    *mw = W; *mh = Hm;
}
/* The camcorder writes its date into the picture it records: white with
 * a black edge, the colour under it taken out. Right-aligned to x1, the
 * cells' bottom at y1, in tape pixels. */
static void record_text(vhs_ws *w, const char *s, int x1, int y1)
{
    unsigned mw, mh, r, c;
    int x0, y0;
    if (!*s) return;
    text_mask(s, w->mask, &mw, &mh);
    x0 = x1 - (int)(mw - 4) - 2; y0 = y1 - (int)CELL_H - 2;
    for (r = 0; r < mh; r++) {
        int y = y0 + (int)r;
        if (y < 0 || y >= SH) continue;
        for (c = 0; c < mw; c++) {
            int x = x0 + (int)c;
            unsigned char m = w->mask[r * mw + c];
            if (!m || x < 0 || x >= SW) continue;
            w->y[(size_t)y * YS + PAD + x] = m == 2 ? 235 : 16;
            w->u[(size_t)y * CS + CPAD + x / 4] = 0;
            w->v[(size_t)y * CS + CPAD + x / 4] = 0;
        }
    }
}
static void record_date(vhs_ws *w, const film_vhs_settings *s, const film_vhs_date *d)
{
    char lines[2][16];
    unsigned n, i;
    if (s->display != FILM_VHS_DISPLAY_DATE && s->display != FILM_VHS_DISPLAY_BOTH && s->display != FILM_VHS_DISPLAY_TIME) return;
    n = film_vhs_date_lines(d, s->style, s->display == FILM_VHS_DISPLAY_TIME, lines);
    /* Lower right, the time above the date. */
    for (i = 0; i < n; i++) record_text(w, lines[i], SW - 36, SH - 30 - (int)(n - 1 - i) * (CELL_H + 4));
}
/* The VCR keys its PLAY over the picture after the tape, so it is drawn on
 * the finished frame, clean: each tape pixel a block of the frame. */
static void play_text(vhs_ws *w, unsigned char *frame, unsigned W, unsigned H, unsigned stride)
{
    unsigned mw, mh, r, c;
    const int x0 = 36 - 2, y0 = 30 - 2;
    text_mask("PLAY >", w->mask, &mw, &mh);
    for (r = 0; r < mh; r++) {
        unsigned fy0 = (unsigned)(y0 + (int)r) * H / SH, fy1 = (unsigned)(y0 + (int)r + 1) * H / SH, fy;
        for (c = 0; c < mw; c++) {
            unsigned char m = w->mask[r * mw + c];
            unsigned fx0 = (unsigned)(x0 + (int)c) * W / SW, fx1 = (unsigned)(x0 + (int)c + 1) * W / SW, fx;
            if (!m) continue;
            for (fy = fy0; fy < fy1; fy++) {
                unsigned char *row = frame + (size_t)fy * stride;
                for (fx = fx0; fx < fx1; fx++) {
                    unsigned char *py = row + 2 * fx + 1;
                    *py = m == 2 ? 235 : (unsigned char)(*py * 90 >> 8);
                    if (!(fx & 1u)) {                  /* each pair's colour once */
                        row[2 * fx] = (unsigned char)((signed char)row[2 * fx] / 4);
                        row[2 * fx + 2] = (unsigned char)((signed char)row[2 * fx + 2] / 4);
                    }
                }
            }
        }
    }
}

/* ---- Pass 2: the tape --------------------------------------------------- */
static void edges(int *a, int n, int pad)
{
    int i;
    for (i = 1; i <= pad; i++) { a[-i] = a[0]; a[n - 1 + i] = a[n - 1]; }
}
/* passes of 1-2-1 over a (n values, padded): the result in a. */
static void soften121(int *a, int *t, int n, unsigned passes)
{
    int i;
    while (passes--) {
        edges(a, n, 1);
        for (i = 0; i < n; i++) t[i] = (a[i - 1] + 2 * a[i] + a[i + 1] + 2) >> 2;
        for (i = 0; i < n; i++) a[i] = t[i];
    }
}
static void box7(const int *a, int *b, int n)
{
    int i, s = 0;
    for (i = -3; i <= 3; i++) s += a[i];
    for (i = 0; i < n; i++) { b[i] = (s * 9362) >> 16; s += a[i + 4] - a[i - 3]; }
}
static void luma_line(vhs_ws *w, unsigned char *line, unsigned speed)
{
    int *a = w->ra + RPAD, *b = w->rb + RPAD, *c = w->rc + RPAD, i;
    for (i = 0; i < SW; i++) a[i] = line[i] << 4;
    soften121(a, b, SW, soften[speed]);
    /* Peaking: the line less a wide blur of it is the detail; the VCR adds
     * it back (0.9) and rings after the edge (0.3, -0.14, 0.06 at 2, 4
     * and 6 px), a short damped wave rather than a copy. */
    edges(a, SW, RPAD);
    box7(a, b, SW); edges(b, SW, RPAD); box7(b, c, SW);
    for (i = 0; i < SW; i++) b[i] = a[i] - c[i];
    edges(b, SW, RPAD);
    for (i = 0; i < SW; i++) {
        int v = a[i] + ((58 * b[i] + 19 * b[i - 2] - 9 * b[i - 4] + 4 * b[i - 6]) >> 6);
        line[i] = w->tone[clampi((v + 8) >> 4, 0, 255)];
    }
}
static void chroma_line(vhs_ws *w, signed char *line, int gain, int offset)
{
    int *a = w->ra + RPAD, *b = w->rb + RPAD, i;
    for (i = 0; i < CW; i++) a[i] = line[i] * 16;
    edges(a, CW, 2);
    for (i = 0; i < CW; i++) b[i] = (a[i - 2] + 4 * a[i - 1] + 6 * a[i] + 4 * a[i + 1] + a[i + 2] + 8) >> 4;
    soften121(b, a, CW, 1);
    for (i = 0; i < CW; i++) line[i] = (signed char)clampi((((b[i] * gain) >> 8) + offset + 8) >> 4, -128, 127);
}
/* The sideways offset of every tape line: a slow wave over about 20 lines
 * (the edge wave) and a little jitter; the tracking band and the head
 * switching add to it below. */
static void wave_lines(vhs_ws *w, unsigned tape)
{
    int *a = w->ra + RPAD, *b = w->rb + RPAD, i;
    for (i = 0; i < SH; i++) a[i] = gauss(w);
    soften121(a, b, SH, 128);            /* sigma 8 lines: 0.188 of the deviation is left */
    for (i = 0; i < SH; i++)
        w->jit[i] = (short)(((a[i] * (int)wave[tape]) >> 12) + ((gauss(w) * (int)wave_jitter) >> 12));
}
static void add_jit(vhs_ws *w, int line, int d) { w->jit[line] = (short)clampi(w->jit[line] + d, -JIT_MAX, JIT_MAX); }
static void tracking_band(vhs_ws *w, unsigned t0, unsigned wear)
{
    unsigned th = 6 + (14 * wear >> 8), i;
    int *snow = w->ra + RPAD, *t = w->rb + RPAD, x;
    for (i = 0; i < th && t0 + i < SH; i++) {
        unsigned char *line = w->y + (size_t)(t0 + i) * YS + PAD;
        int q = (int)((2 * i + 1) * 256 / th) - 256, f = 256 - (q < 0 ? -q : q);   /* strongest mid-band */
        unsigned p = (unsigned)f * 90u;
        add_jit(w, (int)(t0 + i), ((((gauss(w) * 96) / 148) * f >> 8) * (int)wear >> 8) + ((128 * f >> 8) * (int)wear >> 8));
        for (x = 0; x < SW; x++) snow[x] = (rnd(w) >> 16) < p ? 90 + gauss(w) * 40 / 148 : 0;
        edges(snow, SW, 1);
        for (x = 0; x < SW; x++) t[x] = (snow[x - 1] + snow[x] + snow[x + 1]) / 3;
        for (x = 0; x < SW; x++) line[x] = (unsigned char)clampi(line[x] + t[x], 0, 255);
    }
}
/* Dropouts: streaks where the tape lost its coating, flaring white (now
 * and then black) and fading out over 8 to 56 pixels with a ripple. */
static void dropout(vhs_ws *w)
{
    static const unsigned char ripple[7] = {255, 232, 177, 134, 135, 178, 233};   /* 0.75 + 0.25 cos(0.9 k), Q8 (k = 0 counts as 256) */
    unsigned yy = below(w, SH), xx = below(w, SW), len = 8 + below(w, 49), k;
    int target = below(w, 5) ? 235 : 16, a = 256, r = 256 - (int)(768 / len);
    unsigned char *line = w->y + (size_t)yy * YS + PAD;
    for (k = 0; k < len && xx + k < SW; k++) {
        int amp = (a * (k % 7 ? ripple[k % 7] : 256)) >> 8, y = line[xx + k];
        line[xx + k] = (unsigned char)clampi(y + (((target - y) * amp) >> 8), 0, 255);
        a = (a * r) >> 8;
    }
}

static void tape(vhs_ws *w, const film_vhs_settings *s, const film_vhs_date *date)
{
    unsigned l, i, t = s->tape;
    int ln = (int)(luma_noise[t] * speed_noise[s->speed] >> 8), cn = (int)(chroma_noise[t] * speed_noise[s->speed] >> 8);
    record_date(w, s, date);             /* recorded with the picture, so damaged with it */
    for (l = 0; l < SH; l++) luma_line(w, w->y + (size_t)l * YS + PAD, s->speed);
    for (l = 0; l < CH; l++) {
        chroma_line(w, w->u + (size_t)l * CS + CPAD, colour_gain[s->colour][0], colour_offset[s->colour][0]);
        chroma_line(w, w->v + (size_t)l * CS + CPAD, colour_gain[s->colour][1], colour_offset[s->colour][1]);
    }
    /* The VCR's delay line: each line's colour is the mean of its own and
     * the line above it in its field (two frame lines up), so colour edges
     * smear softly down the picture. Bottom up, so each reads the original. */
    for (l = CH - 1; l >= 2; l--) {
        signed char *u = w->u + (size_t)l * CS + CPAD, *v = w->v + (size_t)l * CS + CPAD;
        const signed char *pu = u - 2 * CS, *pv = v - 2 * CS;
        int x;
        for (x = 0; x < CW; x++) { u[x] = (signed char)((u[x] + pu[x]) >> 1); v[x] = (signed char)((v[x] + pv[x]) >> 1); }
    }
    /* Each line's hue a little off (a small turn of U and V), and now and
     * then a line that loses its colour. */
    for (l = 0; l < CH; l++) {
        signed char *u = w->u + (size_t)l * CS + CPAD, *v = w->v + (size_t)l * CS + CPAD;
        int th = (gauss(w) * (int)hue_jitter[t]) / 148, x;
        for (x = 0; x < CW; x++) {
            int uu = u[x], vv = v[x];
            u[x] = (signed char)clampi(uu - ((th * vv) >> 12), -128, 127);
            v[x] = (signed char)clampi(vv + ((th * uu) >> 12), -128, 127);
        }
    }
    for (i = 0; i < colour_loss[t]; i++) {
        unsigned yy = below(w, CH);
        signed char *u = w->u + (size_t)yy * CS + CPAD, *v = w->v + (size_t)yy * CS + CPAD;
        int x;
        for (x = 0; x < CW; x++) { u[x] = (signed char)(u[x] * 38 / 256); v[x] = (signed char)(v[x] * 38 / 256); }
    }
    wave_lines(w, t);
    /* Noise along the lines: luma (more in the dark), colour in long streaks. */
    for (l = 0; l < SH; l++) {
        unsigned char *line = w->y + (size_t)l * YS + PAD;
        int *a = w->ra + RPAD, k;
        for (k = 0; k < SW; k++) a[k] = gauss(w);
        edges(a, SW, 1);
        for (k = 0; k < SW; k++) {
            int n = (a[k - 1] + 2 * a[k] + a[k + 1]) >> 2, dark = 358 - line[k];
            line[k] = (unsigned char)clampi(line[k] + ((((n * ln) >> 12) * dark) >> 8), 0, 255);
        }
    }
    for (l = 0; l < CH; l++) {
        signed char *ch[2] = {w->u + (size_t)l * CS + CPAD, w->v + (size_t)l * CS + CPAD};
        for (i = 0; i < 2; i++) {
            int k0 = (gauss(w) * cn) >> 12, k1, x;
            for (x = 0; x < CW; x += 3) {
                int j;
                k1 = (gauss(w) * cn) >> 12;
                for (j = 0; j < 3 && x + j < CW; j++)
                    ch[i][x + j] = (signed char)clampi(ch[i][x + j] + (k0 * (3 - j) + k1 * j) / 3, -128, 127);
                k0 = k1;
            }
        }
    }
    for (i = 0; i < (unsigned)dropouts[t]; i++) dropout(w);
    if (tracking[t]) {
        tracking_band(w, 298 + below(w, 48), tracking[t]);
        if (t == FILM_VHS_CHEWED) tracking_band(w, 60 + below(w, 150), tracking[t] / 2);
    }
    /* Head switching: the last 10 lines bend sideways into noise, up to 30
     * px at the bottom; the first of them bends only near its end. */
    for (i = 0; i < 10; i++) {
        static const short bend[10] = {0, 43, 79, 121, 170, 223, 281, 343, 410, 480};   /* 30 px x ((i + 1) / 10)^1.5, 1/16 */
        unsigned char *line = w->y + (size_t)(SH - 10 + i) * YS + PAD;
        int x;
        if (!i) for (x = SW - 1; x >= SW * 9 / 10 + 3; x--) line[x] = line[x - 3];
        else add_jit(w, (int)(SH - 10 + i), bend[i] + ((gauss(w) * 16) / 148));
        for (x = 0; x < SW; x++) line[x] = (unsigned char)clampi(line[x] + ((gauss(w) * (int)(i + 1) * 39) >> 12), 0, 255);
    }
    /* The pads past each line's ends, for the offsets to read: the line's
     * own ends, and black where the head-switching lines move away from the
     * left (the line's start falls in the blanking). */
    for (l = 0; l < SH; l++) {
        unsigned char *line = w->y + (size_t)l * YS, left = l >= SH - 9 ? 16 : line[PAD];
        for (i = 0; i < PAD; i++) { line[i] = left; line[PAD + SW + i] = line[PAD + SW - 1]; }
    }
    for (l = 0; l < CH; l++) {
        signed char *u = w->u + (size_t)l * CS, *v = w->v + (size_t)l * CS;
        int blank = l >= SH - 9;
        for (i = 0; i < CPAD; i++) {
            u[i] = blank ? 0 : u[CPAD]; u[CPAD + CW + i] = u[CPAD + CW - 1];
            v[i] = blank ? 0 : v[CPAD]; v[CPAD + CW + i] = v[CPAD + CW - 1];
        }
    }
}

/* ---- Pass 3: back up to the frame -------------------------------------- */
/* The stretched lines hold two pixels in a word, one 8-bit value in each
 * 16-bit half: a word times a weight of up to 256 stays inside its halves,
 * so one multiply blends both pixels, and the blend of two lines leaves
 * the results in bits 8-15 and 24-31, where UYVY wants its two lumas.
 * Colour is held the same way, U and V offset by 128. */
/* Tape line l stretched across W pixels, two to a word, with its offset. */
static void stretch_luma(vhs_ws *w, unsigned l, unsigned W, unsigned *out)
{
    const unsigned char *line = w->y + (size_t)l * YS + PAD;
    unsigned step = ((unsigned)SW << 16) / W, p, P = W / 2;
    int pos = (int)(step / 2) - 32768 - w->jit[l] * 4096;
    for (p = 0; p < P; p++) {
        int i = pos >> 16, f = (pos >> 8) & 255, y0, y1;
        y0 = (line[i] * (256 - f) + line[i + 1] * f + 128) >> 8;
        pos += (int)step; i = pos >> 16; f = (pos >> 8) & 255;
        y1 = (line[i] * (256 - f) + line[i + 1] * f + 128) >> 8;
        pos += (int)step;
        out[p] = (unsigned)y0 | (unsigned)y1 << 16;
    }
}
/* Its colour across W / 2 pairs, U + 128 and V + 128 to a word: the same
 * offset, and late by the speed's delay, as a VCR's colour trails. */
static void stretch_chroma(vhs_ws *w, unsigned l, unsigned W, int delay, unsigned *out)
{
    const signed char *u = w->u + (size_t)l * CS + CPAD, *v = w->v + (size_t)l * CS + CPAD;
    unsigned P = W / 2, step = ((unsigned)CW << 16) / P, p;
    int pos = (int)(step / 2) - 32768 - w->jit[l] * 1024 - delay * 16384;
    for (p = 0; p < P; p++, pos += (int)step) {
        int i = pos >> 16, f = (pos >> 8) & 255;
        int cu = ((u[i] * (256 - f) + u[i + 1] * f + 128) >> 8) + 128, cv = ((v[i] * (256 - f) + v[i + 1] * f + 128) >> 8) + 128;
        out[p] = (unsigned)cu | (unsigned)cv << 16;
    }
}
/* One frame row from the two lines around it (weights: the first's in
 * the low half, the second's in the high half). A function of its own, so
 * the loop keeps all it needs in registers. */
static void __attribute__((noinline)) blend_row(unsigned *row, unsigned *end, const unsigned *a, const unsigned *b,
                                                const unsigned *c, const unsigned *e, unsigned yw, unsigned cw)
{
    unsigned wa = yw & 0xffffu, wb = yw >> 16, ka = cw & 0xffffu, kb = cw >> 16;
    while (row < end) {
        unsigned y = *a++ * wa + *b++ * wb, k = *c++ * ka + *e++ * kb;
        *row++ = (y & 0xff00ff00u) | (((k >> 8) & 0x00ff00ffu) ^ 0x00800080u);
    }
}
static void upscale(vhs_ws *w, unsigned char *frame, unsigned W, unsigned H, unsigned stride, unsigned speed,
                    void (*progress)(unsigned, unsigned))
{
    int have = -2, delay = chroma_delay[speed];
    unsigned oy, P = W / 2;
    unsigned *ya = w->hy[0], *yb = w->hy[1], *ca = w->hc[0], *cb = w->hc[1];
    for (oy = 0; oy < H; oy++) {
        /* The row's place among the tape lines (centres at l + 0.5), Q8. */
        int py = (int)(((2 * oy + 1) * (unsigned)SH * 128u) / H) - 128, l, f, m, d;
        unsigned wa, wb;
        unsigned *row = (unsigned *)(void *)(frame + (size_t)oy * stride);
        if (py < 0) py = 0;
        l = py >> 8; f = py & 255;
        if (l > SH - 2) { l = SH - 2; f = 255; }
        if (l != have) {
            if (l == have + 1) {
                unsigned *t = ya; ya = yb; yb = t; t = ca; ca = cb; cb = t;
            } else {
                stretch_luma(w, (unsigned)l, W, ya); stretch_chroma(w, (unsigned)l, W, delay, ca);
            }
            stretch_luma(w, (unsigned)l + 1, W, yb); stretch_chroma(w, (unsigned)l + 1, W, delay, cb);
            have = l;
        }
        /* A touch darker between the lines (247/256 midway, full on a
         * line), folded into the two lines' weights (they add up to 256 at
         * most, so no half overflows and no result needs a clamp). */
        d = 2 * f - 256;
        m = 247 + ((9 * d * d) >> 16);
        wa = (unsigned)(((256 - f) * m) >> 8); wb = (unsigned)((f * m) >> 8);
        blend_row(row, row + P, ya, yb, ca, cb, wa | wb << 16, (unsigned)(256 - f) | (unsigned)f << 16);
        if (progress && (oy & 31u) == 31u) progress(H / 2 + (oy + 1) / 2, H);
    }
}

int film_vhs_render(unsigned char *frame, unsigned width, unsigned height, unsigned stride,
                    const film_vhs_settings *s, const film_vhs_date *date, unsigned seed,
                    void *work, size_t work_bytes, void (*progress)(unsigned, unsigned))
{
    vhs_ws w;
    unsigned n;
    if (!frame || !work || !film_vhs_valid(s) || width < SW || width > FILM_VHS_MAX || (width & 1u) || height < SH ||
        height > FILM_VHS_MAX || (stride & 3u) || stride < width * 2u || ((size_t)frame & 3u) || ((size_t)work & 3u) ||
        work_bytes < film_vhs_work_size())
        return -1;
    carve(&w, (unsigned char *)work);
    w.rng = seed * 2654435761u ^ 0x9e3779b9u;
    if (!w.rng) w.rng = 1;
    w.recip[0] = 0;
    for (n = 1; n < 256; n++) w.recip[n] = (65536u + n / 2) / n;
    tone_table(w.tone, s->colour);
    downscale(&w, frame, width, height, stride, progress);
    tape(&w, s, date);
    if (progress) progress(height / 2, height);
    upscale(&w, frame, width, height, stride, s->speed, progress);
    if (s->display == FILM_VHS_DISPLAY_PLAY || s->display == FILM_VHS_DISPLAY_BOTH)
        play_text(&w, frame, width, height, stride);   /* the line buffers are free again */
    if (progress) progress(height, height);
    return 0;
}
