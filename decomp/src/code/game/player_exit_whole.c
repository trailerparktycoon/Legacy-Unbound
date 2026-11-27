/* code\game\player.c: whole-file source for the statics anybody_playing,
 * all_players_go_to_same_level, do_weakening (pp in esi) and do_exit (pp in
 * eax, wave in edi), 0x67130-0x67510. player.29.c, player.29b.c and
 * player.29c.c include it and cc.py drops what lies outside the unit. cl
 * gives the register arguments only to statics whose callers share the
 * translation unit, so a stand-in caller at the end calls them. statics.txt
 * exports them for the asm (do_players). player.16.c keeps its own static
 * drafts of the four for do_players. */
#include "shared/gdl_static.h"
#include "game/player.h"
#include "shared/gamedefs.h"
#include "game/glue.h"
#include "game/gamemain.h"

extern unsigned __int64 AuxLevels;
extern int ExitState;
extern float SPF;
extern int lbl_00BB2F74;                         /* TextureExit, the exit one */

int player_collis_exit(struct player *p_ptr);
void AudioHeartBeat(int player);
int FireScrollActive(void);
void AudioPlayerExit(float *pos);
void DoWaveEndAudio(void);
int NextWorldLevel(int);
int PrevWorldLevel(int);
void SetSkinFX(struct skinfx *skinfx, int texidx, int nframes, float rate, int repeat);
void YawMat3(float angle, float (*uv)[4]);
void del_target(struct OBJGRP *objgrp);

GDL_STATIC int anybody_playing(void)
{
    struct player *p;
    int i;

    if (!end_of_stage) {
        for (i = 0, p = players; i < 4; i++, p++) {
            if (p->state == 1 || p->state == 8)
                return 1;
        }
    }
    return 0;
}

GDL_STATIC int all_players_go_to_same_level(void)
{
    struct player *p = players;
    int wave = 0;
    int w;
    int i;
    int s;

    if (ExitState < 14 && !skip_wave)
        return 0;
    for (i = 0; i < 4; i++, p++) {
        s = p->state;
        if (s == 1)
            return 0;
        if (s == 4) {
            w = player_collis_exit(p);
            if (!wave)
                wave = w;
            else if (wave != w)
                return 0;
        }
    }
    return wave;
}

GDL_STATIC int do_weakening(struct player *pp, int flag)
{
    int plyr = pp->index;

    if (pp->heartbeat_max && pp->state == 1 && !(AuxLevels & 4) && CurWorld != 12) {
        pp->heartbeat += vb_elapsed;
        if (pp->heartbeat >= pp->heartbeat_max)
            pp->heartbeat -= pp->heartbeat_max;
    }
    if (pp->health < 1.0)
        return -1;
    if (flag && pp->health <= 200.0f) {
        pp->timer.heartbeat -= vb_elapsed;
        if (pp->timer.heartbeat <= 0) {
            if (CurWorld != 13 && !(pp->atts.armortype & 0x110000))
                AudioHeartBeat(plyr);
            if (pp->health >= 100.0f)
                pp->timer.heartbeat = 120;
            else if (pp->health >= 25.0f)
                pp->timer.heartbeat = 60;
            else
                pp->timer.heartbeat = 30;
        }
    }
    return 0;
}

GDL_STATIC void do_exit(struct player *pp, int wave)
{
    float trans[3];
    float t;

    if (FireScrollActive())
        return;
    if (!pp->timer.exit && wave) {
        pp->timer.exit = skip_wave ? 0 : 50;
        if (!end_of_stage) {
            AudioPlayerExit(pp->objgrp.worldmat[3]);
            DoWaveEndAudio();
            end_of_stage = 1;
        }
        pp->exit_y = pp->floory;
        if (skip_wave >= 0x10000)
            pp->next_level = skip_wave - 0x10000;
        else if (skip_wave >= 13)
            pp->next_level = recorded_wave;
        else if (skip_wave >= 12)
            pp->next_level = TowerWave;
        else if (skip_wave >= 3)
            pp->next_level = ((skip_wave - 3) & 0xFF) | 0xC00;
        else if (skip_wave == 2 && wave < 0)
            pp->next_level = game_wave;
        else if (skip_wave == 1 && wave < 0)
            pp->next_level = NextWorldLevel(skip_wave);
        else if (skip_wave == -1 && wave < 0)
            pp->next_level = PrevWorldLevel(1);
        else
            pp->next_level = wave;
        SetSkinFX(&pp->skinfx, lbl_00BB2F74, 10, 0.4f, 1);
    }
    pp->timer.exit -= vb_elapsed;
    if (pp->timer.exit <= 0) {
        pp->timer.exit = 0;
        if (pp->state != 5) {
            pp->state = 5;
            del_target(&pp->objgrp);
        }
        return;
    }
    if (pp->hht + pp->hht + pp->objgrp.worldmat[3][1] + 1.0 > pp->exit_y) {
        t = (float)(unsigned int)vb_elapsed;
        trans[0] = t * 0.0f;
        trans[1] = t * -0.12f;
        trans[2] = t * 0.0f;
        pp->objgrp.worldmat[3][0] += trans[0];
        pp->objgrp.worldmat[3][1] += trans[1];
        pp->objgrp.worldmat[3][2] += trans[2];
        YawMat3(SPF * 9.424777962, pp->objgrp.worldmat);
        pp->anim_flag |= 1;
    }
}

/* Stand-in caller, so cl keeps the statics; cc.py drops it (the real
 * PlayerSelecting is player.10b.c's). */
#ifdef _MSC_VER
int PlayerSelecting(int nextwave)
{
    if (!anybody_playing())
        do_exit(&players[0], nextwave);
    return do_weakening(&players[1], nextwave) + all_players_go_to_same_level();
}
#endif
