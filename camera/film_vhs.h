/* SPDX-License-Identifier: GPL-2.0-or-later */
/* GPL-2.0-or-later. VHS: the sixth engine, the photo as a frame of a
 * home video tape. The frame is taken down to the tape's own picture (640
 * x 480, about 240 lines of detail across at SP and 40 of colour), damaged
 * there the way a VCR damages it (soft detail with the playback's edge
 * ringing, colour smeared sideways, late and down the picture, lifted
 * blacks, streaky noise, dropouts, a slow wave in every line, a tracking
 * band and the head-switching tear at the bottom), and drawn back over the
 * whole frame with its lines just showing.
 *
 * A camcorder records its date into the picture, so the date is written
 * into the tape before the damage, in a 12 x 18 dot font as the cameras'
 * display chips had. The VCR's own PLAY is added after, clean.
 *
 * Kernels only: no allocation, no file I/O, no divide in pixel loops. */
#ifndef FILM_VHS_H
#define FILM_VHS_H
#include <stddef.h>

enum {
    FILM_VHS_TAPES = 3,            /* Good, Worn, Chewed */
    FILM_VHS_SPEEDS = 3,           /* SP, LP, EP */
    FILM_VHS_COLOURS = 3,          /* Natural, Warm, Faded */
    FILM_VHS_DISPLAYS = 5,         /* Off, Play, Date, Play + date, Date + time */
    FILM_VHS_STYLES = 3            /* US, US short, Europe */
};
enum { FILM_VHS_GOOD, FILM_VHS_WORN, FILM_VHS_CHEWED };
enum { FILM_VHS_NATURAL, FILM_VHS_WARM, FILM_VHS_FADED };
enum { FILM_VHS_DISPLAY_OFF, FILM_VHS_DISPLAY_PLAY, FILM_VHS_DISPLAY_DATE, FILM_VHS_DISPLAY_BOTH, FILM_VHS_DISPLAY_TIME };
/* The camcorders' date styles: US "NOV. 12 2026" and "PM 3:42" (as Sony
 * wrote it), US short "NOV 12.26" and "PM 3:42" (as JVC wrote it), Europe
 * "12.11.2026" and "15:42". */
enum { FILM_VHS_STYLE_US, FILM_VHS_STYLE_US_SHORT, FILM_VHS_STYLE_EUROPE };

/* The menu's rows, in its order. */
typedef struct {
    unsigned char tape, speed, colour, display, style;
} film_vhs_settings;
/* The date and time the camcorder records (month 1..12; month 0: no date
 * known, none shown). */
typedef struct {
    unsigned short year;
    unsigned char month, day, hour, minute;
} film_vhs_date;

const char *film_vhs_tape_name(unsigned v);
const char *film_vhs_speed_name(unsigned v);
const char *film_vhs_colour_name(unsigned v);
const char *film_vhs_display_name(unsigned v);
const char *film_vhs_style_name(unsigned v);
/* 1 when every field is in range. */
int film_vhs_valid(const film_vhs_settings *s);
/* The camcorder's lines in a style, the time (with_time) above the date:
 * returns how many (0 with no date known). */
unsigned film_vhs_date_lines(const film_vhs_date *d, unsigned style, int with_time, char lines[2][16]);

/* The tape's picture. */
#define FILM_VHS_TAPE_W 640
#define FILM_VHS_TAPE_H 480
/* Frames the kernel takes: width 640 .. 4096 and even, height 480 .. 4096. */
#define FILM_VHS_MAX 4096
size_t film_vhs_work_size(void);
/* The whole frame (signed UYVY422, stride a multiple of 4, frame word
 * aligned) in place. seed varies the noise, dropouts and wave per shot.
 * progress (rows, height) now and then. Returns 0, or -1 for bad
 * arguments or too little workspace. */
int film_vhs_render(unsigned char *frame, unsigned width, unsigned height, unsigned stride,
                    const film_vhs_settings *s, const film_vhs_date *date, unsigned seed,
                    void *work, size_t work_bytes, void (*progress)(unsigned, unsigned));
#endif
