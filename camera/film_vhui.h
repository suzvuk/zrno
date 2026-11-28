/* SPDX-License-Identifier: GPL-2.0-or-later */
/* GPL-2.0-or-later. VHS on the camera: its settings (CHDK/FILM/VHS.CFG),
 * its Zrno menu rows and the shot (film_vhs.c has the kernel). The engine
 * switch belongs to film_gbui.c, which calls in here while VHS is the
 * engine. VHS has no live picture of its own: the live view is Canon's,
 * and the tape is added after the shot, as Film's effects are. */
#ifndef FILM_VHUI_H
#define FILM_VHUI_H
#include "film_vhs.h"

/* SpyTask (from film_gbui_poll): load the settings once, store changes,
 * and allocate the shot's workspace while active is nonzero. */
void film_vhui_poll(int active);
/* 1 when the workspace is allocated. */
int film_vhui_ready(void);

/* Menu rows (CHDK enum callbacks). */
const char *film_vhui_menu_tape(int change, int arg);
const char *film_vhui_menu_speed(int change, int arg);
const char *film_vhui_menu_colour(int change, int arg);
const char *film_vhui_menu_display(int change, int arg);
const char *film_vhui_menu_style(int change, int arg);

/* The shot: arm copies the settings and reads the date and time the
 * camcorder records (1 when ready); render puts the whole frame on tape in Canon's develop task. Returns 0, or a negative code. */
int film_vhui_arm(unsigned seed);
int film_vhui_render(unsigned char *frame, unsigned width, unsigned height, unsigned stride,
                     void (*progress)(unsigned, unsigned));
/* What the developing panel says while the armed shot is on tape. */
const char *film_vhui_stage_text(void);
/* Looks (film_lut.c, the keyboard task): the settings the rows show, and
 * setting them all at once (a value out of range is left as it is). */
void film_vhui_get(film_vhs_settings *s);
void film_vhui_set(const film_vhs_settings *s);
#endif
