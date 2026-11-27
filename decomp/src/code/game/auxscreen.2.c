/* auxscreen.c: CaptionTextSub, which types a caption out a few letters a
 * frame and centres each finished line. */
#include <string.h>

int FontStringWidth(char *s, int font, float scale);
void FontSetShadowColor(int color);
struct FontMessage *DrawTextScaled(int x, int y, int font, int color, float scale, char *str);

extern int game_mode;
extern int language;
/* The file's .bss (src/bss/code/game/auxscreen.c). */
extern char tempbuf[0x40];
extern char textbuf[0x400];
extern int caption_startframe;

int CaptionTextSub(char *text, int font, float scale, int iframe, int y)
{
    int i = 0;
    float frame = iframe - caption_startframe;
    int done = 0;
    float dframe = 1.75f;
    float dy;
    char c;
    char *s;
    char *line;
    int w;
    int x;

    if (!text)
        return -1;
    if (frame < 0.0)
        frame = 0;
    if (language == 1)
        dframe = 5.5f;
    dy = scale * 32.0f;
    tempbuf[0] = 0;
    strcpy(textbuf, text);
    s = textbuf;
    line = s;
    FontSetShadowColor(i);
    while (game_mode != 0x8002 && frame > 0.0) {
        c = *s++;
        switch (c) {
        case '\r':
            tempbuf[i] = 0;
            frame -= 30.0;
            if (!(frame < 0.0f)) {
                i = 0;
                tempbuf[0] = 0;
                if (*s == '\n')
                    s++;
                line = s;
            }
            break;
        case 0:
        case '\n':
            tempbuf[i] = 0;
            if (i > 0) {
                w = FontStringWidth(tempbuf, font, scale);
                x = 0x100 - (w >> 1);
                DrawTextScaled(x, y, font | 0x100, 0xFFFFFF, scale, tempbuf);
            }
            i = 0;
            tempbuf[0] = 0;
            y = y + dy;
            line = s;
            break;
        case '\t':
            frame -= 5.0;
            break;
        case ',':
        case '.':
            frame -= 2.0f;
        default:
            tempbuf[i++] = c;
            frame -= dframe;
            break;
        }
        if (!c) {
            done = 1;
            break;
        }
    }
    tempbuf[i] = 0;
    if (i > 0) {
        char *p = strchr(line, '\n');
        if (p)
            *p = 0;
        w = FontStringWidth(line, font, scale);
        x = 0x100 - (w >> 1);
        DrawTextScaled(x, y, font | 0x100, 0xFFFFFF, scale, tempbuf);
    }
    return done;
}
