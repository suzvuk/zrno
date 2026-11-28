/* SPDX-License-Identifier: GPL-2.0-or-later */
/* GPL-2.0-or-later. Sort on the camera: its settings (CHDK/FILM/SORT.CFG),
 * its Zrno menu rows and the shot (film_sort.c has the kernel). The engine
 * switch belongs to film_gbui.c, which calls in here while Sort is the
 * engine. Sort has no live picture of its own: the live view is Canon's,
 * and the sort is added after the shot, as Film's effects are. */
#ifndef FILM_SOUI_H
#define FILM_SOUI_H
#include "film_sort.h"

/* SpyTask (from film_gbui_poll): load the settings once, store changes,
 * and allocate the shot's workspace while active is nonzero. */
void film_soui_poll(int active);
/* 1 when the workspace is allocated. */
int film_soui_ready(void);

/* Menu rows (CHDK enum callbacks). */
const char *film_soui_menu_direction(int change, int arg);
const char *film_soui_menu_key(int change, int arg);
const char *film_soui_menu_range(int change, int arg);
const char *film_soui_menu_amount(int change, int arg);
const char *film_soui_menu_length(int change, int arg);

/* The shot: arm copies the settings (1 when ready to sort); render sorts
 * the whole frame in Canon's develop task. Returns 0, or a negative code. */
int film_soui_arm(unsigned seed);
int film_soui_render(unsigned char *frame, unsigned width, unsigned height, unsigned stride,
                     void (*progress)(unsigned, unsigned));
/* What the developing panel says while the armed shot is sorted. */
const char *film_soui_stage_text(void);
/* Looks (film_lut.c, the keyboard task): the settings the rows show, and
 * setting them all at once (a value out of range is left as it is). */
void film_soui_get(film_sort_settings *s);
void film_soui_set(const film_sort_settings *s);
#endif
