/* SPDX-License-Identifier: GPL-2.0-or-later */
/* GPL-2.0-or-later. Sort on the camera (see film_soui.h). Menu callbacks
 * only change the settings; SpyTask stores them and allocates the
 * workspace. The develop task sorts a shot from a copy taken when it was
 * armed. */
#include "camera_info.h"
#include "conf.h"
#include "clock.h"
#include "shooting.h"
#include "film_soui.h"
#include "film_ui.h"

#define CFG_FILE "A/CHDK/FILM/SORT.CFG"
#define CFG_TMP "A/CHDK/FILM/SORT.TMP"
/* Defaults: the classic look, the highlights pulled down into the frame
 * as long ragged streaks. */
static film_sort_settings set = {FILM_SORT_DOWN, FILM_SORT_BRIGHTNESS, FILM_SORT_HIGHLIGHTS, 1, 2};
static int dirty;
static unsigned dirty_tick;

/* ---- Settings file, 16 bytes: "G12SO01" 0, direction, key, range,
 * amount, length, 2 spare, a byte sum. Missing or invalid: defaults. */
static unsigned char sum(const unsigned char *p, int n) { unsigned s = 0x3c; while (n--) s += *p++; return (unsigned char)s; }
static void load_settings(void)
{
    unsigned char rec[16];
    film_sort_settings n;
    int fd = open(CFG_FILE, O_RDONLY, 0), got;
    if (fd < 0) return;
    got = read(fd, rec, 16);
    close(fd);
    if (got != 16 || memcmp(rec, "G12SO01", 8) || rec[15] != sum(rec, 15)) return;
    n.direction = rec[8]; n.key = rec[9]; n.range = rec[10]; n.amount = rec[11]; n.length = rec[12];
    if (film_sort_valid(&n)) set = n;
}
static void store(void)
{
    unsigned char rec[16];
    int fd = open(CFG_TMP, O_WRONLY | O_CREAT | O_TRUNC, 0777), w;
    if (fd < 0) return;
    memset(rec, 0, 16);
    memcpy(rec, "G12SO01", 8);
    rec[8] = set.direction; rec[9] = set.key; rec[10] = set.range; rec[11] = set.amount; rec[12] = set.length;
    rec[15] = sum(rec, 15);
    w = write(fd, rec, 16);
    if (close(fd) || w != 16) { remove(CFG_TMP); return; }
    remove(CFG_FILE);
    rename(CFG_TMP, CFG_FILE);
}

/* ---- Workspace: about 110 KB for an L frame (a strip of eight columns,
 * a line's keys and the hue table). Allocated once Sort is chosen and
 * kept after, as Print's tables are. */
#define MAX_W 3648
#define MAX_H 2736
static unsigned char *work;
static size_t work_bytes;
static int alloc_failed;
int film_soui_ready(void) { return work != 0; }

void film_soui_poll(int active)
{
    static int loaded;
    if (!loaded) { loaded = 1; load_settings(); }
    if (active && !work && !alloc_failed && !shooting_in_progress()) {
        work_bytes = film_sort_work_size(MAX_W, MAX_H);
        work = malloc(work_bytes);
        alloc_failed = !work;
    }
    if (dirty && (unsigned)get_tick_count() - dirty_tick > 1000u && !shooting_in_progress() && !film_ui_busy()) {
        dirty = 0;
        store();
    }
}
static void changed(void) { dirty = 1; dirty_tick = get_tick_count(); }

/* ---- Menu rows ----------------------------------------------------------- */
static unsigned char step(unsigned char v, int change, int n) { return (unsigned char)((v + change % n + n) % n); }
/* Amount and Length step to their ends rather than wrapping round, as
 * ZrnoBoy's contrast does: Max is not one step from Low. */
static unsigned char clamp_step(unsigned char v, int change, int n) { int c = v + change; return (unsigned char)(c < 0 ? 0 : c >= n ? n - 1 : c); }
#define ROW(fn, field, count, stepfn, namefn) \
    const char *fn(int change, int arg) \
    { \
        (void)arg; \
        if (change) { set.field = stepfn(set.field, change, count); changed(); } \
        return namefn(set.field); \
    }
ROW(film_soui_menu_direction, direction, FILM_SORT_DIRECTIONS, step, film_sort_direction_name)
ROW(film_soui_menu_key, key, FILM_SORT_KEYS, step, film_sort_key_name)
ROW(film_soui_menu_range, range, FILM_SORT_RANGES, step, film_sort_range_name)
ROW(film_soui_menu_amount, amount, FILM_SORT_AMOUNTS, clamp_step, film_sort_amount_name)
ROW(film_soui_menu_length, length, FILM_SORT_LENGTHS, clamp_step, film_sort_length_name)

void film_soui_get(film_sort_settings *s) { *s = set; }
void film_soui_set(const film_sort_settings *s)
{
    film_sort_settings n = set;
    if (s->direction < FILM_SORT_DIRECTIONS) n.direction = s->direction;
    if (s->key < FILM_SORT_KEYS) n.key = s->key;
    if (s->range < FILM_SORT_RANGES) n.range = s->range;
    if (s->amount < FILM_SORT_AMOUNTS) n.amount = s->amount;
    if (s->length < FILM_SORT_LENGTHS) n.length = s->length;
    if (memcmp(&n, &set, sizeof(n))) { set = n; changed(); }
}

/* ---- The shot ------------------------------------------------------------ */
static film_sort_settings shot_set;
static unsigned shot_seed;
static volatile int shot_armed;
int film_soui_arm(unsigned seed)
{
    shot_set = set;
    shot_seed = seed;
    shot_armed = work != 0;
    return shot_armed;
}
int film_soui_render(unsigned char *frame, unsigned width, unsigned height, unsigned stride,
                     void (*progress)(unsigned, unsigned))
{
    int rc;
    if (!shot_armed || !work) return -130;
    rc = film_sort_render(frame, width, height, stride, &shot_set, shot_seed, work, work_bytes, progress);
    shot_armed = 0;
    return rc ? -131 : 0;
}
const char *film_soui_stage_text(void)
{
    static const char *const text[FILM_SORT_KEYS] = {"Sorting by brightness", "Sorting by hue", "Sorting by saturation"};
    return shot_set.key < FILM_SORT_KEYS ? text[shot_set.key] : "Sorting";
}
