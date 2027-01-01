/* The start screen's Controls page (src/game/net_screen.c, drawn by
 * launcher/ui_net.c): what each control does in the game, next to the
 * player's own button or key for it (src/game/controls_help.c,
 * docs/pc-settings.md "The Controls page"). */
#ifndef GDL_CONTROLS_HELP_H
#define GDL_CONTROLS_HELP_H

#ifdef __cplusplus
extern "C" {
#endif

#define GDL_CONTROLS_HELP_ROWS 13
#define GDL_CONTROLS_HELP_NAMES 4
#define GDL_CONTROLS_HELP_NAME_MAX 32

/* A line of the page. */
typedef struct GdlControlsHelp {
    /* The buttons or keys, and the word between them: "+" (together), "or"
     * (either one) or "" (one for each direction). */
    int n;
    char name[GDL_CONTROLS_HELP_NAMES][GDL_CONTROLS_HELP_NAME_MAX];
    const char *between;
    const char *what; /* what it does */
} GdlControlsHelp;

/* The page's lines, for player 1's bindings as they are now: the keyboard's
 * keys with keys 1 (where there is a keyboard to bind), else the
 * controller's buttons, by the names gdl_buttons.h gives them. An action
 * with nothing bound to it has no line. Returns how many there are, at
 * most max. */
int gdl_controls_help(int keys, GdlControlsHelp *out, int max);
/* Player 1's key for START (goes on) or BACK, as the page names it: what
 * the page itself is worked with when there is no controller. */
enum { GDL_CONTROLS_HELP_START, GDL_CONTROLS_HELP_BACK };
void gdl_controls_help_key(int which, char *out, int n);

/* 1 while the page hasn't been shown yet: it comes up by itself before the
 * first Play ([game] controls_seen in gdl.ini). */
int gdl_controls_help_due(void);
/* It has been shown now: saved, so it doesn't come up by itself again. */
void gdl_controls_help_shown(void);

#ifdef __cplusplus
}
#endif

#endif
