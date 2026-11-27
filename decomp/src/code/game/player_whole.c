/* code\game\player.c, fourteenth part: whole-file source for player.32.c
 * (_draw_power_meter to del_item_blits, 0x67EC0-0x68960) and player.14b.c
 * (_WritePlayerInfo, 0x69AA0-0x69BFF). Each unit includes it and cc.py drops
 * what lies outside the unit. write_health_and_items (0x69540) is parked: the
 * draft below has the original's code but for a register permutation (the
 * original keeps p in ebp and show in esi, and saves ebx only around the
 * stretch that keeps 11 in it; cl keeps p in esi, show in ebx and 11 in ebp,
 * so pal moves to ebp later on). write_gold, write_health, debug_player_pos
 * and show_crystals take their plyr or p in a register, which cl does only
 * for statics called from the same file, hence the whole file. */
#include "game/player.h"
#include "shared/gamedefs.h"
#include "shared/mb_model.h"
#include "mb/mb_font.h"

extern int active_players;
extern int optmenu_active;
extern int NumLivePlayers;
extern int full_screen_inventory_up;
extern int XYPrintBlackBG;
extern int It;
extern int PlayerWindowsHidden;
extern float SPF;
extern int button_x_tex;
extern int button_tri_tex;
extern unsigned short box_lx[];
extern unsigned short box_cx[4];
extern unsigned int player_pal[];
extern int MAX_CRYSTALS[9];
extern char lbl_00123B60[][4];                   /* per-type model prefixes */
extern char lbl_00129B30[][8];                   /* crystal texture names */
extern int lbl_00129B78[];                       /* gargoyle item counts */
extern char lbl_00129B84[][14];                  /* gargoyle item textures */
extern char lbl_00136A0C[];                      /* name buffer */
extern struct blitinst *lbl_00136A04;            /* the "It" marker */
extern int lbl_00136A08;                         /* key texture */
extern int lbl_001369F0[5];                      /* potion textures */
extern struct blitinst *lbl_00BCD860[4][6];
extern struct blitinst *lbl_00BCD8E0[4][7];
extern struct blitinst *lbl_00136A2C[4];
extern struct blitinst *lbl_00136A3C[4];
extern int lbl_00BCD840;
extern int lbl_00BCDEE4;
extern int lbl_00BD4AD8;                         /* coins for a secret class */
extern int lbl_00BD4C00;                         /* current world */
#define lbl_00BD4D40 (Options.showpos)  /* Options.showpos (0xBD4D40) */
extern int lbl_00BEDBD8;
/* PlayerControl[i].joymag (0xBEADE0 = PlayerControl + 0x20), as rows of the 0x3C-byte PLAYERCONTROL. */
#define lbl_00BEADE0 ((float (*)[15])&PlayerControl[0].joymag)

extern char lbl_00124D4C[];
extern char lbl_00124D50[];
extern char lbl_00124D54[];
extern char lbl_00124D60[];
extern char lbl_00124D74[];
extern char lbl_00124D80[];
extern char lbl_00124D90[];
extern char lbl_00124D9C[];
extern char lbl_00124DA8[];
extern char lbl_00124DB0[];
extern char lbl_00124DB8[];
extern char lbl_00124DBC[];
extern char lbl_00124DC0[];
extern char lbl_00124DCC[];
extern char lbl_00124DD4[];
extern char lbl_00124DDC[];
extern char lbl_00124DEC[];
extern char lbl_00124DF4[];

extern struct blitinst *lbl_00BCD780[4][12];
extern struct blitinst *lbl_00BCDB40[4][8];
extern unsigned int vb_elapsed_ctl;

/* the status panel's icon blits, placed per player */
struct plyr_panelicon {
    int tex;                                     /* 0x00 */
    char *name;                                  /* 0x04 */
    int x;                                       /* 0x08 */
    int y;                                       /* 0x0C */
    int z;                                       /* 0x10 */
}; /* 0x14 */
extern struct plyr_panelicon tb_info[7];

int sprintf(char *buf, const char *fmt, ...);
void MBBlitSetPos(struct blitinst *blit, int x, int y, float z);
void MBBlitSetColor(struct blitinst *blit, unsigned int color);
void MBBlitSetAlpha(struct blitinst *blit, int alpha);
ROMTEX *MBGetRomTexture(unsigned int texidx);
int FontStringWidth(char *s, int font, float scale);
#include "game/fontmsg.h"
float MBSetFontZ(float z);
unsigned int MBSetFontFlags(unsigned int flags);
void text_set_color(int color);
void get_screen_pos(int num, float *x, float *y, float *point);
void MBWorldToScreen(float *screen, float *world);
int MBOX_FindTexture(char *name, struct TEXDEF **tex);
struct blitinst *MBNewTempBlit(int texidx, int x, int y, int w, int h);
struct blitinst *MBOX_NewBlit(char *name, int x, int y);
void MBBlitSetHide(struct blitinst *blit, int hide);
void MBBlitSetZ(struct blitinst *blit, float z);
void MBBlitSetSize(struct blitinst *blit, int width, int height);
int PlayerNumCrystals(int pidx, int idx);
int PlayerNumGargItems(int pidx, int idx);
void mini_inventory_update(int plyr);
void setup_player_display(int plyr);
void draw_power_meter(int plyr);
void ShowRuneStones(void);

void draw_power_meter(int plyr)
{
    struct player *p = &players[plyr];
    int i;
    int cur;
    int lvl;
    int t;
    int n;
    int w;
    int v;
    unsigned int col1;
    unsigned int col2;
    float f;
    float x;
    ROMTEX *tex;

    for (i = 0; i < 7; i++)
        MBBlitSetHide(lbl_00BCD8E0[plyr][i], 1);

    x = p->powcur * 0.01;
    if (x < 0.4)
        cur = 1;
    else if (x < 0.99)
        cur = 2;
    else
        cur = 3;

    if (p->power > 100.0)
        p->power = 100.0f;
    if (p->powcur < p->power) {
        p->powcur += vb_elapsed_ctl;
        if (p->powcur > p->power)
            p->powcur = p->power;
    } else {
        p->powcur -= vb_elapsed_ctl * 2;
        if (p->powcur < p->power)
            p->powcur = p->power;
    }

    x = p->powcur * 0.01;
    if (x < 0.4) {
        f = x * 2.5f;
        lvl = 1;
    } else if (x < 0.99) {
        f = (x - 0.4f) * 1.6666666f;
        lvl = 2;
    } else {
        f = 1.0f;
        lvl = 3;
    }

    if (cur == lvl) {
        if (cur == 3 && !p->power_bar_mode)
            cur = -1;
    }
    if (cur != lvl) {
        p->power_bar_timer = 0;
        p->power_bar_mode = (lvl == 3) + 1;
    }

    MBBlitSetHide(lbl_00BCD8E0[plyr][1], 0);
    MBBlitSetHide(lbl_00BCD8E0[plyr][0], 0);
    MBBlitSetHide(lbl_00BCD8E0[plyr][2], 0);

    switch (p->power_bar_mode) {
    case 0:
        col1 = 0;
        col2 = 0;
        v = (int)(f * 127.0 + 128.0);
        switch (lvl) {
        case 0:
            col1 = (v & 0xFF) << 8;
            col2 = 0;
            break;
        case 1:
            col1 = (((v & 0xFF) << 8 | (v & 0xFF)) << 8);
            col2 = 0;
            break;
        case 2:
        case 3:
            col1 = (v & 0xFF) << 16;
            col2 = 0xFFFF00;
            break;
        }
        tex = MBGetRomTexture(lbl_00BCD8E0[plyr][0]->tex_idx);
        w = tex->Width;
        n = (int)(w * f) >> 1;
        if (n < 1)
            n = 1;
        MBBlitSetPos(lbl_00BCD8E0[plyr][0],
                     w / 2 - n + plyr * 128 + tb_info[0].x, tb_info[0].y,
                     (float)tb_info[0].z);
        MBBlitSetSize(lbl_00BCD8E0[plyr][0], n * 2, 0);
        MBBlitSetPos(lbl_00BCD8E0[plyr][1], plyr * 128 + tb_info[1].x,
                     tb_info[1].y, (float)tb_info[1].z);
        MBBlitSetColor(lbl_00BCD8E0[plyr][0], col1);
        MBBlitSetColor(lbl_00BCD8E0[plyr][1], col2);
        break;
    case 1:
        t = p->power_bar_timer >> 2;
        if (t >= 5 && t < 10)
            t = 9 - t;
        if (t < 5) {
            MBBlitSetHide(lbl_00BCD8E0[plyr][6], 0);
            MBBlitSetTex(lbl_00BCD8E0[plyr][6], tb_info[6].tex, t);
        } else {
            p->power_bar_mode = 0;
        }
        break;
    case 2:
        t = (p->power_bar_timer << 9) / 120;
        if (t > 255 && t <= 511)
            t = 511 - t;
        if (t <= 255) {
            MBBlitSetHide(lbl_00BCD8E0[plyr][3], 0);
            MBBlitSetAlpha(lbl_00BCD8E0[plyr][3], 255 - t);
        } else {
            p->power_bar_timer = 0;
        }
        MBBlitSetColor(lbl_00BCD8E0[plyr][0], 0xFF0000);
        MBBlitSetColor(lbl_00BCD8E0[plyr][1], 0xFF0000);
        break;
    }
    p->power_bar_timer += vb_elapsed;
}

static void write_gold(int plyr, int show)
{
    struct player *p = &players[plyr];
    char buf[8];
    int w;

    if (lbl_00BCD860[plyr][4]) {
        if (p->gold > 99999)
            p->gold = 99999;
        if (show) {
            sprintf(buf, lbl_00124D4C, p->gold);
            w = FontStringWidth(buf, 4, 1.0f);
            DrawText(box_lx[plyr] - w + 0x3C, 0x167, 4, player_pal[p->plyr_color], buf);
            MBBlitSetHide(lbl_00BCD860[plyr][4], 0);
        } else {
            MBBlitSetHide(lbl_00BCD860[plyr][4], 1);
        }
    }
}

static void write_health(int plyr, int show)
{
    struct player *p = &players[plyr];
    char buf[16];
    int w;

    if (lbl_00BCD860[plyr][5]) {
        if (p->health > 9999.0)
            p->health = 9999.0f;
        if (show) {
            sprintf(buf, lbl_00124D50, (int)p->health);
            w = FontStringWidth(buf, 4, 1.0f);
            DrawText(box_lx[plyr] - w + 0x74, 0x167, 4, player_pal[p->plyr_color], buf);
            MBBlitSetHide(lbl_00BCD860[plyr][5], 0);
        } else {
            MBBlitSetHide(lbl_00BCD860[plyr][5], 1);
        }
    }
}

static void debug_player_pos(int plyr)
{
    struct player *p = &players[plyr];
    char *name = lbl_00124D54;
    unsigned int flags;
    float sx, sy;
    float scr[4];

    if (game_mode != 0x4010)
        return;
    text_set_color(0x80FF80);
    get_screen_pos(0, &sx, &sy, p->objgrp.attn_pos);
    XYPrintBlackBG = 1;
    if (p->wall_wobj && lbl_00BEADE0[plyr][0] != 0.0f)
        name = (char *)p->wall_wobj;
    else if (p->floor_wobj)
        name = (char *)p->floor_wobj;
    flags = MBSetFontFlags(0x40000);
    sy = 330.0f;
    DrawText(box_lx[plyr] + 8, 0x14A, 1, 0xFFFFFF, name);
    sy += 10.0f;
    sprintf(lbl_00136A0C, lbl_00124D60, p->objgrp.worldmat[3][0],
            p->objgrp.worldmat[3][1], p->objgrp.worldmat[3][2]);
    DrawText(box_lx[plyr] + 8, (int)sy, 1, 0xFFFFFF, lbl_00136A0C);
    sy += 10.0f;
    MBWorldToScreen(scr, p->objgrp.worldmat[3]);
    sprintf(lbl_00136A0C, lbl_00124D74, scr[0], scr[1]);
    DrawText(box_lx[plyr] + 8, (int)sy, 1, 0xFFFFFF, lbl_00136A0C);
    MBSetFontFlags(flags);
}

void ShowRuneStones(void)
{
    struct player *p;
    int i;
    int j;
    int state;

    if (lbl_00BCD840 > 0 && !optmenu_active) {
        lbl_00BCD840 -= vb_elapsed;
        if (lbl_00BCD840 < 0)
            lbl_00BCD840 = 0;
        for (i = 0; i < 4; i++) {
            p = &players[i];
            state = p->state;
            if (p->disp_flag & 2)
                continue;
            p->disp_flag |= 2;
            if (state == 1 || state == 2 || state == 4 || state == 5) {
                for (j = 0; j < 8; j++) {
                    if (lbl_00BCDB40[i][j])
                        MBBlitSetHide(lbl_00BCDB40[i][j],
                                      !(p->save.stuff[p->alttype].shards & (1 << j)));
                }
            } else {
                for (j = 0; j < 8; j++) {
                    if (lbl_00BCDB40[i][j])
                        MBBlitSetHide(lbl_00BCDB40[i][j], 1);
                }
            }
            if (game_mode & 0x8000)
                continue;
            if (state == 1 || state == 5) {
                for (j = 0; j < 12; j++) {
                    if (lbl_00BCD780[i][j])
                        MBBlitSetHide(lbl_00BCD780[i][j], !(p->runes & (1 << j)));
                }
            }
        }
    } else {
        for (i = 0; i < 4; i++) {
            for (j = 0; j < 8; j++) {
                if (lbl_00BCDB40[i][j])
                    MBBlitSetHide(lbl_00BCDB40[i][j], 1);
            }
        }
    }
}

static void show_crystals(struct player *p)
{
    int plyr;
    int idx;
    int have;
    int max;
    int tex;

    if (lbl_00BCD840 > 0 || optmenu_active || game_mode != 0x4010)
        return;
    if (!(p->show_crystal_time > 0.0))
        return;
    p->show_crystal_time -= SPF;
    plyr = p->index;
    idx = p->show_crystal_idx;
    if (idx >= 0x200) {
        have = p->numcoins;
        max = lbl_00BD4AD8;
        idx -= 0x200;
        if (idx < 16)
            sprintf(lbl_00136A0C, lbl_00124DC0, lbl_00123B60[idx]);
        else
            sprintf(lbl_00136A0C, lbl_00124DCC);
    } else if (idx >= 0x100) {
        idx -= 0x100;
        have = PlayerNumGargItems(plyr, idx);
        max = lbl_00129B78[idx];
        sprintf(lbl_00136A0C, lbl_00124DD4, lbl_00129B84[idx]);
    } else {
        have = PlayerNumCrystals(plyr, idx);
        max = MAX_CRYSTALS[idx];
        sprintf(lbl_00136A0C, lbl_00124DDC, lbl_00129B30[idx]);
    }
    lbl_00136A0C[14] = 0;
    tex = MBOX_FindTexture(lbl_00136A0C, 0);
    MBNewTempBlit(tex, box_lx[plyr] + 0x1C, 0x120, 16, 16);
    if (have < 0)
        have = max;
    sprintf(lbl_00136A0C, lbl_00124DEC, have, max);
    DrawTextScaled(box_lx[plyr] + 0x30, 0x124, 1, 0xFFFFFF, 1.5f, lbl_00136A0C);
}

void del_item_blits(void)
{
}

/* drawn is volatile so cl keeps it in memory, as the original does; the
 * button prompts' x shares show's register in the original, so it is show */
static void write_health_and_items(int plyr)
{
    volatile int drawn;
    int show;
    struct player *p = &players[plyr];
    unsigned int pal = player_pal[p->plyr_color];
    int i;
    float z;
    struct blitinst *blit;
    char buf[32];

    drawn = 0;
    show = 1;
    mini_inventory_update(plyr);
    z = MBSetFontZ(63990.0f);
    if (lbl_00BCDEE4 || lbl_00BD4D40)
        drawn = show;
    if (game_mode == 0x4010 && NumLivePlayers > 0 && p->state == 11 && p->mstate == 1) {
        show = box_lx[plyr] + 6;
        drawn = 1;
        MBNewTempBlit(button_x_tex, show, 0x14C, 14, 14);
        MBNewTempBlit(button_tri_tex, show, 0x160, 14, 14);
        show += 14;
        DrawTextScaled(show, 0x150, 1, 0xFFFFFF, 1.2f, lbl_00124D80);
        DrawTextScaled(show, 0x164, 1, 0xFFFFFF, 1.2f, lbl_00124D90);
        show = 0;
    }
    if ((p->state == 5 || p->state == 11) && game_mode != 0x400D &&
        game_mode != 0x4013 && game_mode != 0x4017 && !drawn) {
        drawn = 1;
        setup_player_display(plyr);
        if (p->state == 11)
            DrawTextScaled(-box_cx[plyr], 0x154, 1, pal, 1.2f, lbl_00124D9C);
        else
            drawn = 0;
    }
    if (show && !PlayerWindowsHidden) {
        write_gold(plyr, 1);
        write_health(plyr, 1);
    } else {
        blit = lbl_00BCD860[plyr][4];
        if (blit) {
            if (p->gold > 99999)
                p->gold = 99999;
            MBBlitSetHide(blit, 1);
        }
        blit = lbl_00BCD860[plyr][5];
        if (blit) {
            if (p->health > 9999.0)
                p->health = 9999.0f;
            MBBlitSetHide(blit, 1);
        }
    }

    switch (p->disp_mode) {
    case 6:
        if (!drawn)
            DrawTextScaled(-box_cx[plyr], 0x153, 7, pal, 0.667f, p->save.name);
        break;
    case 1:
    case 2:
        if (lbl_00BD4D40 && p->state == 1) {
            drawn = 1;
            if (lbl_00BD4D40 == 1)
                debug_player_pos(plyr);
            else
                DrawText(box_lx[plyr] + 8, 0x154, 1, 0xFFFFFF, lbl_00124DA8, p->exp);
            goto level;
        }
    case 5:
        if (!drawn)
            DrawTextScaled(-box_cx[plyr], 0x153, 7, pal, 0.667f, p->save.name);
    level:
        if (lbl_00BCDEE4 || !drawn) {
            sprintf(buf, lbl_00124DB0, p->lv);
            DrawText(-box_cx[plyr], 0x146, 1, 0xFFFFFF, buf);
        }
        break;
    }

    if (p->state != 2 && p->disp_mode && !PlayerWindowsHidden) {
        if (p->keys > 0) {
            blit = MBNewTempBlit(lbl_00136A08, box_lx[plyr] + 8, 0x143, -1, -1);
            MBBlitSetZ(blit, 64000.0f);
            sprintf(buf, lbl_00124DB8, p->keys);
            DrawTextScaled(box_lx[plyr] + 0x1A, 0x147, 4, pal, 0.8f, buf);
        }
        if (p->numpotions > 0) {
            blit = MBNewTempBlit(lbl_001369F0[p->potion_type[p->numpotions - 1]],
                                 box_lx[plyr] + 0x66, 0x143, -1, -1);
            MBBlitSetZ(blit, 64000.0f);
            sprintf(buf, lbl_00124DBC, p->numpotions);
            DrawTextScaled(box_lx[plyr] + 0x5C, 0x147, 4, pal, 0.8f, buf);
        }
    }

    if (p->health > 0.0f && !full_screen_inventory_up) {
        if (game_mode == 0x4010 && p->quest_item && lbl_00BD4C00 != 13)
            MBBlitSetHide(lbl_00136A3C[plyr], 0);
        else
            MBBlitSetHide(lbl_00136A3C[plyr], 1);
        if ((game_mode == 0x4010 || game_mode == 0x400F) && (p->runes & 0x1000))
            MBBlitSetHide(lbl_00136A2C[plyr], 0);
        else
            MBBlitSetHide(lbl_00136A2C[plyr], 1);
        if (game_mode == 0x4010)
            draw_power_meter(plyr);
    } else {
        for (i = 0; i < 7; i++)
            MBBlitSetHide(lbl_00BCD8E0[plyr][i], 1);
    }
    MBSetFontZ(z);
}

void WritePlayerInfo(int plyr)
{
    struct player *p;
    int i;
    int end;

    if ((game_mode & 0x8000) && lbl_00BEDBD8)
        return;
    if (plyr >= 0) {
        if (!(active_players & (1 << plyr)))
            return;
        i = plyr;
        end = plyr + 1;
    } else {
        i = 0;
        end = 4;
    }
    for (p = &players[i]; i < end; i++, p++) {
        if (!(active_players & (1 << i)) || (p->disp_flag & 1))
            continue;
        p->disp_flag |= 1;
        switch (p->disp_mode) {
        case 0:
        case 3:
            break;
        case 6:
        case 10:
            write_health_and_items(i);
            break;
        default:
            write_health_and_items(i);
            show_crystals(p);
            break;
        }
    }
    if (plyr < 0) {
        ShowRuneStones();
        if (lbl_00136A04) {
            MBRemoveBlit(lbl_00136A04);
            lbl_00136A04 = 0;
        }
        if (It >= 0 && (active_players & (1 << It))) {
            lbl_00136A04 = MBOX_NewBlit(lbl_00124DF4, box_lx[It] + 0x22, -0x15D);
            MBBlitSetSize(lbl_00136A04, 32, 32);
            MBBlitSetZ(lbl_00136A04, 64000.0f);
        }
    }
}
