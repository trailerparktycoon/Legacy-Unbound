/* code\game\message.c, the inventory panel pieces, print_n_of_m to
 * init_panel_blits (0x59030-0x59890), as one source: message.7.c, 7b.c, 7c.c
 * and 7d.c include it and cc.py drops what lies outside each range, so the
 * register-argument statics get their conventions from their callers.
 * print_n_of_m (message.7d.c) does not match yet: y and scale swap ebx and
 * edi, and cl 9466 pops the stack after each call where the original
 * defers it. animate_panel_piece and draw_inventory_panel (message.7b.c)
 * do not match yet: two stack slots swap places, and the Quest_Pieces
 * ternary comes out as neg/sbb/not where the original has setne/dec/and.
 * The countdown loops in draw_inventory_panel give the original's loop
 * shape. */
#include "shared/player.h"
#include "shared/mb_model.h"
#include "game/message.h"

extern struct _inv_pieces Quest_Pieces[];
extern struct _inv_pieces Shard_Pieces[];
extern struct _inv_pieces Panel_Pieces[4];
extern int SWIRL_RATE;
extern int button_x_tex;
extern float sin_table[60];
extern float cos_table[60];
extern int MAX_CRYSTALS[9];

/* message.c text and a word in .data. */
extern char lbl_00120D4C[];
extern char lbl_00120D54[];
extern char lbl_00120D5C[];
extern char lbl_00120D68[];
extern int lbl_00120D40;

extern int vb_elapsed_ctl;

struct blitinst *MBOX_NewBlit(char *name, int x, int y);
int MBOX_FindTexture_Err(char *name, struct TEXDEF **tex, int err);
ROMTEX *MBGetRomTexture(int idx);
void MBBlitSetPos(struct blitinst *blit, int x, int y, float z);
void MBBlitSetSize(struct blitinst *blit, int width, int height);
void MBBlitSetAlpha(struct blitinst *blit, int alpha);
struct blitinst *MBNewTempBlit(int texidx, int x, int y, int w, int h);
void DrawGlowText(int x, int y, float scale, char *str);
int PlayerHasShard(int pidx, int wldidx);
int PlayerHasLegendItem(int pidx, int wldidx);
char *strcpy(char *dst, const char *src);

void print_n_of_m(int idx, int cnt, int max, int panel_xp, int fade)
{
    char tmp[0x40];
    float scale;
    int tdy;
    int y, dx, x;

    if (cnt < 0 || cnt > max)
        cnt = max;
    scale = I_Pieces[idx].scale;
    y = I_Pieces[idx].yp;
    dx = I_Pieces[idx].dx;
    x = I_Pieces[idx].xp + panel_xp;
    tdy = I_Pieces[idx].dy;
    if (!(scale <= 0.0)) {
        int w;
        sprintf(tmp, "%d", cnt);
        w = FontStringWidth(tmp, IFONT_FONT, scale);
        y += tdy;
        MBFontMsgSetAlpha(DrawTextScaled(dx - w + x, y, IFONT_FONT, 0xFFFFFF, scale, tmp), fade);
        sprintf(tmp, "/%d", max);
        MBFontMsgSetAlpha(DrawTextScaled(dx + x, y, IFONT_FONT, 0xFFFFFF, scale, tmp), fade);
    }
}

static struct blitinst *disp_piece(struct _inv_pieces *p, char *extra, int xp)
{
    char buf[0x20];
    int tex;
    struct blitinst *blit;
    ROMTEX *rom;

    if (!p->name)
        return 0;
    if (extra)
        sprintf(buf, lbl_00120D4C, p->name, extra);
    else
        strcpy(buf, p->name);
    tex = MBOX_FindTexture_Err(buf, 0, 1);
    blit = MBOX_NewBlit(buf, 0, 0);
    rom = MBGetRomTexture(tex);
    MBBlitSetPos(blit, p->xp + xp, p->yp, 3.0f);
    if (rom) {
        MBBlitSetSize(blit, rom->Width, rom->Height);
        p->wd = rom->Width;
        p->ht = rom->Height;
    }
    return blit;
}

static void animate_panel_piece(struct blitinst *blit, struct _inv_pieces *p, int fx, int xp, float t)
{
    float sq;

    if (!blit)
        return;
    switch (fx) {
    case PANEL_FX_NORMAL: {
        int a, m;
        int x, y;
        sq = t * t;
        a = (int)(sq * t * -180.0f);
        m = (p->yp - a + p->xp) % 60;
        y = (int)((float)lbl_00120D40 * sin_table[m] * (1.0f - t) + p->yp);
        x = (int)((float)lbl_00120D40 * cos_table[m] * (1.0f - t) + (p->xp + xp));
        MBBlitSetPos(blit, x, y, 3.0f);
        sq = 1.0f - sq;
        {
            float h = p->ht;
            float w = p->wd;
            float dh = sq * h;
            float dw = w * sq;
            MBBlitSetSize(blit, (int)(dw + w), (int)(dh + h));
        }
        MBBlitSetAlpha(blit, (int)(sq * 255.0f));
        break;
    }
    case 1:
        MBBlitSetPos(blit, p->xp + xp, p->yp, 3.0f);
        MBBlitSetSize(blit, p->wd, p->ht);
        break;
    case PANEL_FX_OUT: {
        float dx, dy;
        int x, y;
        if (p->xp > 0x40)
            dx = (float)(p->xp - 0x40);
        else
            dx = (float)(p->xp - 0x40);
        if (p->yp > 0xB4)
            dy = (float)(p->yp - 0xB4);
        else
            dy = (float)(p->yp - 0xB4);
        y = (int)(dy * t * 10.0f + p->yp);
        x = (int)(dx * t * 10.0f + (p->xp + xp));
        MBBlitSetPos(blit, x, y, 3.0f);
        {
            float h = p->ht;
            float w = p->wd;
            float dh = t * h * 5.0f;
            float dw = w * t * 5.0f;
            MBBlitSetSize(blit, (int)(dw + w), (int)(dh + h));
        }
        MBBlitSetAlpha(blit, (int)(t * 255.0f));
        break;
    }
    }
}

int draw_inventory_panel(int plr)
{
    struct player *pp = &players[plr];
    int xp = plr << 7;
    int fx = panel_fx[plr];
    int done = 0;
    int alpha = 0;
    float t;
    int i;

    if (fx == PANEL_FX_NORMAL)
        t = panel_fx_timer[plr] * 0.008333334f;
    else
        t = panel_fx_timer[plr] * 0.06666667f;
    if (!pp->state)
        return 1;
    if (!panel_blits.set_b[plr][0]) {
        for (i = 0; i < 12; i++)
            panel_blits.set_b[plr][i] = disp_piece(&I_Pieces[i], 0, xp);
        {
            struct blitinst **b = panel_blits.set_a[plr];
            struct _inv_pieces *q = Quest_Pieces;
            int n;
            for (i = 0, n = 12; n; n--, i++) {
                char *extra = !PlayerHasLegendItem(plr, i) ? lbl_00120D54 : 0;
                *b++ = disp_piece(q++, extra, xp);
            }
        }
        {
            struct blitinst **b = panel_blits.shard[plr];
            struct _inv_pieces *q = Shard_Pieces;
            int n;
            for (i = 0, n = 9; n; n--, i++, b++, q++) {
                if (PlayerHasShard(plr, i))
                    *b = disp_piece(q, 0, xp);
                else
                    *b = 0;
            }
        }
    }
    for (i = 0; i < 12; i++)
        animate_panel_piece(panel_blits.set_b[plr][i], &I_Pieces[i], fx, xp, t);
    {
        struct blitinst **b = panel_blits.set_a[plr];
        struct _inv_pieces *q = Quest_Pieces;
        int n;
        for (n = 12; n; n--)
            animate_panel_piece(*b++, q++, fx, xp, t);
    }
    {
        struct blitinst **b = panel_blits.shard[plr];
        struct _inv_pieces *q = Shard_Pieces;
        int n;
        for (n = 9; n; n--)
            animate_panel_piece(*b++, q++, fx, xp, t);
    }
    switch (fx) {
    case PANEL_FX_NORMAL:
        alpha = (int)((1.0f - t) * 255.0f);
        break;
    case 1:
        alpha = 0;
        break;
    case PANEL_FX_OUT:
        alpha = (int)(t * 255.0f);
        break;
    }
    print_n_of_m(1, pp->save.stuff[pp->alttype].garg_items[0], 0xC, xp, alpha);
    print_n_of_m(2, pp->save.stuff[pp->alttype].garg_items[1], 0x14, xp, alpha);
    print_n_of_m(3, pp->save.stuff[pp->alttype].garg_items[2], 0x1C, xp, alpha);
    for (i = 0; i < 8; i++)
        print_n_of_m(i + 4, pp->save.stuff[pp->alttype].crystals[i + 1], MAX_CRYSTALS[i + 1], xp, alpha);
    switch (panel_fx[plr]) {
    case PANEL_FX_NORMAL:
        if ((panel_fx_timer[plr] += SWIRL_RATE * vb_elapsed_ctl) >= 0x78)
            panel_fx[plr] = 1;
        break;
    case PANEL_FX_OUT:
        if ((panel_fx_timer[plr] += SWIRL_RATE * vb_elapsed_ctl) >= 0xF)
            done = 1;
        break;
    }
    if (panel_fx[plr] != PANEL_FX_OUT) {
        MBNewTempBlit(button_x_tex, xp + 0x10, 0x118, 0x10, 0x10);
        DrawGlowText(xp + 0x28, 0x118, 0.5f, lbl_00120D5C);
    }
    DrawTextScaled(-0x40 - xp, 8, 6, 0, 0.45f, lbl_00120D68);
    return done;
}

void init_panel_blits(int plr)
{
    char tmp[2];
    int xp = plr << 7;
    int i;

    if (!panel_blits.panel[plr][0]) {
        for (i = 0; i < 4; i++) {
            if (i == 2 || i == 3) {
                tmp[0] = 0;
            } else {
                tmp[0] = '1' + plr;
                tmp[1] = 0;
            }
            panel_blits.panel[plr][i] = disp_piece(&Panel_Pieces[i], tmp, xp);
        }
    }
}
