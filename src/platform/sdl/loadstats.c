/* GDL_LOAD_STATS (include/gdl_loadstats.h, docs/load-speed.md). */
#include "gdl_loadstats.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int on = -1;
static double thresh_ticks;
static SDL_threadID game_thread;
static uint64_t start, freq;

static uint64_t tot[GDL_LS_KINDS], cnt[GDL_LS_KINDS], byt[GDL_LS_KINDS];

typedef struct Snap {
    uint64_t tot[GDL_LS_KINDS], cnt[GDL_LS_KINDS], byt[GDL_LS_KINDS];
} Snap;

static struct {
    int open, quiet;
    uint64_t f0, f1, t_begin, t_end;
    Snap s0, s1;
} span;
static Snap prev;
static uint64_t last_end;
static unsigned loads;

static const char *const names[GDL_LS_KINDS] = {"open", "kept", "read", "seek", "close", "dirlist", "tex", "decode", "prog"};

int gdl_ls_on(void)
{
    if (on < 0) {
        const char *e = getenv("GDL_LOAD_STATS");
        double ms = 50.0;
        on = e && *e && strcmp(e, "0") != 0;
        if (on && atof(e) > 1.0)
            ms = atof(e);
        freq = SDL_GetPerformanceFrequency();
        start = last_end = SDL_GetPerformanceCounter();
        thresh_ticks = ms * (double)freq / 1000.0;
        game_thread = SDL_ThreadID();
    }
    return on;
}

uint64_t gdl_ls_t0(void)
{
    if (on < 0)
        gdl_ls_on();
    if (!on || SDL_ThreadID() != game_thread)
        return 0;
    return SDL_GetPerformanceCounter();
}

void gdl_ls_add(int kind, uint64_t t0, uint64_t bytes)
{
    if (!t0)
        return;
    tot[kind] += SDL_GetPerformanceCounter() - t0;
    cnt[kind]++;
    byt[kind] += bytes;
}

static double ms_of(uint64_t ticks)
{
    return (double)ticks * 1000.0 / (double)freq;
}

void gdl_ls_step(const char *what, uint64_t t0)
{
    uint64_t now;

    if (!t0)
        return;
    now = SDL_GetPerformanceCounter();
    printf("gdl: load: boot: %s %.1f ms (at %.1f ms)\n", what, ms_of(now - t0), ms_of(now - start));
    fflush(stdout);
}

static void snap(Snap *s)
{
    memcpy(s->tot, tot, sizeof(tot));
    memcpy(s->cnt, cnt, sizeof(cnt));
    memcpy(s->byt, byt, sizeof(byt));
}

static void report(void)
{
    char line[768];
    size_t n;
    uint64_t wall = span.t_end - span.t_begin, sum = 0;

    /* A long frame that opened no file is a hitch, not a load. */
    if (loads && span.s1.cnt[GDL_LS_OPEN] == span.s0.cnt[GDL_LS_OPEN])
        return;
    n = (size_t)snprintf(line, sizeof(line), "gdl: load: %s frames %llu-%llu: %.1f ms:",
                         loads ? "load," : "boot to", (unsigned long long)span.f0,
                         (unsigned long long)span.f1, ms_of(wall));
    for (int k = 0; k < GDL_LS_KINDS && n < sizeof(line); k++) {
        uint64_t t = span.s1.tot[k] - span.s0.tot[k];
        uint64_t c = span.s1.cnt[k] - span.s0.cnt[k];
        uint64_t b = span.s1.byt[k] - span.s0.byt[k];
        if (k != GDL_LS_KEPT && k != GDL_LS_LIST && k != GDL_LS_DECODE) /* inside open, tex */
            sum += t;
        if (!c)
            continue;
        if (k == GDL_LS_READ)
            n += (size_t)snprintf(line + n, sizeof(line) - n, " %s %.1f ms (%llu, %.2f MB)", names[k], ms_of(t),
                                  (unsigned long long)c, b / 1048576.0);
        else if (k == GDL_LS_TEX || k == GDL_LS_DECODE)
            n += (size_t)snprintf(line + n, sizeof(line) - n, " %s %.1f ms (%llu, %.2f Mpx)", names[k], ms_of(t),
                                  (unsigned long long)c, b / 1e6);
        else
            n += (size_t)snprintf(line + n, sizeof(line) - n, " %s %.1f ms (%llu)", names[k], ms_of(t),
                                  (unsigned long long)c);
    }
    if (n < sizeof(line))
        snprintf(line + n, sizeof(line) - n, " other %.1f ms", ms_of(wall > sum ? wall - sum : 0));
    puts(line);
    fflush(stdout);
    loads++;
}

void gdl_ls_frame(uint64_t frame)
{
    uint64_t now;

    if (on < 0)
        gdl_ls_on();
    if (!on)
        return;
    now = SDL_GetPerformanceCounter();
    if ((double)(now - last_end) > thresh_ticks) {
        if (!span.open) {
            span.open = 1;
            span.f0 = frame;
            span.t_begin = last_end;
            span.s0 = prev;
        }
        span.f1 = frame;
        span.t_end = now;
        snap(&span.s1);
        span.quiet = 0;
    } else if (span.open && ++span.quiet >= 3) {
        /* Textures go up lazily, at their first draw: count the frames
         * after the long ones too, to the third short one. */
        snap(&span.s1);
        span.t_end = now;
        span.open = 0;
        report();
    }
    snap(&prev);
    last_end = SDL_GetPerformanceCounter();
}
