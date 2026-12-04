/* A session's sim settings (docs/netplay.md, "Settings every console
 * shares"): the settings, test variables and files that change what the
 * game does, rather than how it looks or sounds, as one short text every
 * console works out for itself and the session compares:
 *
 *     movies=skip;start_wave=off;no_damage=0;video=1
 *
 * A joiner sends its own in its hello. Each key is either the host's
 * (NETS_HOST: the host's value is the session's, applied on every console)
 * or must match (NETS_SAME: the host refuses a joiner with another value,
 * naming the setting). The host's goes back in the welcome. Plain C with no
 * sockets, so tests/test_net.c can check it on its own.
 *
 * Audited and left out, because the session already makes them the same
 * or they change nothing the game computes: the decomp's tables (built in,
 * checked against the XBE's SHA-1 at start), the build (the hello's build
 * check), the saves and so the difficulty and characters (the host's, sent
 * over), the 4:3 view tests (GDL_WIDE_VIEW is off in a session), 60 fps
 * in-between frames, HD textures, the filter, aspect, volume, buttons, the
 * pad script (pads are the session's), and the boot path's GDL_WARP and
 * GDL_GOD (gdlboot.exe can't take part). */
#ifndef GDL_NET_SIM_H
#define GDL_NET_SIM_H

#include <stddef.h>

#define NETS_MAX 160 /* the text's bytes at most, with its 0 */

/* This console's sim settings into out. get reads a setting (environment,
 * then gdl.ini, as gdl_setting); headless as gdl_config.headless. */
void netsim_local(char *out, size_t n, const char *(*get)(const char *), int headless);

/* A key's value in a sim text, into val ("" when it has none). */
const char *netsim_get(const char *sim, const char *key, char *val, size_t n);

/* The value in a sim text of the key for that environment variable. */
const char *netsim_value_of(const char *sim, const char *env, char *val, size_t n);

/* The first must-match setting a joiner's text has another value for than
 * the host's: its name (the environment variable, as people set it) and
 * both values into what, "GDL_START_WAVE=0x203" style for the host's.
 * 0 when they agree. */
int netsim_differs(const char *host, const char *joiner, char *env, size_t en, char *host_val, size_t hn,
                   char *join_val, size_t jn);

#endif
