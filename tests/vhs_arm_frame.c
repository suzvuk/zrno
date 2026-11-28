/* SPDX-License-Identifier: GPL-2.0-or-later */
/* VHS on the ARM946E-S: a frame of width x height at FRAME through the
 * tape, settings packed in code (tape, speed, colour, display, date style,
 * a hex digit each), for tests/bench_vhs_arm.py. */
#include "film_vhs.h"
static unsigned work[660 * 1024 / 4];
void frame(unsigned width, unsigned height, unsigned char *f, unsigned code)
{
    film_vhs_settings s;
    film_vhs_date d = {2026, 11, 12, 15, 42};
    s.tape = (unsigned char)(code >> 16 & 15u); s.speed = (unsigned char)(code >> 12 & 15u);
    s.colour = (unsigned char)(code >> 8 & 15u); s.display = (unsigned char)(code >> 4 & 15u); s.style = (unsigned char)(code & 15u);
    film_vhs_render(f, width, height, width * 2, &s, &d, 1234, work, sizeof(work), 0);
}
