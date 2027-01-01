/* The Controls page's lines (gdl_controls_help.h): what each of the Xbox
 * pad's controls does in the game with its default control style
 * (PLAYERCONTROL.scheme 0, which InitPlayerControls sets), and the player's
 * own button or key for it.
 *
 * Each action was read from the game's code, in the decomp:
 *
 *   controls_whole.c ControlsUpdate    the pad's buttons as level bits
 *   fakelib.c scePadRead               which Xbox button is which bit
 *   controls.3.c remap[action][scheme] the actions of those bits
 *   pmotion.6.c GetPlayerDMotion       what an action makes the player do
 *   action.c                           a potion's tap, hold and second press,
 *                                      a slow attack after quick ones
 *   player.1n.c mini_inventory_update  the items under the D-pad
 *   options_all.h DoOptions            START
 *
 *   button      level bit   action            what it does there
 *   LT          0x00100000  5 (0x2000 edge)   PMOTION_SHOVE, turbo 5 or more
 *   RT          0x00400000  6 (0x4000)        PMOTION_STRAFE_* while moving
 *   BLACK,WHITE 0x00800000  9 (0x20000)       PMOTION_COMBO_ACTIVE, turbo 50
 *   Y           0x01000000  0 (0x100)         PMOTION_MAGIC
 *   A           0x02000000  1 (0x200)         PMOTION_ATTACK_QUICK
 *   X           0x04000000  2 (0x400)         PMOTION_ATTACK_SLOW
 *   B           0x08000000  3, 4 (0x800,      with A: PMOTION_ATTACK_POWER,
 *                              0x1000 edge)   turbo 40; alone PMOTION_DEFEND
 *
 * The table that gives A, B, X and Y their bits (lbl_0012C238) is only on
 * the disc: A, B and Y are as recorded play shows them (docs/bot.md), and X
 * is the one left. Nothing there reads the right stick, the stick clicks or
 * BACK for this style's play, so the page leaves them out. */
#include "gdl_controls_help.h"

#include "gdl_buttons.h"
#include "gdl_platform.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* gdl_buttons.h's rows. */
enum { ROW_A, ROW_B, ROW_X, ROW_Y, ROW_BLACK, ROW_WHITE, ROW_LT, ROW_RT, ROW_START, ROW_BACK, ROW_LS, ROW_RS,
       ROW_UP, ROW_DOWN, ROW_LEFT, ROW_RIGHT, ROW_STICK_UP, ROW_STICK_DOWN, ROW_STICK_LEFT, ROW_STICK_RIGHT };

static const struct {
    int n, row[GDL_CONTROLS_HELP_NAMES];
    const char *between, *what;
} lines[GDL_CONTROLS_HELP_ROWS] = {
    {4, {ROW_STICK_UP, ROW_STICK_DOWN, ROW_STICK_LEFT, ROW_STICK_RIGHT}, "", "Move. Walk into enemies to hit them."},
    {1, {ROW_A}, "", "Quick attack. From a distance, throw or shoot."},
    {1, {ROW_X}, "", "Slow attack. Right after quick ones, a power attack."},
    {1, {ROW_B}, "", "Block."},
    {2, {ROW_B, ROW_A}, "+", "Turbo attack, once the turbo bar is 40% full."},
    {1, {ROW_Y}, "", "Use a potion. Hold to throw it, press twice for a shield."},
    {1, {ROW_LT}, "", "Charge: run into enemies and knock them down. Uses turbo."},
    {1, {ROW_RT}, "", "Hold to move and attack without turning."},
    {2, {ROW_WHITE, ROW_BLACK}, "or", "Combo with a player close in front of you. Uses half the turbo bar."},
    {1, {ROW_UP}, "", "Open your items, then turn the chosen one on or off."},
    {2, {ROW_LEFT, ROW_RIGHT}, "", "Choose an item."},
    {1, {ROW_DOWN}, "", "Close your items."},
    {1, {ROW_START}, "", "Pause. The options are there too."},
};

/* Words a player finds on today's pads and keyboards, for the few names
 * that aren't: an original Xbox pad's White and Black are the shoulder
 * buttons, and SDL calls Enter Return. */
static void plain_name(char *s, size_t n)
{
    static const char *const words[][2] = {
        {"White", "L bumper"},      {"Black", "R bumper"},        {"Dpad up", "D-pad up"},
        {"Dpad down", "D-pad down"}, {"Dpad left", "D-pad left"}, {"Dpad right", "D-pad right"},
        {"Return", "Enter"},
    };
    size_t i;

    for (i = 0; i < sizeof words / sizeof words[0]; i++)
        if (strcmp(s, words[i][0]) == 0) {
            snprintf(s, n, "%s", words[i][1]);
            return;
        }
}

/* Player 1's first button or key for a control; 0 when it has none. */
static int name_of(int keys, int row, char *out, size_t n)
{
    int code;
    char *comma, more;

    if (keys) {
        gdl_buttons_row_keys(0, row, out, n);
        /* A name the game's own font can't draw comes as its number. */
        if (sscanf(out, "Key %d%c", &code, &more) == 1 && *SDL_GetScancodeName((SDL_Scancode)code))
            snprintf(out, n, "%s", SDL_GetScancodeName((SDL_Scancode)code));
    } else {
        gdl_buttons_row_pad(0, row, out, n);
        if ((comma = strchr(out, ',')) != NULL)
            *comma = 0;
    }
    if (!*out || strcmp(out, "None") == 0)
        return 0;
    plain_name(out, n);
    return 1;
}

void gdl_controls_help_key(int which, char *out, int n)
{
    int back = which == GDL_CONTROLS_HELP_BACK;

    /* The start screen's pages take A and B as well. */
    if (!name_of(1, back ? ROW_BACK : ROW_START, out, (size_t)n))
        name_of(1, back ? ROW_B : ROW_A, out, (size_t)n);
}

int gdl_controls_help(int keys, GdlControlsHelp *out, int max)
{
    static const char *const arrows[] = {"Up", "Down", "Left", "Right"};
    int i, k, n = 0;

    keys = keys && gdl_buttons_has_keys(0);
    for (i = 0; i < GDL_CONTROLS_HELP_ROWS && n < max; i++) {
        GdlControlsHelp *h = &out[n];

        memset(h, 0, sizeof *h);
        h->what = lines[i].what;
        h->between = lines[i].between;
        if (lines[i].row[0] == ROW_STICK_UP && !keys) {
            /* A pad's sticks always stay its sticks. */
            snprintf(h->name[0], sizeof h->name[0], "Left stick");
            h->n = 1;
            n++;
            continue;
        }
        for (k = 0; k < lines[i].n; k++)
            h->n += name_of(keys, lines[i].row[k], h->name[h->n], sizeof h->name[0]);
        /* A control with nothing bound can't be used: no line for it, and
         * none for a pair that needs both. */
        if (!h->n || (*h->between == '+' && h->n < lines[i].n))
            continue;
        for (k = 0; k < 4 && k < h->n && strcmp(h->name[k], arrows[k]) == 0; k++)
            ;
        if (k == 4) {
            snprintf(h->name[0], sizeof h->name[0], "Arrow keys");
            h->n = 1;
        }
        n++;
    }
    return n;
}

static int shown_unsaved; /* shown in this run, with no gdl.ini to say so */

int gdl_controls_help_due(void)
{
    const char *seen = gdl_setting("GDL_CONTROLS_SEEN");

    return !shown_unsaved && !(seen && atoi(seen) != 0);
}

void gdl_controls_help_shown(void)
{
    if (gdl_controls_help_due() && gdl_setting_save("GDL_CONTROLS_SEEN", "1") != 0)
        shown_unsaved = 1;
}
