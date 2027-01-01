/* Stands in for the decomp's game/fontmsg.h (see options.h here). */
#ifndef GAME_FONTMSG_H
#define GAME_FONTMSG_H

struct FontMessage;

struct FontMessage *DrawTextScaled(int x, int y, int font, int color, float scale, char *str);

#endif
