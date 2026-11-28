/* SPDX-License-Identifier: GPL-2.0-or-later */
/* GPL-2.0-or-later. Sort: the fifth engine, pixel sorting. Runs of pixels
 * along each row or column are picked by their brightness (the highlights,
 * the shadows, the midtones, or everything between strong edges) and each
 * run is sorted, so the photo smears into streaks of graded colour. Every
 * pixel of the photo is kept, only moved: the colours stay the scene's, so
 * Canon's colour table applies after as usual.
 *
 * The frame is signed UYVY 4:2:2. A pair of pixels shares one colour, so
 * the kernel moves whole pairs (one 32-bit word, U Y0 V Y1) and every edge
 * it makes starts on an even column. Kernels only: no allocation, no file
 * I/O, no divide in pixel loops. */
#ifndef FILM_SORT_H
#define FILM_SORT_H
#include <stddef.h>

enum {
    FILM_SORT_DIRECTIONS = 4,      /* Right, Left, Down, Up: where the bright end of a streak points */
    FILM_SORT_KEYS = 3,            /* Brightness, Hue, Saturation */
    FILM_SORT_RANGES = 4,          /* Highlights, Shadows, Midtones, Edges */
    FILM_SORT_AMOUNTS = 4,         /* Low, Mid, High, Max */
    FILM_SORT_LENGTHS = 4          /* Short, Medium, Long, Full */
};
enum { FILM_SORT_RIGHT, FILM_SORT_LEFT, FILM_SORT_DOWN, FILM_SORT_UP };
enum { FILM_SORT_BRIGHTNESS, FILM_SORT_HUE, FILM_SORT_SATURATION };
enum { FILM_SORT_HIGHLIGHTS, FILM_SORT_SHADOWS, FILM_SORT_MIDTONES, FILM_SORT_EDGES };

/* The menu's rows, in its order. */
typedef struct {
    unsigned char direction, key, range, amount, length;
} film_sort_settings;

const char *film_sort_direction_name(unsigned v);
const char *film_sort_key_name(unsigned v);
const char *film_sort_range_name(unsigned v);
const char *film_sort_amount_name(unsigned v);
const char *film_sort_length_name(unsigned v);
/* 1 when every field is in range. */
int film_sort_valid(const film_sort_settings *s);

/* The key a pair sorts by (0..255), as the kernel computes it: brightness
 * is the pair's mean luma; hue runs red, yellow, green, cyan, blue,
 * magenta from 0; saturation is the colour's distance from grey. */
unsigned film_sort_key(unsigned key, unsigned y0, unsigned y1, int u, int v);
/* Whether a pair of brightness b is in the range (Edges: always). */
int film_sort_in_range(unsigned range, unsigned amount, unsigned b);

/* Workspace for frames up to width x height. */
size_t film_sort_work_size(unsigned width, unsigned height);
/* Sort the whole frame (signed UYVY422, width even, stride a multiple of
 * 4, frame word aligned) in place. seed varies the streaks' lengths per
 * shot. progress (rows or columns done, scaled to height) every 32 rows
 * or so. Returns 0, or -1 for bad arguments or too little workspace. */
int film_sort_render(unsigned char *frame, unsigned width, unsigned height, unsigned stride,
                     const film_sort_settings *s, unsigned seed,
                     void *work, size_t work_bytes, void (*progress)(unsigned, unsigned));
#endif
