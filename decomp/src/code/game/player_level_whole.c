/* code\game\player.c: whole-file source for player.31d.c (SetPlayerLevel,
 * 0x67D80) and player.35.c (load_player_geo, 0x69C00). SetPlayerLevel is a
 * register-argument static (level in eax, player in ecx), which cl gives that
 * convention only when its caller is in the same file; cc.py drops what lies
 * outside each unit, and statics.txt exports SetPlayerLevel from
 * player.31d.c. Other compilers keep it global (GDL_STATIC). */
#include "game/player.h"
#include "shared/gdl_static.h"
#include "shared/gamedefs.h"
#include "game/glue.h"
#include "shared/gauntworld.h"
#include "shared/world.h"
#include "mb/ml_fmath.h"

struct plyr_data {
    char pad00[0x48];
    float height;                                /* 0x48 */
    float radius;                                /* 0x4C */
    float attn_y;                                /* 0x50 */
    float coll_y;                                /* 0x54 */
};

extern struct plyr_data *lbl_00BB4EE0[4];
extern int lbl_00136240;
extern int lbl_00136A4C;                         /* welcome message flags */
extern int lbl_00BD4C00;                         /* CurWorld */
#define lbl_00BD4D4C (Options.skip)     /* Options.skip (0xBD4D4C) */
extern unsigned char heart_rate;

void load_player(int plyr, struct player *pp);
void setup_player_display(int plyr);
void get_player_pos(int num, int start_mode);
void CopyMat3(float (*src)[4], float (*dst)[4]);
void PlayerUpdateAtts(struct player *pp, int alttype, struct P_SAVE_ATTS *sa);
void set_player_default_atts(struct player *pp);

#define EXP_FOR_LEVEL(l) \
    ((l) <= 60 ? ((l) * 30 + 1000) * ((l) - 1) : (l) * 0x11f8 - 0x1b0d0)

GDL_STATIC void SetPlayerLevel(int plyr, int lv)
{
    struct player *pp = &players[plyr];

    pp->exp = EXP_FOR_LEVEL(lv);
    pp->lv = lv;
    set_player_default_atts(pp);
    PlayerUpdateAtts(pp, pp->alttype, 0);
    pp->health = (lv - 1) * 100.0 + 500.0;
}

void load_player_geo(int plyr)
{
    struct player *p = &players[plyr];
    struct plyr_data *d;
    float mat[4][4];
    int i;
    int jk;

    if (lbl_00136240 && lbl_00BD4C00 != 13) {
        if (p->lv != level_data->plevel)
            lbl_00136A4C |= 2;
        SetPlayerLevel(plyr, (int)level_data->plevel);
    }
    p->objgrp.node = 0;
    p->objgrp.flags = 0;
    load_player(plyr, p);
    p->weap_trail_max = 0;
    p->weap_trail_flag = 0;
    for (i = 0; i < 8; i++)
        p->weap_trail_node[i] = 0;
    d = lbl_00BB4EE0[plyr];
    p->action = 0;
    p->daction = 0;
    p->pmotion = 0;
    p->powsub = 0;
    p->partner = 0;
    p->dpartner = 0;
    p->attn_offset[0] = 0;
    p->attn_offset[1] = d->attn_y;
    p->attn_offset[2] = 0;
    p->coll_offset[0] = 0;
    p->coll_offset[1] = d->coll_y;
    p->coll_offset[2] = 0;
    p->pushed[0] = 0;
    p->pushed[1] = 0;
    p->pushed[2] = 0;
    p->knockback[0] = 0;
    p->knockback[1] = 0;
    p->knockback[2] = 0;
    p->ddpos[0] = 0;
    p->ddpos[1] = 0;
    p->ddpos[2] = 0;
    p->stuntime = 0;
    p->movetime = 0;
    p->damage = 0;
    p->damagetype = 0;
    p->pdamagetype = 0;
    p->damagedir[0] = 0;
    p->damagedir[1] = 0;
    p->damagedir[2] = 0;
    p->fxhittime = 0;
    p->wobjhittime = 0;
    p->scrnHX = 256.0f;
    p->scrnHY = 192.0f;
    p->skinfx.nframes = 0;
    p->didskinfx = 0;
    p->rad = d->radius;
    p->hht = d->height * 0.5;
    p->timer.pain = 0;
    p->timer.move = 0;
    p->timer.reflect = 0;
    p->timer.block = 0;
    p->timer.name = 0xf0;
    p->timer.idle1 = 0;
    p->timer.idle2 = 0;
    p->attack_btn_held = 0;
    p->attack_btn_hit = 0;
    p->attack_flag = 0;
    p->attack_start_time = 0;
    p->attack_dang = 0;
    p->attack_count = 0;
    p->attack_target = 0;
    p->bossdamage = 0;
    p->kill_enemies_only = 0;
    p->speed_mul = 1.0f;
    p->turn_mul = 1.0f;
    p->joy_mul = 1.0f;
    p->kb_mul = 1.0f;
    p->start_magic = 0x10;
    p->magic_hold_frames = 0;
    p->is_it = 0;
    p->specialaction = 0;
    jk = p->just_killed;
    p->heartbeat_max = heart_rate;
    p->come_to_see = jk;
    p->touching_exit = 0;
    p->heartbeat = 0;
    p->need_food = 0;
    p->colitem = 0;
    p->num_approaching = 0;
    p->dist_offset = 0;
    p->shop_y = 0;
    p->trans_away = 0;
    p->trans_count = 0;
    p->grabbed = 0;
    p->prev_frame = 0;
    p->limscr_res = 0;
    p->halo_flag = 0;
    p->hourglass_flag = 0;
    p->step_flag = 0;
    p->anim_flag = 0;
    p->mikey_dropped_flag = 0;
    p->hand_of_death_flag = 0;
    p->health_vamp_flag = 0;
    p->total_damage = 0;
    p->show_crystal_time = -1.0f;
    p->numcoins = 0;
    for (i = 0; i < 5; i++)
        p->milestone[i] = -1;
    p->atts.damagetype = 0;
    p->atts.armortype = 0;
    p->atts.special = 0;
    p->atts.powerused = 0;
    p->atts.oldpowerused = 0;
    for (i = 0; i < 32; i++) {
        if (p->powerups[i].type == 9 && (p->powerups[i].specialflags & 8))
            p->powerups[i].timeleft = 0;
    }
    p->floor_wobj = 0;
    if (!(lbl_00BD4D4C & 1) || game_mode != 0x400B)
        setup_player_display(plyr);
    if (WorldHeader) {
        get_player_pos(plyr, 1);
        CreateYPRMatrix(mat, p->pyr);
        CopyMat3(mat, p->objgrp.worldmat);
        p->faceang = p->pyr[1];
        p->floory = p->objgrp.worldmat[3][1];
        p->prevpos[0] = p->objgrp.worldmat[3][0];
        p->prevpos[1] = p->objgrp.worldmat[3][1];
        p->prevpos[2] = p->objgrp.worldmat[3][2];
        if (!(p->anim_flag & 0x20)) {
            UpdateObjWorldMat(&p->objgrp);
            UpdateObjOffsets(&p->objgrp, p->coll_offset, p->attn_offset);
        }
        p->shadow->mat[3][0] = p->objgrp.node->mat[3][0];
        p->shadow->mat[3][1] = p->objgrp.node->mat[3][1];
        p->shadow->mat[3][2] = p->objgrp.node->mat[3][2];
    }
}
