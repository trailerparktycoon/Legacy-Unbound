/* A room code typed on a keyboard or picked with the pad (Join online,
 * src/game/net_screen.c). Header-only, for the game and its test
 * (src/platform/sdl/tests/test_room_keys.c).
 *
 * The keyboard's letters are also the game's pad bindings (T is the pad's
 * Up by default), so a frame in which a key typed a letter takes none of
 * the pad's presses: else a typed T would be stepped on to U (LU #11). */
#ifndef GDL_ROOM_KEYS_H
#define GDL_ROOM_KEYS_H

#include <string.h>

#include <SDL.h>

/* The code character a key types: 'A'-'Z', '0'-'9', '\b' for Backspace,
 * or 0. The layout's letter or digit first (AZERTY's A and Q, Dvorak);
 * where the layout puts no Latin letter or digit on the key (Cyrillic, the
 * AZERTY number row's &, é, "...), the key's place. */
static inline int gdl_room_key(const SDL_Keysym *k)
{
    SDL_Keycode s = k->sym;
    SDL_Scancode sc = k->scancode;

    if (s >= SDLK_a && s <= SDLK_z)
        return 'A' + (int)(s - SDLK_a);
    if (s >= SDLK_0 && s <= SDLK_9)
        return '0' + (int)(s - SDLK_0);
    if (s >= SDLK_KP_1 && s <= SDLK_KP_9)
        return '1' + (int)(s - SDLK_KP_1);
    if (s == SDLK_KP_0)
        return '0';
    if (s == SDLK_BACKSPACE)
        return '\b';
    if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_9)
        return '1' + (int)(sc - SDL_SCANCODE_1);
    if (sc == SDL_SCANCODE_0)
        return '0';
    if (s >= 0x80 && !(s & SDLK_SCANCODE_MASK) && sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_Z)
        return 'A' + (int)(sc - SDL_SCANCODE_A);
    return 0;
}

/* c (gdl_room_key's) typed into code[7] at *pos: a letter of letters is
 * put there and the cursor moves on (to the sixth at most); Backspace
 * clears the letter there, or the one before when there is none. */
static inline void gdl_room_type(char *code, int *pos, int c, const char *letters)
{
    int p = *pos;

    if (c == '\b') {
        if (!code[p] && p > 0)
            p = --*pos;
        code[p] = 0;
    } else if (c && strchr(letters, c)) {
        code[p] = (char)c;
        if (p < 5)
            ++*pos;
    }
}

/* The pad on the code: up and down step the letter at *pos through
 * letters, left and right move. */
static inline void gdl_room_pick(char *code, int *pos, int up, int down, int left, int right, const char *letters)
{
    int n = (int)strlen(letters), p = *pos;
    char *ch = &code[p];

    if (up || down) {
        const char *at = *ch ? strchr(letters, *ch) : NULL;
        int i = !at ? (up ? 0 : n - 1) : ((int)(at - letters) + (up ? 1 : n - 1)) % n;
        *ch = letters[i];
    }
    if (left && p > 0)
        --*pos;
    if (right && p < 5 && *ch)
        ++*pos;
}

#endif
