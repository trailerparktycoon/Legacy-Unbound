/* code\game\player.c, thirteenth part, third unit: 0x68D80-0x691AF
 * (_PlayerRestoreState to _PlayerWriteSaveFile). */
#include "game/player.h"
#include "game/glue.h"

extern char *player_sumner_desc;
extern int lbl_00BD4BC0;                         /* current level */
extern int lbl_00BD4C00;                         /* current world */
extern struct blitinst *lbl_00BCD700[4];
extern struct blitinst *lbl_00BCD780[4][12];
extern struct blitinst *lbl_00BCD860[4][6];
extern struct blitinst *lbl_00BCDB40[4][8];
extern struct blitinst *lbl_00BCDBC0[4][4];
extern struct blitinst *lbl_00136A2C[4];
extern struct blitinst *lbl_00136A3C[4];

void check_player_atts(struct player *p);
void clear_player(int plyr, int arg);
int ExpToLevel(int xp);
void *memset(void *dst, int c, unsigned int n);
void *memcpy(void *dst, const void *src, unsigned int n);
void PlayerUpdateAtts(struct player *pp, int alttype, struct P_SAVE_ATTS *sa);
void MBBlitSetHide(struct blitinst *blit, int hide);
int XBOX_SaveGauntletPlayer(struct P_SAVE *saveInfo, int saveSlotNum);

void player_get_from_save(struct player *p, int alt);

void PlayerRestoreState(int plyr)
{
    struct player *p = &players[plyr];
    float h;

    if (p->alttype == 2 && p->hidden == player_sumner_desc) {
        h = (p->lv - 1) * 100.0 + 500.0;
        if (h > 9999.0f)
            h = 9999.0f;
        p->health = h;
    } else {
        p->save = p->save_backup;
        player_get_from_save(p, -1);
    }
}

void PlayersRestoreHealth(void)
{
    struct player *p;
    float h;
    int i;

    for (i = 0, p = players; i < 4; i++, p++) {
        if (p->state == 8)
            p->state = 1;
        if (p->alttype == 2 && p->hidden == player_sumner_desc) {
            h = (p->lv - 1) * 100.0 + 500.0;
            if (h > 9999.0f)
                h = 9999.0f;
            p->health = h;
        } else {
            p->health = p->save.atts[p->alttype].health;
        }
    }
}

void del_player_blits(int plyr)
{
    int i;

    for (i = 0; i < 6; i++)
        MBBlitSetHide(lbl_00BCD860[plyr][i], 1);
    for (i = 0; i < 12; i++)
        MBBlitSetHide(lbl_00BCD780[plyr][i], 1);
    for (i = 0; i < 8; i++)
        MBBlitSetHide(lbl_00BCDB40[plyr][i], 1);
    for (i = 0; i < 4; i++)
        MBBlitSetHide(lbl_00BCDBC0[plyr][i], 1);
    MBBlitSetHide(lbl_00136A2C[plyr], 1);
    MBBlitSetHide(lbl_00136A3C[plyr], 1);
    MBBlitSetHide(lbl_00BCD700[plyr], 1);
}

void player_store_in_save(struct player *p)
{
    int total = 0;
    int plyr = p->index;
    int alt = p->alttype;
    int a;
    int i;

    if (alt == 2 && p->hidden == player_sumner_desc) {
        p->save = p->save_backup;
        p->hidden = 0;
        player_get_from_save(p, -1);
        p->hidden = player_sumner_desc;
    }
    a = p->alttype;
    p->save.atts[a].exp = p->exp;
    p->save.atts[a].health = p->health;
    p->save.stuff[alt].gold = p->gold;
    p->save.stuff[alt].potions = p->numpotions;
    p->save.stuff[alt].keys = p->keys;
    p->save.stuff[alt].shards |= p->shards;
    p->save.stuff[alt].runes |= p->runes;
    p->save.last_alttype = p->alttype;
    p->save.last_color = p->plyr_color;
    for (i = 0; i < 16; i++)
        total += ExpToLevel(p->save.atts[i].exp);
    p->save.leveltot = total;
    memcpy(p->save.stuff[alt].powerups, p->powerups, sizeof(p->powerups));
    p->save.stuff[alt].npowerups = p->npowerups;
    p->save.control_scheme = PlayerControl[plyr].scheme;
    p->save.control_rumble = PlayerControl[plyr].rumble;
    p->save.control_autoattack = PlayerControl[plyr].autoattack;
    p->save.control_autoaim = PlayerControl[plyr].autoaim;
    if (p->alttype == 2 && p->hidden == player_sumner_desc)
        player_get_from_save(p, -1);
}

void PlayerSaveState(int plyr, int store)
{
    struct player *p = &players[plyr];

    if (p->alttype == 2 && p->hidden == player_sumner_desc)
        return;
    player_store_in_save(p);
    if (store) {
        if ((lbl_00BD4C00 == 5 || lbl_00BD4C00 == 6) && lbl_00BD4BC0 == 1) {
        } else {
            p->save_backup = p->save;
        }
    }
    p->save.saved = 0;
}

int PlayerWriteSaveFile(int plyr, int slot)
{
    struct player *p = &players[plyr];
    int r;

    p->save_file = slot;
    player_store_in_save(p);
    r = XBOX_SaveGauntletPlayer(&p->save, slot) != 0;
    p->save.saved = 1;
    return r;
}
