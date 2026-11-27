/* code\game\player.c, 0x66030-0x66190: check_player_atts. Non-matching
 * unit (nonmatching.txt), the draft parked in player.8.c: its last fmul keeps
 * the cached magic ratio on the x87 stack (fmul st(1) and a trailing fstp)
 * where the original pops it (fmulp). */
#include "game/player.h"
#include "game/atree.h"

extern char *player_sumner_desc;
extern float fight_range[2];
extern float armor_range[2];
extern float magic_range[2];
extern float speed_range[2];
extern float missiledmg_range[2];
extern float lbl_00123EEC[2];          /* missile speed range, after missiledmg_range */
void LoadPlyrData(int index, int alttype, int doresolve);
void PlayerUpdateAtts(struct player *pp, int alttype, struct P_SAVE_ATTS *sa);


void check_player_atts(struct player *pp)
{
    double f;
    double m;

    LoadPlyrData(pp->index, pp->alttype, 0);
    if (pp->alttype != 2 || pp->hidden != player_sumner_desc)
        PlayerUpdateAtts(pp, pp->alttype, 0);
    f = pp->atts.base_fight * 0.001;
    pp->atts.fight = (fight_range[1] - fight_range[0]) * f + fight_range[0];
    pp->atts.armor = (armor_range[1] - armor_range[0]) * (pp->atts.base_armor * 0.001)
                     + armor_range[0];
    m = pp->atts.base_magic * 0.001;
    pp->atts.magic = (magic_range[1] - magic_range[0]) * m + magic_range[0];
    pp->atts.speed = (speed_range[1] - speed_range[0]) * (pp->atts.base_speed * 0.001)
                     + speed_range[0];
    if (pp->type == 2 || pp->type == 6) {
        pp->atts.missiledmg = (missiledmg_range[1] - missiledmg_range[0]) * m
                              + missiledmg_range[0];
        pp->atts.missilespd = (lbl_00123EEC[1] - lbl_00123EEC[0]) * m + lbl_00123EEC[0];
    } else {
        pp->atts.missiledmg = (missiledmg_range[1] - missiledmg_range[0]) * f
                              + missiledmg_range[0];
        pp->atts.missilespd = (lbl_00123EEC[1] - lbl_00123EEC[0]) * f + lbl_00123EEC[0];
    }
}
