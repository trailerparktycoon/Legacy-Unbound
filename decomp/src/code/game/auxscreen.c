/* code\game\auxscreen.c, a run: CaptionText, CaptionTextReset (0x1B8B0-0x1B9A0),
 * the scroll captions typed out over the movies. CaptionTextSub before them is
 * in auxscreen.2.c. */
#include <string.h>

int FontStringWidth(char *s, int font, float scale);
void FontSetShadowColor(int color);
#include "game/fontmsg.h"
char *GetScrollText(int sidx, int msg, int idx, int *font);
float GetScrollScale(int sidx, int msg, int idx);
int ScrollTextNum(int sidx, int msg);

extern int game_mode;
extern int language;
extern int vb_elapsed_ctl;
/* The file's .bss (src/bss/code/game/auxscreen.c). */
extern char tempbuf[0x40];
extern char textbuf[0x400];
extern int caption_msgidx;
extern int caption_startframe;
extern int caption_delay;

int CaptionTextSub(char *text, int font, float scale, int iframe, int y);

int CaptionText(int sidx, int msg, int msgidx, int iframe, int y)
{
    int font;
    float scale;
    char *text;
    int done;
    int next;

    if (msgidx >= 0) {
        caption_msgidx = msgidx;
        caption_startframe = 0;
    }
    text = GetScrollText(sidx, msg, caption_msgidx, &font);
    scale = GetScrollScale(sidx, msg, caption_msgidx) * 0.667f;
    done = CaptionTextSub(text, font, scale, iframe, y);
    if (done && msgidx < 0) {
        next = caption_msgidx + 1;
        if (next < ScrollTextNum(sidx, msg)) {
            caption_delay -= vb_elapsed_ctl;
            if (caption_delay <= 0) {
                caption_msgidx = next;
                caption_startframe = iframe;
                caption_delay = 60;
            }
            return 0;
        }
    }
    return done;
}

void CaptionTextReset(void)
{
    caption_msgidx = 0;
    caption_startframe = 0;
    caption_delay = 60;
}
