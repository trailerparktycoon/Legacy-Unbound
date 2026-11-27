/* code\game\select.c, useable_class to update_class_attr (0x74E70-0x7599F),
 * the select screen's blits: effects (init_blit_fx, serve_blits), textures
 * (setup_tex, set_selected_blit, hide_select_blits) and the class
 * specification and attribute panels. Not a unit itself: the select.7b to
 * 7d units include it and cc.py drops the functions outside each unit's
 * range. useable_class (pp in edx), init_blit_fx (num, idx, state in eax,
 * edx, ecx), setup_tex (pnum in eax, mbflags in edi) and set_selected_blit
 * (pnum in ecx, seltype in eax) take register arguments, and cl gives them
 * those conventions only with callers in the translation unit, so the file
 * carries a draft of do_player_select's calls (dropped: it lies outside
 * every unit).
 *
 * Parked, drafts kept here: serve_blits (the original's counter and the
 * texture size temps take other stack slots, 784 of 792 bytes),
 * hide_select_blits (same code, but cl takes pnum in eax where the original
 * has ecx, and update_class_spec inherits that), update_class_spec (matches
 * but for that register) and update_class_attr (the loop variables and
 * spills differ, 896 of 912 bytes). */
#include "shared/gdl_static.h"
#include <stdarg.h>
#include "shared/player.h"

struct blitinst;

struct chr_select_blits {
    struct blitinst *blit;                       /* 0x0 */
    int state;                                   /* 0x4 */
    int timer;                                   /* 0x8 */
};

struct sel_pos {
    int x;
    int y;
    int z;
};

struct sel_romtex {
    char pad[0x16];
    unsigned short w;                            /* 0x16 */
    unsigned short h;                            /* 0x18 */
};

struct plyr_ranges {
    char pad0[0x28];
    float fight_min;                             /* 0x28 */
    float pad2c;
    float speed_min;                             /* 0x30 */
    float pad34;
    float armor_min;                             /* 0x38 */
    float pad3c;
    float magic_min;                             /* 0x40 */
};

int vsprintf(char *buf, const char *fmt, va_list args);  /* char * on x86 */
int sprintf(char *buf, const char *fmt, ...);
int MBOX_FindTexture_Err(char *name, void *tex, int err);
struct TEXDEF;
int MBOX_FindTexture(char *name, struct TEXDEF **tex);
int MBBlitSetTex(struct blitinst *blit, int texidx, int texadd);
void MBBlitSetHide(struct blitinst *blit, int hide);
void MBBlitSetSize(struct blitinst *blit, int width, int height);
void MBBlitSetFlags(struct blitinst *blit, int mask, int flags);
void MBBlitSetAlpha(struct blitinst *blit, unsigned int alpha);
void MBBlitSetColor4(struct blitinst *blit, unsigned int c0, unsigned int c1,
                     unsigned int c2, unsigned int c3);
void MBBlitSetPos(struct blitinst *blit, int x, int y, float z);
void MBNewTempBlit(int texidx, int x, int y, int w, int h);
struct sel_romtex *MBGetRomTexture(int idx);
#include "game/fontmsg.h"
void DrawGlowText(int x, int y, float scale, char *str);
int FontStringWidth(char *s, int font, float scale);
char *GetStringText(int msg, int idx, int *font);
int ExpToLevel(int xp);
void LoadPlyrData(int plyr, int alttype, int flag);
int PlayerModel(int player);
void setup_player_display(int player);

extern struct player players[4];
extern struct chr_select_blits sel_bg[4][11];
extern struct sel_pos sel_bg_pos[11];
extern int sel_xpos[4];
extern int vb_elapsed;
extern volatile unsigned int vb_counter;
extern int game_mode;
extern char lbl_00123B60[17][4];                 /* player_desc_uc */
extern char *lbl_00123BD4[4];
extern char *player_sumner_desc;
extern struct plyr_ranges *lbl_00BB4EE0[4];
extern int sel_attr_pos[2];
extern int sel_attr_text_font;
extern float sel_attr_text_scale;
extern int sel_attr_text_dy;
extern int sel_attr_lvl_y;
extern float sel_attr_lvl_scale;
extern int sel_attr_lvl_font;
extern char lbl_00125BDC[], lbl_00125BE8[], lbl_00125BF4[], lbl_00125C08[];
extern char lbl_00125C44[], lbl_00125C4C[], lbl_00125C60[], lbl_00125C68[];
extern char lbl_00125C74[];
extern char lbl_00125D6C[], lbl_00125D74[], lbl_00125D80[], lbl_00125D8C[];
extern char lbl_00125D90[];

/* 0x74E70 */
GDL_STATIC __declspec(noinline) int useable_class(struct player *pp)
{
    if (pp->seltype < 8)
        return 1;
    return (pp->save.class_unlock & (1 << (pp->seltype - 8))) != 0;
}

/* 0x74EA0 */
GDL_STATIC __declspec(noinline) void init_blit_fx(int num, int idx, int state)
{
    sel_bg[num][idx].state = state;
    sel_bg[num][idx].timer = 0;
    if (state == 5) {
        MBBlitSetHide(sel_bg[num][idx].blit, 0);
        MBBlitSetAlpha(sel_bg[num][idx].blit, 255);
    }
}

/* 0x74EF0 */
int serve_blits(int num)
{
    int i;
    struct chr_select_blits *b;
    struct blitinst *blit;
    struct sel_romtex *tex;
    int v;
    int fh;
    int fw;
    float scale;
    int w;
    int t;
    int h;
    int n = 0;

    for (i = 0; i < 11; i++) {
        b = &sel_bg[num][i];
        blit = b->blit;
        switch (b->state) {
        case 1:
            b->state = 0;
            b->timer = 0;
            MBBlitSetHide(blit, 1);
            continue;
        case 3:
            tex = MBGetRomTexture(*(int *)((char *)blit + 4));
            w = tex->w;
            h = tex->h;
            b->timer = (b->timer + 1) & 0x3f;
            t = b->timer;
            if (t >= 0x20)
                t = 0x20 - (t & 0x1f);
            scale = (float)t * 0.025 + 1.0;
            fw = (int)(w * scale);
            fh = (int)(h * scale);
            MBBlitSetPos(blit, sel_xpos[num] + sel_bg_pos[i].x - fw / 2,
                         sel_bg_pos[i].y - fh / 2, (float)sel_bg_pos[i].z);
            MBBlitSetSize(blit, fw, fh);
            continue;
        case 2:
            t = b->timer + vb_elapsed;
            v = t * t;
            b->timer = t;
            MBBlitSetPos(blit, sel_xpos[num] + sel_bg_pos[i].x + v / 8,
                         t + v + t * 2, (float)sel_bg_pos[i].z);
            MBBlitSetAlpha(blit, v);
            MBBlitSetSize(blit, 0x80, 0x100 - v);
            if (v < 0x100) {
                MBBlitSetHide(blit, 0);
                break;
            }
            goto done;
        case 4:
            b->timer += vb_elapsed;
            tex = MBGetRomTexture(*(int *)((char *)blit + 4));
            v = b->timer >> 1;
            v = v * v;
            w = tex->w;
            h = tex->h;
            scale = (0x100 - v) * (1.0f / 256);
            fw = (int)(w * scale);
            fh = (int)(h * scale);
            MBBlitSetPos(blit, sel_xpos[num] + sel_bg_pos[i].x - fw / 2 + w / 2,
                         sel_bg_pos[i].y - fh / 2 + h / 2, (float)sel_bg_pos[i].z);
            MBBlitSetSize(blit, fw, fh);
            goto fin;
        case 5:
            b->timer += vb_elapsed;
            v = b->timer >> 1;
            v = v * v;
            if (v > 0x100)
                v = 0x100;
            MBBlitSetAlpha(blit, 0x100 - v);
            if (v >= 0x100) {
                b->state = 0;
                b->timer = 0;
            }
            break;
        case 6:
        case 7:
            b->timer += vb_elapsed;
            v = b->timer >> 1;
            if (b->state == 7) {
                v -= 16;
                if (v < 0)
                    v = 0;
            }
            v = v * v;
            MBBlitSetAlpha(blit, v);
        fin:
            if (v < 0x100)
                break;
        done:
            b->state = 0;
            b->timer = 0;
            MBBlitSetHide(blit, 1);
            break;
        default:
            continue;
        }
        n++;
    }
    return n;
}

/* 0x75210 */
GDL_STATIC void setup_tex(int pnum, int idx, int mbflags, int hide, char *fmt, ...)
{
    char desc[0x20];
    int tex;

#if defined(_M_IX86) || defined(__i386__)
    vsprintf(desc, fmt, (char *)(&fmt + 1));
#else
    {
        va_list ap;                              /* aarch64 passes them in registers */

        va_start(ap, fmt);
        vsprintf(desc, fmt, ap);
        va_end(ap);
    }
#endif
    tex = MBOX_FindTexture_Err(desc, 0, 1);
    MBBlitSetTex(sel_bg[pnum][idx].blit, tex, 0);
    MBBlitSetHide(sel_bg[pnum][idx].blit, hide);
    MBBlitSetSize(sel_bg[pnum][idx].blit, -1, -1);
    MBBlitSetFlags(sel_bg[pnum][idx].blit, -1, mbflags);
    MBBlitSetAlpha(sel_bg[pnum][idx].blit, 0);
    if (mbflags & 0x4000)
        MBBlitSetColor4(sel_bg[pnum][idx].blit, 0x80808080, 0x80808080,
                        0x80808080, 0x80808080);
}

/* 0x752D0 */
GDL_STATIC void hide_select_blits(int keep, int pnum)
{
    int i;
    int j;
    int first;

    if (pnum < 0) {
        first = 0;
        pnum = 3;
    } else {
        first = pnum;
    }
    for (i = first; i <= pnum; i++) {
        for (j = 0; j < 11; j++) {
            if (sel_bg[i][j].blit) {
                MBBlitSetHide(sel_bg[i][j].blit, !keep && (j <= 1 || j >= 9) ? 0 : 1);
                sel_bg[i][j].state = 0;
            }
        }
    }
}

/* 0x75340 */
GDL_STATIC __declspec(noinline) void set_selected_blit(int pnum, int seltype)
{
    setup_tex(pnum, 2, 0, 0, lbl_00125BDC, lbl_00123B60[seltype & 7]);
    MBBlitSetSize(sel_bg[pnum][2].blit, -1, 320);
}

/* 0x75380 */
void update_class_spec(int num)
{
    struct player *pp = &players[num];
    char *a;
    char *b;
    char *c;

    PlayerModel(num);
    setup_player_display(num);
    setup_tex(num, 2, 0, 0, lbl_00125BDC, lbl_00123B60[pp->alttype & 7]);
    MBBlitSetSize(sel_bg[num][2].blit, -1, 320);
    MBBlitSetHide(sel_bg[num][7].blit, 1);
    MBBlitSetHide(sel_bg[num][6].blit, 1);
    MBBlitSetHide(sel_bg[num][5].blit, 1);
    MBBlitSetHide(sel_bg[num][8].blit, 1);
    if (game_mode != 0x400B)
        return;
    switch (pp->state) {
    case 2:
        break;
    case 3:
        return;
    default:
        hide_select_blits(0, num);
        return;
    }
    switch (pp->mstate) {
    case 0:
    case 3:
        hide_select_blits(0, num);
        break;
    case 1:
        if (pp->alttype == 2 && pp->hidden == player_sumner_desc)
            setup_tex(num, 8, 0, 0, lbl_00125BE8);
        else
            setup_tex(num, 8, 0, 0, lbl_00125BF4, lbl_00123B60[pp->alttype]);
        break;
    case 4:
        MBBlitSetHide(sel_bg[num][2].blit, 1);
        if (useable_class(pp)) {
            a = lbl_00123BD4[pp->plyr_color];
            b = 0;
            c = lbl_00125C08;
        } else {
            a = lbl_00125C44;
            b = lbl_00125C4C;
            c = 0;
        }
        if (pp->seltype == 16)
            setup_tex(num, 3, 0, 0, lbl_00125C60);
        else
            setup_tex(num, 3, 0, 0, lbl_00125C68, lbl_00123B60[pp->seltype], a);
        if (c) {
            vb_counter;
            setup_tex(num, 8, 0, 0, lbl_00125C74, lbl_00123B60[pp->seltype]);
        } else {
            MBBlitSetHide(sel_bg[num][6].blit, 1);
            MBBlitSetHide(sel_bg[num][5].blit, 1);
            MBBlitSetHide(sel_bg[num][8].blit, 1);
        }
        if (b) {
            setup_tex(num, 7, 0, 0, b);
            sel_bg[num][7].state = 3;
            sel_bg[num][7].timer = 0;
        } else {
            MBBlitSetHide(sel_bg[num][7].blit, 1);
        }
        MBBlitSetHide(sel_bg[num][2].blit, 1);
        break;
    }
}

/* 0x75610 */
void update_class_attr(int num)
{
    struct player *pp = &players[num];
    struct P_SAVE_ATTS *att;
    int vals[4];
    int best;
    int lvl;
    int i;
    int x;
    int y;
    int w;
    int x0;
    float scale;
    int v0;
    int v1;
    int v2;
    int v3;
    char *s;
    char buf[32];

    LoadPlyrData(num, pp->alttype, 0);
    if (pp->lv <= 0)
        pp->lv = 1;
    switch (pp->state) {
    case 2:
        break;
    default:
        return;
    }
    switch (pp->mstate) {
    case 1:
        x = -64 - sel_xpos[num];
        y = sel_attr_lvl_y;
        sprintf(buf, lbl_00125D90, ExpToLevel(pp->exp));
        DrawTextScaled(x, y, sel_attr_lvl_font, 0xFFFFFF, sel_attr_lvl_scale, buf);
        return;
    case 4:
        break;
    default:
        return;
    }
    if (pp->seltype >= 8 && !(pp->save.class_unlock & (1 << (pp->seltype - 8))))
        return;
    if (pp->seltype == 16) {
        vals[0] = 999;
        vals[1] = 999;
        vals[2] = 999;
        vals[3] = 999;
        att = 0;
        lvl = 99;
        best = -1;
    } else {
        att = &pp->save.atts[pp->seltype];
        lvl = ExpToLevel(att->exp);
        LoadPlyrData(num, pp->seltype, 0);
        v0 = (int)(lbl_00BB4EE0[num]->fight_min + att->fight_add + (float)(lvl * 5 - 5));
        v1 = (int)(lbl_00BB4EE0[num]->speed_min + att->speed_add + (float)(lvl * 5 - 5));
        v2 = (int)(lbl_00BB4EE0[num]->armor_min + att->armor_add + (float)(lvl * 5 - 5));
        v3 = (int)(lbl_00BB4EE0[num]->magic_min + att->magic_add + (float)(lvl * 5 - 5));
        if (v0 > 999)
            v0 = 999;
        if (v1 > 999)
            v1 = 999;
        if (v2 > 999)
            v2 = 999;
        if (v3 > 999)
            v3 = 999;
        vals[0] = v0;
        vals[1] = v1;
        vals[2] = v2;
        vals[3] = v3;
        best = 0;
        w = 0;
        if (v0 > w) {
            w = v0;
            best = 0;
        }
        if (v1 > w) {
            w = v1;
            best = 1;
        }
        if (v2 > w) {
            w = v2;
            best = 2;
        }
        if (v3 > w)
            best = 3;
    }
    scale = sel_attr_text_scale;
    x0 = sel_xpos[num] + 0x51;
    y = sel_attr_pos[1];
    for (i = 0; i < 4; i++) {
        s = GetStringText(0xA7, i, 0);
        x = x0 - FontStringWidth(s, 6, scale);
        if (best == i)
            DrawGlowText(x, y - 2, scale, s);
        else
            DrawTextScaled(x, y - 2, 6, 0xFFFFFF, scale, s);
        x = sel_xpos[num] + sel_attr_pos[0];
        sprintf(buf, lbl_00125D6C, vals[i]);
        if (best == i)
            MBNewTempBlit(MBOX_FindTexture(lbl_00125D74, 0), x - 6, y - 6, 0x44, -1);
        DrawTextScaled(x, y, sel_attr_text_font, 0xFFFFFF, scale, buf);
        y += sel_attr_text_dy;
    }
    x = -64 - sel_xpos[num];
    y = sel_attr_lvl_y;
    if (att && att->exp > 0)
        sprintf(buf, lbl_00125D80, lvl);
    else
        sprintf(buf, lbl_00125D8C);
    DrawTextScaled(x, y, sel_attr_lvl_font, 0xFFFFFF, sel_attr_lvl_scale, buf);
}

/* 0x77490, asm (draft: only the call into init_blit_fx). Only the 32-bit
 * Xbox build compiles it (pc64 is MSVC too), so it doesn't stand in for the
 * real one (select.5.c). */
#if defined(_MSC_VER) && defined(_M_IX86)
void do_player_select(int pidx)
{
    init_blit_fx(pidx, 2, 5);
    set_selected_blit(pidx, players[pidx].seltype);
}
#endif
