/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Sort on the ARM946E-S: sort a frame of width x rows at FRAME with the
 * settings packed in code (direction, key, range, amount, length, a hex
 * digit each), for tests/bench_sort_arm.py. */
#include "film_sort.h"
static unsigned work[120 * 1024 / 4];
void strip(unsigned rows, unsigned width, unsigned char *frame, unsigned code)
{
    film_sort_settings s;
    s.direction = (unsigned char)(code >> 16 & 15u); s.key = (unsigned char)(code >> 12 & 15u);
    s.range = (unsigned char)(code >> 8 & 15u); s.amount = (unsigned char)(code >> 4 & 15u); s.length = (unsigned char)(code & 15u);
    film_sort_render(frame, width, rows, width * 2, &s, 1234, work, sizeof(work), 0);
}
