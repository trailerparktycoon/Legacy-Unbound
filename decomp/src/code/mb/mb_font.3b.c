/* code\mb\mb_font.c, MBRenderText */

#include "mb/mb_font.h"
#include "mb/pb_modules.h"

void *memcpy(void *dst, const void *src, unsigned int n);
#pragma intrinsic(memcpy)

void MBBlitScaleSize(struct blitinst *blit, float scalex, float scaley);
void DrawBlit(struct blitinst *blit);
void MBEndBlits(void);

/* Globals of mb_font.c (src/bss/code/mb/mb_font.c). */
extern int fonts_just_removed;
extern int button_d_tex, button_u_tex, button_r_tex, button_l_tex;
extern int button_o_tex, button_sq_tex, button_tri_tex, button_x_tex;

/* font_glowscale, a float in mb_font.c's .data (unnamed in symbols.txt). */
#define font_glowscale lbl_0012CB28
extern float lbl_0012CB28;

/* Draws the frame's font messages: the plain ones first, then (a second
 * pass) the ones flagged 8. "*D", "*L", "*O", "*R", "*S", "*T", "*U" and
 * "*X" in a string draw a pad button.
 *
 * Non-matching: the original biases the msg pointer at &msg->Y (ours at
 * &msg->ScaleX) and indexes fonts[] and mbfont_space[] with Font*4 twice
 * where ours hoists a shl; logic and order are otherwise the same. */
void MBRenderText(void)
{
    int blitw;
    int x;
    unsigned char *s;
    struct Font *font;
    int regtxt;
    int y;
    int texpage;
    int ty;
    int doscale;
    int i;
    int dxsp;
    PBGLOBAL *pbg_p;
    float scaley;
    float scalex;
    int glow_dx;
    int glow_dy;
    struct blitinst_letter blit;
    int bt;
    int c;
    struct FontMessage *msg;

    pbg_p = pbg;
    regtxt = 2;
    if (fonts_just_removed) {
        fonts_just_removed = 0;
        return;
    }
    glow_dx = font_glowscale * pbg_p->blit_p->scale_x + 0.5;
    glow_dy = font_glowscale * pbg_p->blit_p->scale_y + 0.5;
    pbBlitNewPage();
    do {
        for (i = 0, msg = messages; i < message_count; i++, msg++) {
            if (msg->Flags & 1)
                continue;
            if (msg->Flags & 8) {
                if (regtxt) {
                    regtxt = 1;
                    continue;
                }
            } else if (!regtxt) {
                continue;
            }
            x = msg->X;
            y = msg->Y;
            scalex = msg->ScaleX;
            font = fonts[msg->Font];
            scaley = msg->ScaleY;
            if (!font)
                continue;
            blit.argb[0] = msg->argb;
            blit.flags = msg->Flags;
            if (msg->ScaleX == 1.0f && msg->ScaleY == 1.0)
                doscale = 0;
            else
                doscale = 1;
            dxsp = mbfont_space[msg->Font] * msg->ScaleX_sp;
            for (s = (unsigned char *)msg->String; *s; s++) {
                c = *s;
                bt = -1;
                ty = y;
                texpage = 0;
                if (c == '*') {
                    switch (s[1]) {
                    case 'X': bt = button_x_tex; break;
                    case 'T': bt = button_tri_tex; break;
                    case 'O': bt = button_o_tex; break;
                    case 'S': bt = button_sq_tex; break;
                    case 'L': bt = button_l_tex; break;
                    case 'R': bt = button_r_tex; break;
                    case 'U': bt = button_u_tex; break;
                    case 'D': bt = button_d_tex; break;
                    default:
                        if (font->NLetters > '*')
                            blitw = font->Letters['*'].blitw;
                        else
                            blitw = 0;
                        break;
                    }
                    if (bt <= 0 && !blitw)
                        continue;
                } else if (font->Flags & 1) {
                    if (c >= 0x80) {
                        texpage = c - 0x80;
                        s++;
                        c = *s;
                    } else if (c >= '0' && c <= '9') {
                    } else if (c == '.') {
                        c = ':';
                    } else if (c == '-') {
                        c = ';';
                    } else {
                        continue;
                    }
                    blitw = font->Letters[c].blitw;
                } else {
                    if (c == 0 || c >= font->NLetters)
                        continue;
                    blitw = font->Letters[c].blitw;
                    if (!blitw) {
                        if (c == ' ')
                            x += dxsp;
                        continue;
                    }
                }
                memcpy(&blit.tex_idx, &font->Letters[c].tex_idx, 0x18);
                if (bt > 0) {
                    blitw = font->Height + 4;
                    s++;
                    if (msg->Flags & 0x4000) {
                        x += (int)(blitw * msg->ScaleX_sp);
                        continue;
                    }
                    ty = y - 2;
                    MBBlitSetTex((struct blitinst *)&blit, bt, 0);
                    MBBlitSetSize((struct blitinst *)&blit, blitw, blitw);
                    MBBlitSetCrop((struct blitinst *)&blit, 0.0f, 1.0f, 0.0f, 1.0f);
                    blitw -= 2;
                    blit.argb[0] = 0x80808080;
                } else if (msg->AltTex >= 0) {
                    MBBlitSetTex((struct blitinst *)&blit, msg->AltTex, 0);
                } else if (texpage > 0) {
                    MBBlitSetTex((struct blitinst *)&blit, -1, texpage);
                }
                blit.x = (int)(x * pbg_p->blit_p->scale_x + 0.5);
                blit.y = (int)(ty * pbg_p->blit_p->scale_y + 0.5);
                blit.z = (int)(msg->Z * 32.0);
                if (doscale)
                    MBBlitScaleSize((struct blitinst *)&blit, scalex, scaley);
                if (msg->Flags & 0x4000) {
                    blit.x -= glow_dx;
                    blit.y -= glow_dy;
                    blit.width += glow_dx * 2;
                    blit.height += glow_dy * 2;
                }
                x += (int)(blitw * msg->ScaleX_sp);
                DrawBlit((struct blitinst *)&blit);
                if (bt > 0)
                    blit.argb[0] = msg->argb;
            }
        }
    } while (--regtxt == 0);
    MBEndBlits();
}
