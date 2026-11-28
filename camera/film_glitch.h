/* SPDX-License-Identifier: GPL-2.0-or-later */
/* GPL-2.0-or-later. Glitch: the fifth engine, five ways of breaking a
 * photo, each a mode with rows of its own:
 *   Sort      runs of pixels sorted into streaks (film_sort.c);
 *   Drag      bands of the picture stretched from one line to the edge;
 *   Bitcrush  brightness and colour cut to a few levels, bright tones
 *             wrapping round to dark;
 *   Split     the colour slid away from the brightness;
 *   Blocks    a broken JPEG: after each corrupt spot the rest of the
 *             picture slips along by whole blocks and takes a colour cast.
 *
 * The frame is signed UYVY 4:2:2: every mode moves or changes whole pairs
 * (one 32-bit word, U Y0 V Y1), so a pair keeps one colour and every edge
 * starts on an even column. All but Sort work in place without a
 * workspace. Kernels only: no allocation, no file I/O, no divide in pixel
 * loops. */
#ifndef FILM_GLITCH_H
#define FILM_GLITCH_H
#include <stddef.h>
#include "film_sort.h"

/* The modes, in the menu's order. */
enum { FILM_GLITCH_SORT, FILM_GLITCH_DRAG, FILM_GLITCH_BITCRUSH, FILM_GLITCH_SPLIT, FILM_GLITCH_BLOCKS, FILM_GLITCH_MODES };

/* The settings, one byte a row, every mode's rows kept: the mode, then
 * Sort's five (film_sort_settings' order), then the others' (in the order
 * the modes were written, which the settings file keeps). */
enum {
    FILM_GLITCH_MODE,
    FILM_GLITCH_SORT_DIRECTION, FILM_GLITCH_SORT_KEY, FILM_GLITCH_SORT_RANGE, FILM_GLITCH_SORT_AMOUNT, FILM_GLITCH_SORT_LENGTH,
    FILM_GLITCH_BLOCK_AMOUNT, FILM_GLITCH_BLOCK_SIZE, FILM_GLITCH_BLOCK_COLOUR,
    FILM_GLITCH_CRUSH_LEVELS, FILM_GLITCH_CRUSH_COLOUR, FILM_GLITCH_CRUSH_WRAP,
    FILM_GLITCH_SPLIT_AMOUNT, FILM_GLITCH_SPLIT_DIRECTION,
    FILM_GLITCH_DRAG_DIRECTION, FILM_GLITCH_DRAG_BANDS, FILM_GLITCH_DRAG_LENGTH, FILM_GLITCH_DRAG_START,
    FILM_GLITCH_FIELDS
};
typedef struct {
    unsigned char v[FILM_GLITCH_FIELDS];
} film_glitch_settings;

/* A field's values: how many, their names, and whether the row stops at
 * its ends (amounts, lengths, levels) rather than wrapping round. */
unsigned film_glitch_values(unsigned field);
const char *film_glitch_value_name(unsigned field, unsigned v);
int film_glitch_stops(unsigned field);
/* The mode a field belongs to (the mode row itself: FILM_GLITCH_MODES). */
unsigned film_glitch_field_mode(unsigned field);
/* 1 when every field is in range. */
int film_glitch_valid(const film_glitch_settings *s);
/* The defaults (Sort with film_sort's own, and each mode's middle). */
void film_glitch_defaults(film_glitch_settings *s);

/* Workspace for frames up to width x height (Sort's; the others need none). */
size_t film_glitch_work_size(unsigned width, unsigned height);
/* The whole frame (signed UYVY422, width even, stride a multiple of 4,
 * frame word aligned) in place, in the settings' mode. seed varies the
 * streaks, spots, bands and casts per shot. progress (rows, height) now
 * and then. Returns 0, or -1 for bad arguments or too little workspace. */
int film_glitch_render(unsigned char *frame, unsigned width, unsigned height, unsigned stride,
                       const film_glitch_settings *s, unsigned seed,
                       void *work, size_t work_bytes, void (*progress)(unsigned, unsigned));
#endif
