/* code\game\player.c, fourteenth part: 0x691B0-0x6953F
 * (_setup_player_display). */
#include "game/player.h"

extern int active_players;
extern unsigned short box_lx[];
extern unsigned int player_rgb[];
extern unsigned int player_inactive_rgb[];
extern char lbl_00123B60[][4];                   /* per-type model prefixes */
extern struct blitinst *lbl_00BCD700[4];
extern struct blitinst *lbl_00BCD780[4][12];
extern struct blitinst *lbl_00BCD860[4][6];
extern struct blitinst *lbl_00136A3C[4];

extern char lbl_00124CF8[];
extern char lbl_00124CFC[];
extern char lbl_00124D00[];
extern char lbl_00124D0C[];
extern char lbl_00124D14[];
extern char lbl_00124D1C[];
extern char lbl_00124D30[];
extern char lbl_00124D40[];

int sprintf(char *buf, const char *fmt, ...);
int get_display_mode(int plyr);
void del_player_blits(int plyr);
int MBOX_FindTexture_Err(char *name, struct TEXDEF **tex, int err);
int MBOX_FindTexture_Sub(char *name, struct TEXDEF **tex, int mbidx_min,
                         int mbidx_max, int err);
void MBBlitSetTex(struct blitinst *blit, int texidx, int texadd);
void MBBlitSetHide(struct blitinst *blit, int hide);
void MBBlitSetColor(struct blitinst *blit, unsigned int color);
void MBBlitSetPos(struct blitinst *blit, int x, int y, float z);
void MBBlitSetFlags(struct blitinst *blit, int mask, int flags);

void setup_player_display(int plyr)
{
    struct player *p = &players[plyr];
    int x = box_lx[plyr];
    int mode = get_display_mode(plyr);
    int color = p->plyr_color;
    int alt;
    int type;
    int tex;
    int i;
    char buf[32];

    del_player_blits(plyr);
    alt = p->alttype;
    p->disp_mode = mode;
    tex = MBOX_FindTexture_Err(lbl_00124CF8, 0, 1);
    MBBlitSetTex(lbl_00BCD860[plyr][0], tex, 0);
    MBBlitSetHide(lbl_00BCD860[plyr][0], 0);
    tex = MBOX_FindTexture_Err(lbl_00124CFC, 0, 1);
    MBBlitSetTex(lbl_00BCD860[plyr][1], tex, 0);
    MBBlitSetHide(lbl_00BCD860[plyr][1], 0);
    if (!p->state)
        MBBlitSetColor(lbl_00BCD860[plyr][1], player_inactive_rgb[color]);
    else
        MBBlitSetColor(lbl_00BCD860[plyr][1], player_rgb[color]);
    tex = MBOX_FindTexture_Err(lbl_00124D00, 0, 1);
    MBBlitSetTex(lbl_00BCD860[plyr][2], tex, 0);
    MBBlitSetHide(lbl_00BCD860[plyr][2], 0);
    tex = MBOX_FindTexture_Err(lbl_00124D0C, 0, 1);
    MBBlitSetTex(lbl_00BCD860[plyr][4], tex, 0);
    MBBlitSetHide(lbl_00BCD860[plyr][4], 0);
    MBBlitSetPos(lbl_00BCD860[plyr][4], x + 6, 0x165, 63990.0f);
    tex = MBOX_FindTexture_Err(lbl_00124D14, 0, 1);
    MBBlitSetTex(lbl_00BCD860[plyr][5], tex, 0);
    MBBlitSetHide(lbl_00BCD860[plyr][5], 0);
    MBBlitSetPos(lbl_00BCD860[plyr][5], x + 0x3D, 0x165, 63990.0f);

    switch (mode) {
    case 0:
    case 3:
        MBBlitSetHide(lbl_00BCD860[plyr][4], 1);
        MBBlitSetHide(lbl_00BCD860[plyr][5], 1);
        break;
    case 6:
        type = p->seltype;
        goto show;
    case 1:
    case 2:
    case 5:
        type = alt;
    show:
        MBBlitSetHide(lbl_00BCD860[plyr][4], 0);
        MBBlitSetHide(lbl_00BCD860[plyr][5], 0);
        sprintf(buf, lbl_00124D1C);
        tex = MBOX_FindTexture_Sub(buf, 0, 0, 0, 1);
        MBBlitSetTex(lbl_00BCD860[plyr][0], tex, 0);
        sprintf(buf, lbl_00124D30, lbl_00123B60[type]);
        tex = MBOX_FindTexture_Err(buf, 0, 1);
        MBBlitSetTex(lbl_00BCD860[plyr][1], tex, 0);
        if (!(game_mode & 0x8000)) {
            for (i = 0; i < 12; i++)
                MBBlitSetHide(lbl_00BCD780[plyr][i], !(p->runes & (1 << i)));
        }
        if (active_players & (1 << plyr))
            MBBlitSetHide(lbl_00BCD700[plyr], 0);
        tex = MBOX_FindTexture_Err(lbl_00124D40, 0, 0);
        MBBlitSetTex(lbl_00136A3C[plyr], tex, 0);
        break;
    }

    if (game_mode != 0x400B && game_mode != 0x4012) {
        MBBlitSetFlags(lbl_00BCD860[plyr][0], ~0x4010, 0);
        MBBlitSetFlags(lbl_00BCD860[plyr][2], ~0x4010, 0);
    } else {
        MBBlitSetFlags(lbl_00BCD860[plyr][0], -1, 0x4010);
        MBBlitSetFlags(lbl_00BCD860[plyr][2], -1, 0x4010);
    }
}
