/* Button remapping: which pad buttons, and on a PC which keys, give each of
 * the game's controls, for each of the four players
 * (src/platform/xdk/xapi/bindings.c, docs/pc-settings.md "Buttons").
 *
 * The game's Options > Controls > Buttons page (src/game/buttons_menu.c)
 * shows one row per control and changes them; the button prompts
 * (src/platform/xdk/gfx/button_glyphs.c) show the button that now gives
 * each control. Everything here works on the pads as they are read, before
 * LAN play sends them, so every console plays the same presses. */
#ifndef GDL_BUTTONS_H
#define GDL_BUTTONS_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GDL_BUTTONS_PLAYERS 4

/* The rows the page shows for a player (0-3): the 16 pad controls, and on
 * a PC for player 1 the 8 stick directions the keyboard gives too. */
int gdl_buttons_rows(int player);
/* 1 if the player's rows have a keyboard column (player 1, not the Switch). */
int gdl_buttons_has_keys(int player);
/* A row's control, named as the game's buttons are shown ([controller]
 * glyphs: the Xbox's or the Switch's names, by position). The words keep to
 * the game's font: letters, digits, spaces, '/', '.', ',' and brackets. */
const char *gdl_buttons_row_label(int row);
/* What gives it now, for the player: pad buttons, and keys. */
void gdl_buttons_row_pad(int player, int row, char *out, size_t n);
void gdl_buttons_row_keys(int player, int row, char *out, size_t n);

/* Rebinding a row: the next button pressed on the player's pad (or key,
 * for player 1 on a PC) after everything is let go takes the control. The
 * control that had that button gets the row's old one, or keeps it too when
 * the row had none, so none is left without. While it waits the player's pad
 * reads as nothing pressed, so the menu doesn't see the press. 0 if started;
 * -1 during a LAN game or for a row that can't be bound. */
int gdl_buttons_capture(int player, int row);
enum {
    GDL_CAPTURE_IDLE,
    GDL_CAPTURE_WAITING,
    GDL_CAPTURE_BOUND,     /* once, when it ends */
    GDL_CAPTURE_CANCELLED, /* nothing pressed in 5 seconds */
};
/* Each frame while the page is up. */
int gdl_buttons_capture_poll(void);
/* The row waiting for a press, or -1. */
int gdl_buttons_capture_row(void);
void gdl_buttons_capture_stop(void);

/* Back to the shared [controller] buttons (and for player 1 the default
 * keys). */
void gdl_buttons_reset(int player);
/* Writes the player's changed bindings to gdl.ini. 1 if it wrote, 0 if
 * nothing changed, -1 if there is no file to write. */
int gdl_buttons_save(int player);

/* The player whose buttons the prompts show: the one whose options menu is
 * up, else player 1. */
void gdl_buttons_set_prompt_player(int player);
/* What the game's picture of Xbox face button `face` (0-3: A B X Y) should
 * show for that player: -1 its own button; 0-3 the button in that Xbox
 * face's place; 4 another button, named in label (up to 2 letters from
 * A B X Y Z L R + -). */
int gdl_buttons_face_shows(int face, char label[4]);

#ifdef __cplusplus
}
#endif

#endif /* GDL_BUTTONS_H */
