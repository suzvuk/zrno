/* SPDX-License-Identifier: GPL-2.0-or-later */
/* GPL-2.0-or-later. Glitch on the camera: its settings
 * (CHDK/FILM/GLITCH.CFG), its Zrno menu rows and the shot (film_glitch.c
 * and film_sort.c have the kernels). The engine switch belongs to
 * film_gbui.c, which calls in here while Glitch is the engine. Glitch has
 * no live picture of its own: the live view is Canon's, and the glitch is
 * added after the shot, as Film's effects are. */
#ifndef FILM_GLUI_H
#define FILM_GLUI_H
#include "film_glitch.h"

/* SpyTask (from film_gbui_poll): load the settings once, store changes,
 * and allocate the shot's workspace while active is nonzero. */
void film_glui_poll(int active);
/* 1 when the workspace is allocated. */
int film_glui_ready(void);

/* Menu rows (CHDK enum callbacks): arg is the field (film_glitch.h). The
 * Mode row switches the rows the menu shows: mode_changed says so
 * (taken: returns it and clears it), mode() is the mode shown. */
const char *film_glui_menu_field(int change, int arg);
int film_glui_mode_changed(void);
unsigned film_glui_mode(void);

/* The shot: arm copies the settings (1 when ready); render breaks the
 * whole frame in Canon's develop task. Returns 0, or a negative code. */
int film_glui_arm(unsigned seed);
int film_glui_render(unsigned char *frame, unsigned width, unsigned height, unsigned stride,
                     void (*progress)(unsigned, unsigned));
/* What the developing panel says while the armed shot is broken. */
const char *film_glui_stage_text(void);
/* Looks (film_lut.c, the keyboard task): the settings the rows show, and
 * setting them all at once (a value out of range is left as it is; a new
 * mode switches the rows as the Mode row does). */
void film_glui_get(film_glitch_settings *s);
void film_glui_set(const film_glitch_settings *s);
#endif
