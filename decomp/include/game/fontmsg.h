/* The font message calls the game code makes: DrawText and DrawTextScaled
 * (code\game\btext.c) and MBFontMsgSetAlpha (code\mb\mb_font.c). Each
 * returns or takes the struct FontMessage the mb font code hands out, so
 * the result must be held in a pointer, never an int (a 64-bit build cuts
 * it otherwise). struct FontMessage itself is in mb/mb_font.h. */
#ifndef GAME_FONTMSG_H
#define GAME_FONTMSG_H

struct FontMessage;

struct FontMessage *DrawText(int x, int y, int font, int color, char *fmt, ...);
struct FontMessage *DrawTextScaled(int x, int y, int font, int color, float scale, char *str);
unsigned int MBFontMsgSetAlpha(struct FontMessage *msg, unsigned int alpha);

#endif
