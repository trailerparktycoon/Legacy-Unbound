/* code\game\attract.c: scroll_credits (0x17420-0x176AA), the end credits
 * scrolled up the screen. Non-matching (nonmatching.txt): cl strength-reduces
 * the two fade alphas differently from the original (docs/matching.md,
 * Parked). Global here: do_credits in attract_3.c calls it. */

#include "game/attract.h"

int scroll_credits(void)
{
    int done = 1;
    int half = 0;
    int dy = 0;
    int y = credits_scroll;
    unsigned int i;
    void *msg;

    for (i = 0; i < 0x5C; i++, y -= 21) {
        if (y < 0)
            break;
        if (y < 384) {
            msg = DrawText(32, 383 - y, 13, 0xFFFFFF, credit_text[i]);
            if (msg) {
                if (384 - y < 16)
                    MBFontMsgSetAlpha(msg, 255 - ((384 - y) << 4));
                if (y < 16)
                    MBFontMsgSetAlpha(msg, 256 - (y << 4));
                if (i == 0x5B && y > 192)
                    half = 1;
                done = 0;
            }
        }
    }
    if (half || done)
        dy = 1;
    for (i = 0; i < 0x28; i++, y -= 15) {
        if (y < 0)
            break;
        if (y < 384) {
            msg = DrawTextScaled(32, 383 - y, 13, 0xFFFFFF, 0.833f, credit_text2[i]);
            if (msg) {
                if (384 - y < 16)
                    MBFontMsgSetAlpha(msg, 255 - ((384 - y) << 4));
                if (y < 16)
                    MBFontMsgSetAlpha(msg, 256 - (y << 4));
                done = 0;
            }
        }
    }
    for (i = 0; i < 0xA; i++, y -= 15) {
        if (y < 0)
            break;
        if (y < 384) {
            msg = DrawTextScaled(32, 383 - y, 13, 0xFFFFFF, 0.833f, credit_text3[i]);
            if (msg) {
                if (384 - y < 16)
                    MBFontMsgSetAlpha(msg, 255 - ((384 - y) << 4));
                if (y < 16)
                    MBFontMsgSetAlpha(msg, 256 - (y << 4));
                done = 0;
            }
        }
    }
    if (vb_elapsed) {
        if (low_res)
            credits_scroll += 3;
        else
            credits_scroll += dy + 1;
    }
    return done;
}
