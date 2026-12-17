/* Room codes from the keyboard (include/gdl_room_keys.h): a typed T stays
 * T though T is also the pad's Up (LU #11), other layouts type their own
 * letters, and the pad still picks letters. */
#include "gdl_invite.h"
#include "gdl_room_keys.h"

#include <stdio.h>
#include <string.h>

static int bad;

static void want(const char *what, const char *got, const char *expect)
{
    if (strcmp(got, expect) != 0) {
        printf("FAIL %s: \"%s\", not \"%s\"\n", what, got, expect);
        bad = 1;
    }
}

static int key(SDL_Keycode sym, SDL_Scancode sc)
{
    SDL_Keysym k;
    memset(&k, 0, sizeof k);
    k.sym = sym;
    k.scancode = sc;
    return gdl_room_key(&k);
}

static void key_is(const char *what, SDL_Keycode sym, SDL_Scancode sc, int expect)
{
    int c = key(sym, sc);
    if (c != expect) {
        printf("FAIL %s: %d, not %d\n", what, c, expect);
        bad = 1;
    }
}

/* One frame of code_entry (src/game/net_screen.c): a key typed c (0 for
 * none), and the pad's presses, which with the default bindings include
 * the typed key's own (T is Up); the frame of a typed key takes none. */
static void frame(char *code, int *pos, int c, int up)
{
    gdl_room_type(code, pos, c, GDL_INVITE_LETTERS);
    if (!c)
        gdl_room_pick(code, pos, up, 0, 0, 0, GDL_INVITE_LETTERS);
}

int main(void)
{
    char code[8] = {0};
    int pos = 0;

    /* T typed: the pad's Up from the same key doesn't step it on to U. */
    frame(code, &pos, key(SDLK_t, SDL_SCANCODE_T), 1);
    want("T typed", code, "T");
    frame(code, &pos, 0, 0); /* T held: no new press either way */
    want("T held", code, "T");
    /* What LU #11 saw: the pad's Up on the letter just typed. */
    {
        char c2[8] = {0};
        int p2 = 0;
        gdl_room_type(c2, &p2, 'T', GDL_INVITE_LETTERS);
        p2 = 0;
        gdl_room_pick(c2, &p2, 1, 0, 0, 0, GDL_INVITE_LETTERS);
        want("the pad on a typed T (the bug this guards)", c2, "U");
    }
    for (const char *s = "7QX2M"; *s; s++)
        frame(code, &pos, *s, 0);
    want("a whole code", code, "T7QX2M");
    frame(code, &pos, '\b', 0);
    frame(code, &pos, '\b', 0);
    want("two Backspaces", code, "T7QX");
    frame(code, &pos, 'O', 0); /* O isn't a code letter */
    want("O ignored", code, "T7QX");

    /* The pad alone, as on a console: Up on an empty place is A. */
    memset(code, 0, sizeof code);
    pos = 0;
    frame(code, &pos, 0, 1);
    want("the pad's Up", code, "A");

    /* Layouts: the layout's letter, else the key's place. */
    key_is("QWERTY T", SDLK_t, SDL_SCANCODE_T, 'T');
    key_is("AZERTY A (QWERTY Q's place)", SDLK_a, SDL_SCANCODE_Q, 'A');
    key_is("AZERTY 2 key (é)", 0xE9, SDL_SCANCODE_2, '2');
    key_is("AZERTY 7 key (è)", 0xE8, SDL_SCANCODE_7, '7');
    key_is("AZERTY 1 key (&)", SDLK_AMPERSAND, SDL_SCANCODE_1, '1');
    key_is("Cyrillic T key (е)", 0x435, SDL_SCANCODE_T, 'T');
    key_is("numpad 5", SDLK_KP_5, SDL_SCANCODE_KP_5, '5');
    key_is("Backspace", SDLK_BACKSPACE, SDL_SCANCODE_BACKSPACE, '\b');
    key_is("Up arrow", SDLK_UP, SDL_SCANCODE_UP, 0);
    key_is("Space", SDLK_SPACE, SDL_SCANCODE_SPACE, 0);
    key_is("Dvorak ; (QWERTY Z's place)", SDLK_SEMICOLON, SDL_SCANCODE_Z, 0);

    if (!bad)
        printf("room keys: ok\n");
    return bad;
}
