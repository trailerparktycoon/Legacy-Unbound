/* A session's sim settings (net_sim.h). */
#include "net_sim.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* NETS_HOST: the host's is the session's. NETS_SAME: a joiner with another
 * is refused. NETS_AGREED: told, never refused; net.c settles the session's
 * from every console's. */
enum { NETS_HOST, NETS_SAME, NETS_AGREED };

static const struct {
    const char *key, *env;
    int how;
} keys[] = {
    /* Whether movies play in the session: the host's. Skipped (the host
     * headless without GDL_MOVIES, or GDL_MOVIES=0) every console goes on
     * at once; played, every console runs the movie's frames in lockstep,
     * those without the file or a decoder showing black
     * (src/platform/movie/play.c). */
    {"movies", "GDL_MOVIES", NETS_HOST},
    /* Test settings that change the game itself (src/game/patches.txt):
     * the start wave skips the Tower; no damage with it. */
    {"start_wave", "GDL_START_WAVE", NETS_SAME},
    {"no_damage", "GDL_NO_DAMAGE", NETS_SAME},
    /* XGetVideoStandard: the game picks its PAL-I modes from it. */
    {"video", "GDL_VIDEO_STANDARD", NETS_SAME},
    /* Rollback (src/game/rollback.c): always on in a session. Off only by
     * a test setting (GDL_ROLLBACK=0, every console, for a lockstep
     * comparison); a console that differs is refused. The window: the
     * smallest of every console's is the session's (net.c). */
    {"rollback", "GDL_ROLLBACK", NETS_SAME},
    {"rollback_window", "GDL_ROLLBACK_WINDOW", NETS_AGREED},
    /* Local test runs (tools/scripts/netports.py): each run's own ID, so a
     * joiner that reaches another run's host on the same PC is refused by
     * name. Unset (every real session) it isn't in the settings at all. */
    {"test_id", "GDL_NET_TEST_ID", NETS_SAME},
};

static void add(char *out, size_t n, const char *key, const char *val)
{
    size_t len = strlen(out);

    if (len < n)
        snprintf(out + len, n - len, "%s%s=%s", len ? ";" : "", key, val);
}

/* A value as text with nothing in it that would break the format. */
static void clean(char *v)
{
    for (; *v; v++)
        if (*v == ';' || *v == '=' || (unsigned char)*v < 32 || (unsigned char)*v > 126)
            *v = '_';
}

void netsim_local(char *out, size_t n, const char *(*get)(const char *), int headless)
{
    char v[64];
    const char *s;
    long w;

    if (!n)
        return;
    out[0] = 0;
    /* movies: skip, 1, or a list of names (tests). Unset means on with a
     * screen and skipped headless, as play.c has always taken it. */
    s = get("GDL_MOVIES");
    if (!s || !*s)
        snprintf(v, sizeof(v), "%s", headless ? "skip" : "1");
    else if (strcmp(s, "0") == 0)
        snprintf(v, sizeof(v), "skip");
    else
        snprintf(v, sizeof(v), "%s", s);
    clean(v);
    add(out, n, "movies", v);
    /* As the patch reads it: strtol, 0 off. */
    s = get("GDL_START_WAVE");
    w = s && *s ? strtol(s, NULL, 0) : 0;
    if (w)
        snprintf(v, sizeof(v), "0x%lx", (unsigned long)w);
    else
        snprintf(v, sizeof(v), "off");
    add(out, n, "start_wave", v);
    s = get("GDL_NO_DAMAGE");
    add(out, n, "no_damage", s && s[0] == '1' ? "1" : "0");
    /* As XGetVideoStandard: 1-3, else NTSC-M (1). */
    s = get("GDL_VIDEO_STANDARD");
    w = s ? atoi(s) : 0;
    snprintf(v, sizeof(v), "%ld", w >= 1 && w <= 3 ? w : 1L);
    add(out, n, "video", v);
    s = get("GDL_ROLLBACK");
    if (!s || !*s)
        s = "1"; /* on unless a test turns it off */
#ifdef __SWITCH__
    {
        /* The Switch: with the page-protection write tracker
         * (src/game/netstate_wp.c, on unless GDL_WT_PROTECT=0). */
        const char *wp = get("GDL_WT_PROTECT");
        if (wp && *wp && atoi(wp) <= 0)
            s = "0";
    }
#endif
    add(out, n, "rollback", atoi(s) > 0 ? "1" : "0");
    {
        /* The window this console would run with (net.c's settings): 4
         * frames on the PC, 2 on the Switch; 0 with rollback off. */
        const char *ws = get("GDL_ROLLBACK_WINDOW");
#ifdef __SWITCH__
        long def = 2;
#else
        long def = 4;
#endif
        w = atoi(s) > 0 ? (ws && atoi(ws) > 0 ? atoi(ws) : def) : 0;
        snprintf(v, sizeof(v), "%ld", w);
        add(out, n, "rollback_window", v);
    }
    s = get("GDL_NET_TEST_ID");
    if (s && *s) {
        snprintf(v, sizeof(v), "%s", s);
        clean(v);
        add(out, n, "test_id", v);
    }
}

const char *netsim_get(const char *sim, const char *key, char *val, size_t n)
{
    size_t kl = strlen(key);
    const char *p = sim;

    if (n)
        val[0] = 0;
    while (p && *p) {
        const char *e = strchr(p, ';');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        if (len > kl && strncmp(p, key, kl) == 0 && p[kl] == '=') {
            size_t vl = len - kl - 1;
            if (n) {
                if (vl >= n)
                    vl = n - 1;
                memcpy(val, p + kl + 1, vl);
                val[vl] = 0;
            }
            return val;
        }
        p = e ? e + 1 : NULL;
    }
    return val;
}

int netsim_differs(const char *host, const char *joiner, char *env, size_t en, char *host_val, size_t hn,
                   char *join_val, size_t jn)
{
    for (size_t k = 0; k < sizeof(keys) / sizeof(keys[0]); k++) {
        char a[64], b[64];
        if (keys[k].how != NETS_SAME)
            continue;
        netsim_get(host, keys[k].key, a, sizeof(a));
        netsim_get(joiner, keys[k].key, b, sizeof(b));
        if (strcmp(a, b) == 0)
            continue;
        snprintf(env, en, "%s", keys[k].env);
        snprintf(host_val, hn, "%s", a[0] ? a : "(none)");
        snprintf(join_val, jn, "%s", b[0] ? b : "(none)");
        return 1;
    }
    return 0;
}

const char *netsim_value_of(const char *sim, const char *env, char *val, size_t n)
{
    if (n)
        val[0] = 0;
    for (size_t k = 0; k < sizeof(keys) / sizeof(keys[0]); k++)
        if (strcmp(keys[k].env, env) == 0)
            return netsim_get(sim, keys[k].key, val, n);
    return val;
}
