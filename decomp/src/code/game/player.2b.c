/* code\game\player.c, fourth part: 0x619D0-0x62140 (do_got_it to
 * _PlayerIncSpeed). */
#include "game/player.h"

extern unsigned short box_lx[];
extern int lbl_00BD4C00;                         /* current world */
extern char lbl_00123EF4[];
extern char lbl_00123EF8[];
extern char lbl_00123F04[];
extern char lbl_00123F08[];
extern char lbl_00123F10[];
extern char lbl_00123F18[];
extern char lbl_00123F20[];
extern char lbl_00123F2C[];
extern char lbl_00123F34[];
extern char lbl_00123F3C[];
extern char lbl_00123F44[];
extern char lbl_00123F4C[];
extern char lbl_00123F58[];
extern char lbl_00123F64[];
extern char lbl_00123F6C[];
extern char lbl_00123F78[];

int sprintf(char *buf, const char *fmt, ...);
struct blitinst *MBOX_NewBlit(char *name, int x, int y);
void MBBlitGetPos(struct blitinst *blit, int *x, int *y, float *z);
void MBBlitSetY(struct blitinst *blit, int y);
void MBBlitSetSize(struct blitinst *blit, int width, int height);
void MBBlitSetPos(struct blitinst *blit, int x, int y, float z);

void do_got_it(void)
{
    GOT_IT *g;
    int i;
    int y;
    int x;
    int who;
    char buf[32];

    for (i = 0; i < 24; i++) {
        g = &got_it[i];
        who = g->who;
        switch (g->mode) {
        case -1:
            g->mode = 0;
            if (g->bkpic) {
                MBRemoveBlit(g->bkpic);
                g->bkpic = 0;
                MBRemoveBlit(g->pic);
                g->pic = 0;
            }
            break;
        case 4:
            if (g->bkpic) {
                MBBlitGetPos(g->bkpic, 0, &y, 0);
                y += vb_elapsed;
                if (y >= 400)
                    g->mode = -1;
                MBBlitSetY(g->bkpic, y);
                MBBlitSetY(g->pic, y + 16);
            }
            break;
        case 3:
            g->timer -= vb_elapsed;
            if (g->timer <= 0)
                g->mode++;
            break;
        case 2:
            if (g->bkpic) {
                MBBlitGetPos(g->bkpic, 0, &y, 0);
                y -= vb_elapsed;
                if (y <= 304) {
                    y = 304;
                    g->mode++;
                    g->timer = 90;
                }
                MBBlitSetY(g->bkpic, y);
                MBBlitSetY(g->pic, y + 16);
            }
            break;
        case 1:
            x = box_lx[who];
            sprintf(buf, lbl_00123EF4);
            switch (g->what) {
            case 2:
                g->bkpic = MBOX_NewBlit(buf, x, 0);
                if (g->value > 1)
                    g->pic = MBOX_NewBlit(lbl_00123EF8, x, 0);
                else
                    g->pic = MBOX_NewBlit(lbl_00123F04, x, 0);
                break;
            case 3:
                g->bkpic = MBOX_NewBlit(buf, x, 0);
                if (g->value >= 100)
                    g->pic = MBOX_NewBlit(lbl_00123F08, x, 0);
                else if (g->value <= -100)
                    g->pic = MBOX_NewBlit(lbl_00123F10, x, 0);
                else if (g->value >= 0)
                    g->pic = MBOX_NewBlit(lbl_00123F18, x, 0);
                else
                    g->pic = MBOX_NewBlit(lbl_00123F20, x, 0);
                break;
            case 4:
                g->bkpic = MBOX_NewBlit(buf, x, 0);
                g->pic = MBOX_NewBlit(lbl_00123F2C, x, 0);
                break;
            case 1:
                g->bkpic = MBOX_NewBlit(buf, x, 0);
                if (lbl_00BD4C00 == 12)
                    g->pic = MBOX_NewBlit(lbl_00123F34, x, 0);
                else if (g->value > 10)
                    g->pic = MBOX_NewBlit(lbl_00123F3C, x, 0);
                else
                    g->pic = MBOX_NewBlit(lbl_00123F44, x, 0);
                break;
            case 5:
            case 6:
            case 7:
            case 8:
            case 9:
                g->bkpic = MBOX_NewBlit(buf, x, 0);
                g->pic = MBOX_NewBlit(lbl_00123F4C, x, 0);
                break;
            case 10:
                g->bkpic = MBOX_NewBlit(buf, x, 0);
                g->pic = MBOX_NewBlit(lbl_00123F58, x, 0);
                break;
            case 15:
                g->bkpic = MBOX_NewBlit(buf, x, 0);
                g->pic = MBOX_NewBlit(lbl_00123F64, x, 0);
                break;
            case 16:
                g->bkpic = MBOX_NewBlit(buf, x, 0);
                g->pic = MBOX_NewBlit(lbl_00123F6C, x, 0);
                break;
            case 13:
                g->bkpic = MBOX_NewBlit(buf, x, 0);
                g->pic = MBOX_NewBlit(lbl_00123F78, x, 0);
                break;
            default:
                got_it[i].mode = 0;
                return;
            }
            if (g->bkpic) {
                MBBlitSetSize(g->bkpic, 128, 0);
                MBBlitSetPos(g->bkpic, x, 384, 63980.0f);
            }
            if (g->pic) {
                MBBlitSetSize(g->pic, 128, 0);
                MBBlitSetPos(g->pic, x, 400, 63979.0f);
            }
            g->mode++;
            break;
        }
    }
}

/* per-player HUD blits, file statics not in the PDB's globals */
extern struct blitinst *lbl_00BCD700[4];
extern struct blitinst *lbl_00BCD780[4][12];
extern struct blitinst *lbl_00BCD860[4][6];
extern struct blitinst *lbl_00BCD8E0[4][7];
extern struct blitinst *lbl_00BCDB40[4][8];
extern struct blitinst *lbl_00BCDBC0[4][4];
extern struct blitinst *lbl_00136A2C[4];
extern struct blitinst *lbl_00136A3C[4];
extern int PlayerWindowsHidden;

void MBBlitSetAlpha(struct blitinst *blit, int alpha);

void SetPlayerWindows(int hide)
{
    int alpha = hide ? 255 : 0;
    int i, j;

    for (i = 0; i < 4; i++) {
        for (j = 0; j < 6; j++)
            if (lbl_00BCD860[i][j])
                MBBlitSetAlpha(lbl_00BCD860[i][j], alpha);
        for (j = 0; j < 12; j++)
            if (lbl_00BCD780[i][j])
                MBBlitSetAlpha(lbl_00BCD780[i][j], alpha);
        for (j = 0; j < 8; j++)
            if (lbl_00BCDB40[i][j])
                MBBlitSetAlpha(lbl_00BCDB40[i][j], alpha);
        for (j = 0; j < 4; j++)
            if (lbl_00BCDBC0[i][j])
                MBBlitSetAlpha(lbl_00BCDBC0[i][j], alpha);
        if (lbl_00BCD700[i])
            MBBlitSetAlpha(lbl_00BCD700[i], alpha);
        if (lbl_00136A2C[i])
            MBBlitSetAlpha(lbl_00136A2C[i], alpha);
        if (lbl_00136A3C[i])
            MBBlitSetAlpha(lbl_00136A3C[i], alpha);
        for (j = 0; j < 7; j++)
            MBBlitSetAlpha(lbl_00BCD8E0[i][j], alpha);
    }
    PlayerWindowsHidden = hide;
}

/* per-character attribute ranges, indexed by player */
struct plyr_ranges {
    char pad0[0x28];
    float fight_min;                             /* 0x28 */
    float fight_max;                             /* 0x2C */
    float speed_min;                             /* 0x30 */
    float speed_max;                             /* 0x34 */
    float armor_min;                             /* 0x38 */
    float armor_max;                             /* 0x3C */
    float magic_min;                             /* 0x40 */
    float magic_max;                             /* 0x44 */
};

#define MIN(a, b) ((a) < (b) ? (a) : (b))

extern struct plyr_ranges *lbl_00BB4EE0[];
extern char *player_sumner_desc;

void LoadPlyrData(int plyr, int alttype, int flag);

void PlayerUpdateAtts(struct player *pp, int alttype, struct P_SAVE_ATTS *sa)
{
    int plyr = pp->index;
    float lv, f;

    if (pp->alttype == 2 && pp->hidden == player_sumner_desc) {
        pp->atts.base_fight = 999.0f;
        pp->atts.base_armor = 999.0f;
        pp->atts.base_magic = 999.0f;
        pp->atts.base_speed = 999.0f;
        return;
    }
    if (!sa)
        sa = &pp->save.atts[alttype];
    LoadPlyrData(plyr, alttype, 0);
    lv = (float)(pp->lv * 5 - 5);

    f = lbl_00BB4EE0[plyr]->fight_min + lv;
    f = MIN(f, lbl_00BB4EE0[plyr]->fight_max) + sa->fight_add;
    pp->atts.base_fight = MIN(f, 999.0);

    f = lbl_00BB4EE0[plyr]->armor_min + lv;
    f = MIN(f, lbl_00BB4EE0[plyr]->armor_max) + sa->armor_add;
    pp->atts.base_armor = MIN(f, 999.0);

    f = lbl_00BB4EE0[plyr]->magic_min + lv;
    f = MIN(f, lbl_00BB4EE0[plyr]->magic_max) + sa->magic_add;
    pp->atts.base_magic = MIN(f, 999.0);

    f = lbl_00BB4EE0[plyr]->speed_min + lv;
    f = MIN(f, lbl_00BB4EE0[plyr]->speed_max) + sa->speed_add;
    pp->atts.base_speed = MIN(f, 999.0);
}

void PlayerIncFight(struct player *pp, int n)
{
    pp->save.atts[pp->alttype].fight_add += n;
    PlayerUpdateAtts(pp, pp->alttype, 0);
}

void PlayerIncArmor(struct player *pp, int n)
{
    pp->save.atts[pp->alttype].armor_add += n;
    PlayerUpdateAtts(pp, pp->alttype, 0);
}

void PlayerIncMagic(struct player *pp, int n)
{
    pp->save.atts[pp->alttype].magic_add += n;
    PlayerUpdateAtts(pp, pp->alttype, 0);
}

void PlayerIncSpeed(struct player *pp, int n)
{
    pp->save.atts[pp->alttype].speed_add += n;
    PlayerUpdateAtts(pp, pp->alttype, 0);
}
