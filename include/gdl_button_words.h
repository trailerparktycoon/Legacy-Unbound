/* The word START in the game's text, as the Switch's + button
 * (src/platform/button_words.c).
 *
 * The game names the Xbox Start button in a few texts: the title's
 * "Press START", the controls screen's "START/PAUSE MENU", the save
 * screen's "Press START to Save/Load". With the Switch glyphs on
 * ([controller] glyphs = switch, GDL_GLYPHS, the Switch build's default)
 * each is rewritten as the player's copy is read, to "PLUS" (the game's
 * fonts have no + sign): in the text files (*.ROM, through gdl_fopen) and
 * in the XBE's own strings (the decomp build's data fill, the PC boot
 * path's image). Nothing of the game's text is kept here beyond the few
 * words matched. */
#ifndef GDL_BUTTON_WORDS_H
#define GDL_BUTTON_WORDS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 1 when the game's text should name the Switch's buttons. */
int gdl_button_words_on(void);
void gdl_button_words_set(int on);

/* In a block of NUL-terminated strings (a text file's bytes), each START
 * that is a word of its own in a string with a space or line break (game text, not
 * a name the game looks things up by) becomes "PLUS". The rest of that string
 * moves up and its end is padded with NULs, so every string keeps its
 * offset and the block its size. Returns how many were changed. */
int gdl_button_words_text(char *buf, size_t n);

/* 1 if a disc file of this name holds the game's text (*.ROM). */
int gdl_button_words_is_text_file(const char *path);

/* The XBE's own strings that name Start, rewritten in place. at returns
 * writable bytes for game addresses [va, va + n), or NULL. Each string is
 * checked against the expected words first, so another XBE is left alone.
 * Returns how many were changed. */
int gdl_button_words_xbe(uint8_t *(*at)(void *ctx, uint32_t va, uint32_t n), void *ctx);

/* The XBE's save-screen strings that name the Xbox, its HardDisk or its
 * console, rewritten in place for the machine the game runs on: "Switch"
 * and "SD Card" on the Switch, "PC" on the PC. Not tied to the glyph
 * setting: the machine is what it is. Same checks and return as above. */
int gdl_platform_words_xbe(uint8_t *(*at)(void *ctx, uint32_t va, uint32_t n), void *ctx);

/* The i-th string slot the two calls above may rewrite (its game address
 * and bytes), changed or not: 0 past the last. Machines with other words
 * differ there, so a live copy (canon.c) keeps each machine's own. */
int gdl_words_slot(unsigned i, uint32_t *va, uint32_t *len);

#ifdef __cplusplus
}
#endif

#endif /* GDL_BUTTON_WORDS_H */
