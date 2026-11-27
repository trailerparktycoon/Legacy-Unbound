/* code\mb\mb_font.c, MBClearText to MBFontMsgSetAlpha */

#include "mb/mb_font.h"

unsigned int strlen(const char *s);
char *strcpy(char *dst, const char *src);
#pragma intrinsic(strlen, strcpy)

extern char lbl_0012CAE4[];     /* "TOO MANY DRAWTEXT MESSAGES: %d" */
extern char lbl_0012CB04[];     /* "TOO MANY DRAWTEXT CHARACTERS: %d" */
extern char lbl_0012CB2C[];     /* "MBLockMessages > max" */

/* MBRenderText (0x953E0) is mb_font.3b.c. MBDrawText and MBDrawSysText
   (parked) follow this run; their drafts are under MB_FONT_DRAFTS, which
   mb_font.4b.c defines. */

void MBClearText(void)
{
    save_textbuf_count = textbuf_count;
    save_message_count = message_count;
    if (message_lock_level < 0) {
        message_count = 0;
        textbuf_count = 0;
    } else {
        textbuf_count = lock_textbuf_count[message_lock_level];
        message_count = lock_message_count[message_lock_level];
    }
}

void MBLockMessages(int level)
{
    if (level >= 8)
        FatalErrorC(lbl_0012CB2C, 0x800000);
    lock_textbuf_count[level] = textbuf_count;
    lock_message_count[level] = message_count;
    message_lock_level = level;
}

void MBUnlockMessages(int level)
{
    message_lock_level = level - 1;
    if (message_lock_level < 0) {
        textbuf_count = 0;
        message_count = 0;
    } else {
        textbuf_count = lock_textbuf_count[message_lock_level];
        message_count = lock_message_count[message_lock_level];
    }
}

int MBFontStringWidth(char *ss)
{
    unsigned char *s = (unsigned char *)ss;
    int width = 0;
    int w;
    struct Font *font;
    int c;

    if (current_font_index < 0)
        current_font_index = 0;
    font = fonts[current_font_index];
    while (*s) {
        c = *s;
        if (c != '*') {
            if (font->Flags & 1) {
                if (c >= 0x80) {
                    c = s[1];
                    s++;
                } else if (c >= '0' && c <= '9') {
                } else if (c == '.') {
                    c = ':';
                } else if (c == '-') {
                    c = ';';
                } else {
                    goto next;
                }
            }
            MBBlitGetSize((struct blitinst *)&font->Letters[c], &w, 0);
            w = w * scaleX_sp;
            if (w == 0 && c == ' ')
                w = mbfont_space[current_font_index] * scaleX_sp;
        } else if (s[1] >= 'A' && s[1] <= 'Z') {
            s++;
            w = fonts[current_font_index]->Height * scaleX_sp;
        }
    next:
        width += w;
        s++;
    }
    return width;
}

int MBFontHeight(int fontidx)
{
    if (fontidx < 0)
        fontidx = current_font_index;
    return fonts[fontidx]->Height;
}

unsigned int MBFontMsgSetAlpha(struct FontMessage *msg, unsigned int alpha)
{
    unsigned int old = (msg->argb >> 24) << 1;

    msg->argb &= 0xffffff;
    msg->argb |= (0x80 - (alpha >> 1)) << 24;
    return old;
}

#ifdef MB_FONT_DRAFTS
struct FontMessage *MBDrawText(int x, int y, char *str)
{
    int len;
    struct FontMessage *msg;

    if (message_count >= 0x1f3) {
        Errorf(lbl_0012CAE4, message_count);
        return 0;
    }
    len = strlen(str) + 1;
    if (textbuf_count + len >= 0xfff) {
        Errorf(lbl_0012CB04, textbuf_count + len);
        return 0;
    }
    if (x < 0)
        x = -((MBFontStringWidth(str) >> 1) + x);
    if (y < 0 || y >= 0x180)
        return 0;
    msg = &messages[message_count];
    msg->Y = y;
    message_count++;
    msg->ScaleX = scaleX;
    msg->Z = fontZ;
    msg->ScaleX_sp = scaleX_sp;
    msg->Font = current_font_index;
    msg->argb = fontColor;
    msg->ScaleY = scaleY;
    msg->Flags = fontFlags;
    msg->ScaleY_sp = scaleY_sp;
    msg->X = x;
    msg->String = &textbuf[textbuf_count];
    msg->AltTex = -1;
    strcpy(&textbuf[textbuf_count], str);
    textbuf_count += len;
    return msg;
}

struct FontMessage *MBDrawSysText(int x, int y, char *str)
{
    int len;
    struct FontMessage *msg;

    if (message_count >= 0x1f3)
        return 0;
    len = strlen(str) + 1;
    if (textbuf_count + len >= 0xfff)
        return 0;
    if (x < 0)
        x = -((MBFontStringWidth(str) >> 1) + x);
    if (y < 0 || y >= 0x180)
        return 0;
    if (x < 0 || x >= 0x200)
        return 0;
    msg = &messages[message_count];
    message_count++;
    msg->Y = y;
    msg->Z = fontZ;
    msg->ScaleY = 1.0f;
    msg->ScaleX = 1.0f;
    msg->ScaleY_sp = 1.0f;
    msg->ScaleX_sp = 1.0f;
    msg->argb = fontColor;
    msg->X = x;
    msg->Flags = fontFlags;
    msg->Font = 0;
    msg->String = &textbuf[textbuf_count];
    msg->AltTex = -1;
    strcpy(&textbuf[textbuf_count], str);
    textbuf_count += len;
    return msg;
}
#endif
