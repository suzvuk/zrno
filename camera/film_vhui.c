/* SPDX-License-Identifier: GPL-2.0-or-later */
/* GPL-2.0-or-later. VHS on the camera (see film_vhui.h). Menu callbacks
 * only change the settings; SpyTask stores them and allocates the
 * workspace. The develop task puts a shot on tape from a copy taken when
 * it was armed. */
#include "camera_info.h"
#include "conf.h"
#include "clock.h"
#include "shooting.h"
#include "film_vhui.h"
#include "time.h"
#include "film_ui.h"

#define CFG_FILE "A/CHDK/FILM/VHS.CFG"
#define CFG_TMP "A/CHDK/FILM/VHS.TMP"
/* Defaults: a tape that has been played a few times, the date showing as a
 * camcorder records it. */
static film_vhs_settings set = {FILM_VHS_WORN, 0, FILM_VHS_NATURAL, FILM_VHS_DISPLAY_DATE, FILM_VHS_STYLE_US};
static int dirty;
static unsigned dirty_tick;

/* ---- Settings file, 16 bytes: "G12VH01" 0, tape, speed, colour, display,
 * date style (0, US, in a file from before the row), 2 spare, a byte sum.
 * Missing or invalid: defaults. */
static unsigned char sum(const unsigned char *p, int n) { unsigned s = 0x6b; while (n--) s += *p++; return (unsigned char)s; }
static void load_settings(void)
{
    unsigned char rec[16];
    film_vhs_settings n;
    int fd = open(CFG_FILE, O_RDONLY, 0), got;
    if (fd < 0) return;
    got = read(fd, rec, 16);
    close(fd);
    if (got != 16 || memcmp(rec, "G12VH01", 8) || rec[15] != sum(rec, 15)) return;
    n.tape = rec[8]; n.speed = rec[9]; n.colour = rec[10]; n.display = rec[11]; n.style = rec[12];
    if (film_vhs_valid(&n)) set = n;
}
static void store(void)
{
    unsigned char rec[16];
    int fd = open(CFG_TMP, O_WRONLY | O_CREAT | O_TRUNC, 0777), w;
    if (fd < 0) return;
    memset(rec, 0, 16);
    memcpy(rec, "G12VH01", 8);
    rec[8] = set.tape; rec[9] = set.speed; rec[10] = set.colour; rec[11] = set.display; rec[12] = set.style;
    rec[15] = sum(rec, 15);
    w = write(fd, rec, 16);
    if (close(fd) || w != 16) { remove(CFG_TMP); return; }
    remove(CFG_FILE);
    rename(CFG_TMP, CFG_FILE);
}

/* ---- Workspace: about 590 KB (the tape's 640 x 480 picture and a few
 * lines). Allocated once VHS is chosen and kept after, as Print's tables
 * are. */
static unsigned char *work;
static size_t work_bytes;
static int alloc_failed;
int film_vhui_ready(void) { return work != 0; }

void film_vhui_poll(int active)
{
    static int loaded;
    if (!loaded) { loaded = 1; load_settings(); }
    if (active && !work && !alloc_failed && !shooting_in_progress()) {
        work_bytes = film_vhs_work_size();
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
/* Tape and Speed step to their ends rather than wrapping round: Chewed is
 * not one step from Good. */
static unsigned char clamp_step(unsigned char v, int change, int n) { int c = v + change; return (unsigned char)(c < 0 ? 0 : c >= n ? n - 1 : c); }
#define ROW(fn, field, count, stepfn, namefn) \
    const char *fn(int change, int arg) \
    { \
        (void)arg; \
        if (change) { set.field = stepfn(set.field, change, count); changed(); } \
        return namefn(set.field); \
    }
ROW(film_vhui_menu_tape, tape, FILM_VHS_TAPES, clamp_step, film_vhs_tape_name)
ROW(film_vhui_menu_speed, speed, FILM_VHS_SPEEDS, clamp_step, film_vhs_speed_name)
ROW(film_vhui_menu_colour, colour, FILM_VHS_COLOURS, step, film_vhs_colour_name)
ROW(film_vhui_menu_display, display, FILM_VHS_DISPLAYS, step, film_vhs_display_name)
ROW(film_vhui_menu_style, style, FILM_VHS_STYLES, step, film_vhs_style_name)

void film_vhui_get(film_vhs_settings *s) { *s = set; }
void film_vhui_set(const film_vhs_settings *s)
{
    film_vhs_settings n = set;
    if (s->tape < FILM_VHS_TAPES) n.tape = s->tape;
    if (s->speed < FILM_VHS_SPEEDS) n.speed = s->speed;
    if (s->colour < FILM_VHS_COLOURS) n.colour = s->colour;
    if (s->display < FILM_VHS_DISPLAYS) n.display = s->display;
    if (s->style < FILM_VHS_STYLES) n.style = s->style;
    if (memcmp(&n, &set, sizeof(n))) { set = n; changed(); }
}

/* ---- The shot ------------------------------------------------------------ */
static film_vhs_settings shot_set;
static film_vhs_date shot_date;
static unsigned shot_seed;
static volatile int shot_armed;
int film_vhui_arm(unsigned seed)
{
    struct tm *t = get_localtime();
    shot_set = set;
    shot_seed = seed;
    shot_date.year = (unsigned short)(t->tm_year + 1900); shot_date.month = (unsigned char)(t->tm_mon + 1);
    shot_date.day = (unsigned char)t->tm_mday; shot_date.hour = (unsigned char)t->tm_hour; shot_date.minute = (unsigned char)t->tm_min;
    shot_armed = work != 0;
    return shot_armed;
}
int film_vhui_render(unsigned char *frame, unsigned width, unsigned height, unsigned stride,
                     void (*progress)(unsigned, unsigned))
{
    int rc;
    if (!shot_armed || !work) return -140;
    rc = film_vhs_render(frame, width, height, stride, &shot_set, &shot_date, shot_seed, work, work_bytes, progress);
    shot_armed = 0;
    return rc ? -141 : 0;
}
const char *film_vhui_stage_text(void)
{
    static const char *const text[FILM_VHS_TAPES] = {"Recording to tape", "Playing a worn tape", "Chewing the tape"};
    return shot_set.tape < FILM_VHS_TAPES ? text[shot_set.tape] : "Recording to tape";
}
