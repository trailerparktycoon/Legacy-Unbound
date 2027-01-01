/* A stand-in for the decomp's game/fontmsg.h (options.h here says why). */
#ifndef FAKE_GAME_FONTMSG_H
#define FAKE_GAME_FONTMSG_H

struct FontMessage;

struct FontMessage *DrawTextScaled(int x, int y, int font, int color, float scale, char *str);

#endif
