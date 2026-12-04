/* Whether the game runs where a window means nothing: gamescope (the
 * Steam Deck's Game Mode and other gamescope sessions) or the Steam Deck's
 * own screen (src/platform/sdl/gamescope.c). There it starts in desktop
 * fullscreen at the display's size unless a size or fullscreen is set
 * (platform.c, Linux only). */
#ifndef GDL_GAMESCOPE_H
#define GDL_GAMESCOPE_H

/* From the session's variables: "gamescope" for XDG_CURRENT_DESKTOP
 * gamescope (Game Mode sets it; Desktop Mode's KDE doesn't), "Steam Deck"
 * for SteamDeck=1 (Steam sets it for games on the Deck), else NULL.
 * GAMESCOPE_WAYLAND_DISPLAY isn't used: Steam keeps it in Desktop Mode too.
 * Any argument may be NULL. */
const char *gdl_gamescope_from(const char *xdg_current_desktop, const char *steamdeck);

/* gdl_gamescope_from with this process's environment. */
const char *gdl_gamescope(void);

#endif
