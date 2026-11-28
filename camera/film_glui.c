/* SPDX-License-Identifier: GPL-2.0-or-later */
/* GPL-2.0-or-later. Glitch on the camera (see film_glui.h). Menu callbacks
 * only change the settings; SpyTask stores them and allocates the
 * workspace. The develop task breaks a shot from a copy taken when it was
 * armed. */
#include "camera_info.h"
#include "conf.h"
#include "clock.h"
#include "shooting.h"
#include "film_glui.h"
#include "film_ui.h"

#define CFG_FILE "A/CHDK/FILM/GLITCH.CFG"
#define CFG_TMP "A/CHDK/FILM/GLITCH.TMP"
/* The file's name while the engine was Sort alone: read when GLITCH.CFG is
 * missing (its five rows are Sort's), never written or removed. */
#define CFG_OLD "A/CHDK/FILM/SORT.CFG"
static film_glitch_settings set;
static int dirty, mode_changed, defaults_set;
static unsigned dirty_tick;
static void defaults(void) { if (!defaults_set) { defaults_set = 1; film_glitch_defaults(&set); } }

/* ---- Settings file, 32 bytes: "G12GL01" 0, the 18 fields (film_glitch.h's
 * order: the mode, then every mode's rows), 5 spare, a byte sum. SORT.CFG,
 * 16 bytes: "G12SO01" 0, Sort's five rows, 2 spare, a byte sum. Missing or
 * invalid: defaults. */
static unsigned char sum(const unsigned char *p, int n, unsigned s) { while (n--) s += *p++; return (unsigned char)s; }
static void load_settings(void)
{
    unsigned char rec[32];
    film_glitch_settings n;
    int fd = open(CFG_FILE, O_RDONLY, 0), got, i;
    defaults();
    n = set;
    if (fd >= 0) {
        got = read(fd, rec, 32);
        close(fd);
        if (got != 32 || memcmp(rec, "G12GL01", 8) || rec[31] != sum(rec, 31, 0x47)) return;
        for (i = 0; i < FILM_GLITCH_FIELDS; i++) n.v[i] = rec[8 + i];
    } else {
        fd = open(CFG_OLD, O_RDONLY, 0);
        if (fd < 0) return;
        got = read(fd, rec, 16);
        close(fd);
        if (got != 16 || memcmp(rec, "G12SO01", 8) || rec[15] != sum(rec, 15, 0x3c)) return;
        n.v[FILM_GLITCH_MODE] = FILM_GLITCH_SORT;
        for (i = 0; i < 5; i++) n.v[FILM_GLITCH_SORT_DIRECTION + i] = rec[8 + i];
    }
    if (film_glitch_valid(&n)) set = n;
}
static void store(void)
{
    unsigned char rec[32];
    int fd = open(CFG_TMP, O_WRONLY | O_CREAT | O_TRUNC, 0777), w, i;
    if (fd < 0) return;
    memset(rec, 0, 32);
    memcpy(rec, "G12GL01", 8);
    for (i = 0; i < FILM_GLITCH_FIELDS; i++) rec[8 + i] = set.v[i];
    rec[31] = sum(rec, 31, 0x47);
    w = write(fd, rec, 32);
    if (close(fd) || w != 32) { remove(CFG_TMP); return; }
    remove(CFG_FILE);
    rename(CFG_TMP, CFG_FILE);
}

/* ---- Workspace: about 110 KB for an L frame (Sort's: a strip of eight
 * columns, a line's keys and the hue table; the other modes need none).
 * Allocated once Glitch is chosen and kept after, as Print's tables are. */
#define MAX_W 3648
#define MAX_H 2736
static unsigned char *work;
static size_t work_bytes;
static int alloc_failed;
int film_glui_ready(void) { return work != 0; }

void film_glui_poll(int active)
{
    static int loaded;
    if (!loaded) { loaded = 1; load_settings(); }
    if (active && !work && !alloc_failed && !shooting_in_progress()) {
        work_bytes = film_glitch_work_size(MAX_W, MAX_H);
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
/* Amounts, sizes, lengths and levels step to their ends rather than
 * wrapping round (Max is not one step from Low); the others wrap. */
const char *film_glui_menu_field(int change, int arg)
{
    unsigned f = (unsigned)arg, n;
    defaults();
    if (f >= FILM_GLITCH_FIELDS) return "?";
    n = film_glitch_values(f);
    if (change) {
        int c = set.v[f] + change;
        if (film_glitch_stops(f)) c = c < 0 ? 0 : c >= (int)n ? (int)n - 1 : c;
        else c = (c % (int)n + (int)n) % (int)n;
        if (c != set.v[f]) {
            set.v[f] = (unsigned char)c;
            if (f == FILM_GLITCH_MODE) mode_changed = 1;
            changed();
        }
    }
    return film_glitch_value_name(f, set.v[f]);
}
int film_glui_mode_changed(void) { int c = mode_changed; mode_changed = 0; return c; }
unsigned film_glui_mode(void) { defaults(); return set.v[FILM_GLITCH_MODE]; }

void film_glui_get(film_glitch_settings *s) { defaults(); *s = set; }
void film_glui_set(const film_glitch_settings *s)
{
    film_glitch_settings n;
    unsigned f;
    defaults();
    n = set;
    for (f = 0; f < FILM_GLITCH_FIELDS; f++)
        if (s->v[f] < film_glitch_values(f)) n.v[f] = s->v[f];
    if (!memcmp(&n, &set, sizeof(n))) return;
    if (n.v[FILM_GLITCH_MODE] != set.v[FILM_GLITCH_MODE]) mode_changed = 1;
    set = n;
    changed();
}

/* ---- The shot ------------------------------------------------------------ */
static film_glitch_settings shot_set;
static unsigned shot_seed;
static volatile int shot_armed;
int film_glui_arm(unsigned seed)
{
    defaults();
    shot_set = set;
    shot_seed = seed;
    shot_armed = work != 0;
    return shot_armed;
}
int film_glui_render(unsigned char *frame, unsigned width, unsigned height, unsigned stride,
                     void (*progress)(unsigned, unsigned))
{
    int rc;
    if (!shot_armed || !work) return -130;
    rc = film_glitch_render(frame, width, height, stride, &shot_set, shot_seed, work, work_bytes, progress);
    shot_armed = 0;
    return rc ? -131 : 0;
}
const char *film_glui_stage_text(void)
{
    static const char *const sort_text[FILM_SORT_KEYS] = {"Sorting by brightness", "Sorting by hue", "Sorting by saturation"};
    static const char *const text[FILM_GLITCH_MODES] = {"Sorting", "Dragging the pixels", "Crushing the bits", "Splitting the colour", "Breaking the blocks"};
    unsigned m = shot_set.v[FILM_GLITCH_MODE];
    if (m == FILM_GLITCH_SORT && shot_set.v[FILM_GLITCH_SORT_KEY] < FILM_SORT_KEYS) return sort_text[shot_set.v[FILM_GLITCH_SORT_KEY]];
    return m < FILM_GLITCH_MODES ? text[m] : "Glitching";
}
