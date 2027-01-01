/* Android's system Back (the back gesture or button, or a handheld's own
 * Back key) and a pad's B, as one press. Many handhelds send Back along
 * with the pad's B, a moment before or after it; the two within
 * GDL_SYSTEM_BACK_MS are one press. Header-only, for the report page
 * (src/game/net_screen.c), the pad (src/platform/xdk/xapi/pad.c: Back is
 * the pad's Back on player 1, as Escape is on a keyboard) and their test
 * (src/platform/sdl/tests/test_system_back.c). */
#ifndef GDL_SYSTEM_BACK_H
#define GDL_SYSTEM_BACK_H

#include <stdint.h>

#define GDL_SYSTEM_BACK_MS 300

typedef struct GdlSystemBack {
    uint64_t pad, system; /* when the last of each went down, in ms (0: never) */
    int held;             /* a system Back that counted, not yet read up */
} GdlSystemBack;

/* The pad's B went down at now. 0 when it is the same press as a system
 * Back that already counted: that Back is let go, and a caller that can
 * drops the B. */
static inline int gdl_system_back_pad(GdlSystemBack *s, uint64_t now)
{
    s->pad = now;
    if (s->system && now - s->system < GDL_SYSTEM_BACK_MS) {
        s->held = 0;
        return 0;
    }
    return 1;
}

/* A system Back went down at now: 1 when it counts, 0 when it is the same
 * press as the pad's B. */
static inline int gdl_system_back_key(GdlSystemBack *s, uint64_t now)
{
    if (s->pad && now - s->pad < GDL_SYSTEM_BACK_MS)
        return 0;
    s->system = now;
    s->held = 1;
    return 1;
}

/* Whether the pad's Back reads as held, given whether the key is still
 * down: a press seen by no read yet reads once even if it is already up,
 * so a quick tap between two reads isn't lost. */
static inline int gdl_system_back_read(GdlSystemBack *s, int key_down)
{
    int held = s->held;

    if (!key_down)
        s->held = 0;
    return held;
}

/* The start screen's top menu, where a system Back leaves the app and a
 * pad's B does nothing: 1 once, GDL_SYSTEM_BACK_MS after a system Back that
 * no pad's B came with. pressed: a Back press was read on the menu just
 * now; *armed (0 at first) is when the one waited for went down. */
static inline int gdl_system_back_leave(const GdlSystemBack *s, uint64_t *armed, int pressed, uint64_t now)
{
    if (pressed && s->system && now - s->system < GDL_SYSTEM_BACK_MS)
        *armed = s->system;
    if (!*armed)
        return 0;
    if (s->pad >= *armed) {
        *armed = 0;
        return 0;
    }
    if (now - *armed < GDL_SYSTEM_BACK_MS)
        return 0;
    *armed = 0;
    return 1;
}

#endif
