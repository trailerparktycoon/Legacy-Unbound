/* Widescreen for the game's own view tests in the C builds (pc64 and the
 * Switch), as src/platform/boot/wide.c does for the boot path and
 * src/recomp/rc_wide_x64.c for gdlrc (docs/pc-settings.md, "What the game
 * counts as on screen"). The generated copies call these (src/game/
 * patches.txt): pbProjCalc widens the view's side planes, and the camera's
 * ten _MBWindowProject calls go through gdl_wide_window_project in the
 * mb_window.c copy, which pulls x towards the centre. Both are off unless
 * GDL_WIDE_VIEW=1: widening them changed play (what wakes and spawns), so
 * the wide picture is now drawn by src/game/wide_hold.c instead, beside
 * the game's own 4:3 tests. */
#include <stdlib.h>

#include "gdl_net.h"
#include "gdl_platform.h"
#include "gdl_wide.h"

/* src/platform/xdk/gfx: game x over drawn x, 1 at 4:3. */
float gdl_glb_x_squeeze(void);

/* The squeeze while widening applies, else 1. The game's tests stay 4:3 by
 * default, so it wakes, spawns and frames the players as the original does
 * at every aspect (the state hash matches 4:3); src/game/wide_hold.c draws
 * the wide picture beside them. GDL_WIDE_VIEW=1 widens the tests as builds
 * from #158 to #190 did. */
static float wide_k(void)
{
    static int env = -1;
    float k;

    if (env < 0) {
        const char *v = getenv("GDL_WIDE_VIEW");
        env = v && *v && strtoul(v, NULL, 0) != 0;
    }
    /* LAN play always keeps the game's 4:3 tests: widened ones would depend
     * on each console's screen, and the consoles must run the same game. */
    if (!env || gdl_net_configured() || !(gdl_config.aspect > 0.0f || gdl_config.aspect_auto))
        return 1.0f;
    k = gdl_glb_x_squeeze();
    return gdl_wide_on(k) ? k : 1.0f;
}

void gdl_game_wide_planes(float *s, float *c)
{
    float k = wide_k();

    if (k < 1.0f)
        gdl_wide_planes(s, c, k);
}

short gdl_game_wide_x(short x, float cx)
{
    float k = wide_k();

    return k < 1.0f ? gdl_wide_x(x, cx, k) : x;
}

/* The game planes' squeeze for src/game/wide_hold.c: below 1 while the
 * game's own tests are widened. */
float gdl_game_wide_k(void)
{
    return wide_k();
}

/* The picture's squeeze for drawing (src/game/wide_hold.c), below 1 on a
 * wide picture whatever the game's tests do, LAN sessions included: only
 * what is drawn follows it. GDL_WIDE_DRAW=0 draws with the game's planes,
 * as builds before it did, for comparisons. */
float gdl_draw_wide_k(void)
{
    static int env = -1;
    float k;

    if (env < 0) {
        const char *v = getenv("GDL_WIDE_DRAW");
        env = !(v && *v && strtoul(v, NULL, 0) == 0);
    }
    if (!env || !(gdl_config.aspect > 0.0f || gdl_config.aspect_auto))
        return 1.0f;
    k = gdl_glb_x_squeeze();
    return gdl_wide_on(k) ? k : 1.0f;
}
