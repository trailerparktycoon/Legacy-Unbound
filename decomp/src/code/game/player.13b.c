/* code\game\player.c, thirteenth part, second unit: 0x68B60-0x68D7F
 * (_player_get_from_save). */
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

void player_get_from_save(struct player *p, int alt)
{
    int plyr = p->index;
    int i;

    if (p->alttype == 2 && p->hidden == player_sumner_desc) {
        p->save_backup = p->save;
        p->plyr_color = 0;
        p->atts.base_fight = 999.0f;
        p->atts.base_armor = 999.0f;
        p->atts.base_magic = 999.0f;
        p->atts.base_speed = 999.0f;
        check_player_atts(p);
        p->numpotions = 9;
        p->keys = 9;
        p->lv = 99;
        p->exp = 0x54218;
        p->health = 9999.0f;
        p->gold = 5000;
        p->shards = 0x7fe;
        p->runes = 0x1fff;
        memset(p->powerups, 0, sizeof(p->powerups));
        p->npowerups = 0;
        p->atts.special = 0;
        return;
    }

    if (alt < 0)
        alt = p->save.last_alttype;
    p->alttype = alt;
    p->plyr_color = p->save.last_color;
    check_player_atts(p);
    p->lv = ExpToLevel(p->exp = p->save.atts[alt].exp);
    p->health = p->save.atts[alt].health;
    p->gold = p->save.stuff[alt].gold;
    p->numpotions = p->save.stuff[alt].potions;
    p->keys = p->save.stuff[alt].keys;
    p->shards = p->save.stuff[alt].shards;
    p->runes = p->save.stuff[alt].runes;
    if (p->save.atts[alt].health == 0.0f)
        clear_player(p->index, 0);
    p->alttype = alt;
    p->type = alt;
    if (alt >= 8)
        p->type = alt - 8;
    PlayerUpdateAtts(p, alt, 0);
    memcpy(p->powerups, p->save.stuff[alt].powerups, sizeof(p->powerups));
    p->npowerups = p->save.stuff[alt].npowerups;
    p->atts.damagetype = 0;
    p->atts.armortype = 0;
    p->atts.special = 0;
    PlayerControl[plyr].scheme = p->save.control_scheme;
    PlayerControl[plyr].rumble = p->save.control_rumble;
    PlayerControl[plyr].autoattack = p->save.control_autoattack;
    PlayerControl[plyr].autoaim = p->save.control_autoaim;
}
