/* code\game\player.c, sixteenth part: _do_players (0x6A3F0-0x6B323), a
 * non-matching unit (nonmatching.txt) from matching player-16's draft. It calls six register-argument
 * statics (anybody_playing, all_players_go_to_same_level, do_weakening with
 * pp in esi, do_exit with pp in eax and wave in edi, PlayerProcessSkinFX with
 * pp in esi, WriteName with pp in edx), so they are written here; with
 * `_name` lines in symbols_manual.txt cc.py drops their copies (cl gives all
 * six the original's conventions). PlayerSelecting is here so it inlines.
 *
 * State: fncmp gives 3904 of 3892 bytes; everything matches but the cam_wait
 * loop, where the original keeps the constant 1 in ebx (`mov ebx, 1` before
 * the loop, `cmp [state], ebx`, `mov [has_played], ebx`) and cl materialises
 * it in eax inside the loop (2 bytes longer; the rest realigns at the next
 * padding). Tried a pointer assigned inside that loop (gives a pointer
 * compare instead of the edi count-down). The two `*(volatile int *)` reads
 * stand in for loads the original compiler did not CSE: game_mode at the top
 * of the main loop (ours kept it in edx into the switch) and vb_elapsed in
 * case 0. symbols_manual.txt names the six statics `_anybody_playing` and so
 * on. */
#include <math.h>
#include "shared/gdl_static.h"
#include "game/player.h"
#include "shared/gamedefs.h"
#include "game/glue.h"
#include "game/gamemain.h"
#include "game/atree.h"

extern int active_players;
extern unsigned __int64 AuxLevels;
extern char *level_data;
extern int ExitState;
extern int cam_wait;
extern int help;
extern int help_flag;
extern int messagebox_state;
extern int someone_wants_to_exit;
extern int auto_exit_flag;
extern int PreCamOK;
extern int TowerCounter;
extern int TowerNewPlayer;
extern int SumnerAnimNow;
extern float CrystalActiveTime;
extern float Time;
extern float SPF;
extern float player_light_color[4][4];
extern float player_lightattn;
extern float player_lightrad;
extern float player_lightdy;
extern int lbl_00BB2F60[5];                      /* TextureDeath: skin texture mods by type (enemy.28.c) */
extern int lbl_00BB2F74;                         /* TextureExit, the exit one */
extern int lbl_00136A4C;                         /* welcome message flags */
extern int lbl_00136A60;                         /* grab order counter */
extern int lbl_00136A64;                         /* welcome_timer */
extern int lbl_00136240;
extern int lbl_00134218;
extern int lbl_00BAC468;
extern int lbl_00BCDC00;
extern int lbl_00BD4B20;
extern int lbl_00BD4BC0;
#define lbl_00BD4D40 (Options.showpos)  /* Options.showpos (0xBD4D40) */
#define lbl_00BD4D4C (Options.skip)     /* Options.skip (0xBD4D4C) */
extern int lbl_00BEB5CC;
extern int lbl_00BEBF98;
extern int lbl_00BEBFA4;
extern float lbl_00BEBFB4;
extern int lbl_00BEBFE0;
extern int lbl_00BEC010;
extern int lbl_00BEC01C;
extern int lbl_00BEC024;

extern char lbl_00124C90[];
extern char lbl_00124C9C[];
extern char lbl_00124CA8[];
extern char lbl_00124CB8[];
extern char lbl_00124CC4[];

int FindScrollMessageList(int sidx, char *desc);
void ScrollMessageBox(int pmask, int msg, int idx, int sidx);
void CrystalCamActivate(void);
void DoHelp(void);
void WritePlayerInfo(int plyr);
void TowerCheckMessages(int start);
void DoPlayerAction(struct player *p);
void DoPlayerStart(struct player *p);
float NormalVector2D(float *v);
void xyprintf(int x, int y, const char *fmt, ...);
void get_screen_pos(int num, float *x, float *y, float *point);
void PlayerProcessPowerups(struct player *pp);
void PlayerDoWeapTrail(struct player *pp);
void setup_player_display(int plyr);
void inactivate_player(int pnum);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);
void MBTreeSetAltTex(struct mbnode *node, int texchangeidx, int texaltidx, int subtree);
void MBTreeSetAmbientAdd(struct mbnode *node, int ambientadd, int subtree);
void AudioWaitToExit(int plyr);
unsigned int MBPosLightNew(float *pos, float *color, float radius, float atten);
void PlayerUseLegendItem(int pidx, int wldidx);
void add_target(struct OBJGRP *objgrp);
void del_target(struct OBJGRP *objgrp);
int SumnerActive(void);
void update_player_milestone(struct player *pp);
void print_item_info(float *pos);
void PlayerMotion(struct player *pp);
void AudioSuchBravery(int plyr);
void AudioHeroicEffort(int plyr);
void PlayerProcessFamiliar(struct player *pp);
void PlayerProcessScale(struct player *pp, int powerupsok, int oldspecial);
int PlayerCheckFloor(struct player *p);
void kill_player(int plyr);
int advance_ok(int plyr);
int MBBackgroundLoading(void);
int activate_player(int plyr);
void update_class_spec(int plyr);
void GrabPowerup(struct player *pp, struct item *it);
void AudioExitAnim(int n, float *pos);
void do_got_it(void);
void DoTimestopSound(void);
int player_collis_exit(struct player *p_ptr);
void AudioHeartBeat(int player);
int FireScrollActive(void);
void AudioPlayerExit(float *pos);
void DoWaveEndAudio(void);
int NextWorldLevel(int);
int PrevWorldLevel(int);
void SetSkinFX(struct skinfx *skinfx, int texidx, int nframes, float rate, int repeat);
int ProcessSkinFX(struct skinfx *fx, struct mbnode *mb, void *n);
void YawMat3(float angle, float (*uv)[4]);
void MBWorldToScreen(float *screen, float *world);

static int anybody_playing(void)
{
    int i;
    int s;

    if (!end_of_stage) {
        for (i = 0; i < 4; i++) {
            s = players[i].state;
            if (s == 1 || s == 8)
                return 1;
        }
    }
    return 0;
}

static int all_players_go_to_same_level(void)
{
    struct player *p = players;
    int wave = 0;
    int w;
    int i;

    if (ExitState < 14 && !skip_wave)
        return 0;
    for (i = 0; i < 4; i++, p++) {
        if (p->state == 1)
            return 0;
        if (p->state == 4) {
            w = player_collis_exit(p);
            if (!wave)
                wave = w;
            else if (wave != w)
                return 0;
        }
    }
    return wave;
}

static int do_weakening(struct player *pp, int flag)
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

static void do_exit(struct player *pp, int wave)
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
    if (pp->exit_y < pp->hht + pp->hht + pp->objgrp.worldmat[3][1] + 1.0) {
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

int PlayerSelecting(int plyr)
{
    int s = players[plyr].state;

    return s == 2 || s == 3;
}

GDL_STATIC void PlayerProcessSkinFX(struct player *pp)
{
    float a;
    struct mbnode *node;

    if (pp->ambientadd != 0.0) {
        a = pp->ambientadd;
        pp->ambientadd *= 0.9;
        if (fabs(pp->ambientadd) < 0.05) {
            pp->ambientadd = 0.0f;
            a = 0.0f;
        }
        MBTreeSetAmbientAdd(pp->objgrp.node, (int)(a * 255.0), 1);
    }
    if (pp->skinfx.nframes > 0.0f)
        pp->didskinfx = 1;
    else if (pp->didskinfx)
        pp->didskinfx = 0;
    if (!ProcessSkinFX(&pp->skinfx, pp->objgrp.node, 0)) {
        node = pp->objgrp.node;
        if (node->texchangeidx <= -2) {
            MBTreeSetAltTex(node, -1, 0, 1);
            MBTreeSetAmbientAdd(pp->objgrp.node, 0, 1);
        }
    }
}

GDL_STATIC void WriteName(struct player *pp)
{
    float screen[4];
    char buf[8];
    int i;

    for (i = 0; i < 8; i++) {
        buf[i] = pp->save.name[i];
        if (buf[i] == '_')
            buf[i] = ' ';
    }
    buf[6] = 0;
    MBWorldToScreen(screen, pp->objgrp.attn_pos);
    DrawTextScaled(-(int)screen[0], (int)screen[1], 7, 0xFFFFFF, 0.5f, buf);
}

int do_players(void)
{
    int i;
    int advance_flag;
    float least_health;
    int nextwave;
    int least_healthy;
    float tpos[4];
    float maxspeed;
    float len;
    int state;
    int start;
    int j;
    int k;
    struct item *grabbed;
    int list;
    int mode;
    struct player *pp;

    nextwave = 0;
    least_healthy = -1;
    least_health = 9999.0f;
    advance_flag = active_players != 0;
    if (AuxLevels & 0x10)
        lbl_00136A4C = -1;
    if (game_mode == 0x4010 && lbl_00136A4C >= 0) {
        if (!cam_wait && !start_of_stage) {
            lbl_00136A64 += vb_elapsed;
            if (lbl_00136A64 >= 1) {
                if (lbl_00136240) {
                    if (CurWorld == 13) {
                        if (TowerCounter == 1 && !(lbl_00136A4C & 1)) {
                            list = FindScrollMessageList(0, lbl_00124C90);
                            ScrollMessageBox(-1, list, 0, -1);
                            lbl_00136A4C |= 1;
                        }
                    } else if (CurWorld != 12 && (lbl_00136A4C & 2)) {
                        list = FindScrollMessageList(0, lbl_00124C9C);
                        ScrollMessageBox(-1, list, 0, -1);
                        lbl_00136A4C &= ~2;
                    }
                } else {
                    if (CurWorld == 13) {
                        if (TowerNewPlayer) {
                            list = FindScrollMessageList(0, lbl_00124CA8);
                            ScrollMessageBox(-1, list, -1, -1);
                            lbl_00BAC468 = 6;
                            SumnerAnimNow = 1;
                            CrystalActiveTime = Time;
                            CrystalCamActivate();
                        }
                        if (LastFinishedWorld == 6 && LastFinishedLevel == 1) {
                            list = FindScrollMessageList(0, lbl_00124CB8);
                            ScrollMessageBox(-1, list, -1, -1);
                        }
                    }
                    lbl_00136A4C = -1;
                }
            }
        } else {
            lbl_00136A64 = 0;
        }
    }

    if (game_mode != 0x4012 && game_mode != 0x400D && game_mode != 0x400F &&
        game_mode != 0x4016) {
        DoHelp();
        for (i = 0, pp = players; i < 4; i++, pp++) {
            if (pp->state && !PlayerSelecting(i)) {
                GetObjWorldMat(&pp->objgrp, pp->coll_offset,
                               pp->attn_offset);
                if (pp->atree.root && pp->atree.root->node) {
                    WorldVector(pp->atree.root->node->mat[3], pp->rootpos,
                                pp->objgrp.worldmat);
                    pp->rootpos[0] += pp->objgrp.worldmat[3][0];
                    pp->rootpos[1] = pp->objgrp.worldmat[3][1];
                    pp->rootpos[2] += pp->objgrp.worldmat[3][2];
                }
            }
        }
        if (paused | help) {
            WritePlayerInfo(-1);
            return 0;
        }
        if (lbl_00134218 == 1) {
            WritePlayerInfo(-1);
            for (i = 0; i < 4; i++)
                players[i].atree.animinfo.starttime += SPF;
            return 0;
        }
        if (game_mode == 0x4010)
            TowerCheckMessages(0);
        if (cam_wait) {
            if (start_of_stage) {
                for (i = 0, pp = players; i < 4; i++, pp++) {
                    if (pp->come_to_see)
                        pp->come_to_see--;
                    if (pp->state == 1 && pp->atree.root) {
                        if (game_mode == 0x4010)
                            pp->has_played = 1;
                        DoPlayerAction(pp);
                    }
                    pp->daction = 0;
                    if (!(pp->anim_flag & 0x20))
                        UpdateObjWorldMat(&pp->objgrp);
                }
            }
            WritePlayerInfo(-1);
            if (!skip_wave && !lbl_00BCDC00)
                advance_flag = 0;
        }
        if (!start_of_stage || skip_wave || lbl_00BCDC00) {
            someone_wants_to_exit = 0;
            for (i = 0, pp = players; i < 4; i++, pp++) {
                maxspeed = pp->atts.speed * 0.5;
                len = NormalVector2D(pp->push_next);
                if (len > maxspeed)
                    len = maxspeed;
                pp->pushed[0] = len * pp->push_next[0];
                pp->pushed[1] = len * pp->push_next[1];
                pp->pushed[2] = len * pp->push_next[2];
                len *= 0.667;
                if (len < 0.01)
                    len = 0.0f;
                pp->push_next[0] *= len;
                pp->push_next[1] *= len;
                pp->push_next[2] *= len;
                if (pp->anim_flag & 4)
                    pp->anim_flag = (pp->anim_flag & ~4) | 8;
                else
                    pp->anim_flag &= ~8;
                if (pp->state == 1 && pp->health < least_health) {
                    least_healthy = i;
                    least_health = pp->health;
                }
                if ((pp->state == 4 && !(char)PlayerControl[i].levels) ||
                    skip_wave >= 3)
                    someone_wants_to_exit = 1;
            }
            lbl_00BEC01C = 0;
            PreCamOK = 1;
            lbl_00BEB5CC = 0;
            nextwave = all_players_go_to_same_level();
            if (!(AuxLevels & 4))
                xyprintf(2, 2, lbl_00124CC4, lbl_00BEBFA4, lbl_00BEC010, lbl_00BEBFE0,
                         lbl_00BEBFB4);
        }
    }

    for (i = 0, pp = players; i < 4; i++, pp++) {
        get_screen_pos(0, &pp->scrnHX, &pp->scrnHY,
                       pp->objgrp.attn_pos);
        if (pp->scrnHX < -2000.0)
            pp->scrnHX = -2000.0f;
        else if (pp->scrnHX > 2000.0)
            pp->scrnHX = 2000.0f;
        if (pp->scrnHY < -2000.0)
            pp->scrnHY = -2000.0f;
        else if (pp->scrnHY > 2000.0)
            pp->scrnHY = 2000.0f;
    }

    for (i = 0, pp = players; i < 4; i++, pp++) {
        mode = *(volatile int *)&game_mode;
        if (mode == 0x400B || mode == 0x400F)
            continue;
        if (!PlayerSelecting(i)) {
            mode = *(volatile int *)&game_mode;
            if (mode == 0x4012 || mode == 0x400D || mode == 0x4016)
                continue;
            if (start_of_stage && !skip_wave && !lbl_00BCDC00) {
                if (pp->state != 1)
                    continue;
                PlayerProcessPowerups(pp);
                DoPlayerStart(pp);
                PlayerProcessSkinFX(pp);
                PlayerDoWeapTrail(pp);
                if (!(pp->anim_flag & 0x20))
                    UpdateObjWorldMat(&pp->objgrp);
                pp->shadow->mat[3][0] = pp->objgrp.worldmat[3][0];
                pp->shadow->mat[3][1] = pp->objgrp.worldmat[3][1];
                pp->shadow->mat[3][2] = pp->objgrp.worldmat[3][2];
                continue;
            }
        }
        if (pp->come_to_see)
            pp->come_to_see--;
        if (pp->timer.pain > 0)
            pp->timer.pain -= vb_elapsed;
        if (pp->timer.move > 0)
            pp->timer.move -= vb_elapsed;
        if (pp->timer.reflect > 0)
            pp->timer.reflect -= vb_elapsed;
        if (pp->timer.block > 0)
            pp->timer.block -= vb_elapsed;
        if (pp->pmotion == 1) {
            if (!pp->timer.idle2)
                pp->timer.idle1 += vb_elapsed;
            else
                pp->timer.idle2 += vb_elapsed;
        } else {
            pp->timer.idle1 = 0;
            pp->timer.idle2 = 0;
        }
        state = pp->state;
        switch (state) {
        case 0:
            if (pp->timer.stats > 0) {
                pp->timer.stats -= *(volatile int *)&vb_elapsed;
                if (pp->timer.stats <= 0)
                    setup_player_display(i);
            }
            break;
        case 11:
            if (game_mode == 0x4010 && pp->mstate == 1) {
                if (PlayerControl[i].edges & 0x8000000)
                    inactivate_player(i);
                if (PlayerControl[i].edges & 0x2000000)
                    pp->mstate = 0;
            }
            break;
        case 4:
            if (!auto_exit_flag)
                advance_flag = 0;
            if (pp->pstate != 4) {
                MBTreeClearFlags(pp->objgrp.node, 2, 0);
                if (pp->shadow)
                    MBTreeSetFlags(pp->shadow, 2, 0);
            }
            if ((nextwave || end_of_stage) && !anybody_playing()) {
                PlayerProcessSkinFX(pp);
                PlayerDoWeapTrail(pp);
                do_exit(pp, nextwave);
                break;
            }
            if (pp->touching_exit >= 600) {
                pp->touching_exit -= 540;
                AudioWaitToExit(i);
            }
            /* fall through */
        case 1:
            if (game_mode == 0x4010) {
                pp->has_played = 1;
                pp->save.stats[pp->alttype].total_playtime +=
                    (float)(unsigned int)vb_elapsed;
                if (*level_data & 8) {
                    tpos[0] = pp->objgrp.attn_pos[0];
                    tpos[1] = pp->objgrp.attn_pos[1];
                    tpos[2] = pp->objgrp.attn_pos[2];
                    tpos[1] += player_lightdy;
                    MBPosLightNew(tpos, player_light_color[pp->plyr_color],
                                  player_lightrad, player_lightattn);
                }
            }
            if (lbl_00BD4B20 == 2 || lbl_00BD4B20 == 3) {
                if (pp->quest_item) {
                    if (pp->quest_item == 1) {
                        pp->quest_item = 2;
                        PlayerUseLegendItem(i, CurWorld);
                    }
                    pp->ambientadd = 2.0f;
                } else {
                    pp->ambientadd = 0.8f;
                }
            }
            add_target(&pp->objgrp);
            if (!(CurWorld == 13 && SumnerActive()) && !lbl_00134218 && !messagebox_state &&
                !help_flag && pp->timer.name > 0 && !(paused | help)) {
                pp->timer.name -= vb_elapsed;
                if (pp->timer.name <= 0)
                    pp->timer.name = 0;
                WriteName(pp);
            }
            if (pp->pstate != 1) {
                MBTreeClearFlags(pp->objgrp.node, 2, 0);
                if (pp->shadow) {
                    if (CurWorld == 12 && lbl_00BD4BC0 == 8)
                        MBTreeSetFlags(pp->shadow, 2, 1);
                    else
                        MBTreeSetFlags(pp->shadow, 2, 0);
                }
            }
            update_player_milestone(pp);
            PlayerProcessPowerups(pp);
            if ((AuxLevels & 0x10) && lbl_00BD4D40 && i == 0 && BossType < 0)
                print_item_info(pp->objgrp.worldmat[3]);
            PlayerMotion(pp);
            if (pp->close_kill_time > 0.0) {
                if (Time > pp->close_kill_time + 2.0) {
                    if (pp->close_kill_count >= 45)
                        AudioSuchBravery(i);
                    else if (pp->close_kill_count >= 30)
                        AudioHeroicEffort(i);
                    pp->close_kill_time = 0.0f;
                    pp->close_kill_count = 0;
                }
            }
            PlayerProcessSkinFX(pp);
            PlayerDoWeapTrail(pp);
            do_weakening(pp, i == least_healthy);
            if (!auto_exit_flag)
                advance_flag = 0;
            break;
        case 5:
            if (game_mode != 0x4013 && game_mode != 0x4017) {
                if (pp->objgrp.node)
                    MBTreeSetFlags(pp->objgrp.node, 2, 0);
                if (end_of_stage < 2 && !skip_wave && !lbl_00BCDC00)
                    advance_flag = 0;
            } else {
                if (pp->objgrp.node) {
                    MBTreeClearFlags(pp->objgrp.node, 2, 0);
                    DoPlayerAction(pp);
                    pp->shadow->mat[3][0] = pp->objgrp.worldmat[3][0];
                    pp->shadow->mat[3][1] = pp->objgrp.worldmat[3][1];
                    pp->shadow->mat[3][2] = pp->objgrp.worldmat[3][2];
                    PlayerProcessFamiliar(pp);
                    PlayerProcessScale(pp, 0, 0);
                }
                advance_flag = 0;
            }
            break;
        case 8:
            PlayerProcessPowerups(pp);
            PlayerCheckFloor(pp);
            if (pp->just_killed > 0) {
                pp->daction = 126;
                if (pp->action == 126)
                    pp->just_killed--;
            }
            DoPlayerAction(pp);
            if (pp->just_killed <= 0 && pp->action == 126)
                pp->daction = 0;
            pp->shadow->mat[3][0] = pp->rootpos[0];
            pp->shadow->mat[3][1] = pp->rootpos[1];
            pp->shadow->mat[3][2] = pp->rootpos[2];
            pp->shadow->mat[3][1] = pp->objgrp.worldmat[3][1];
            PlayerProcessSkinFX(pp);
            PlayerDoWeapTrail(pp);
            if (pp->just_killed <= 0 && pp->action != 126)
                kill_player(i);
            advance_flag = 0;
            break;
        case 2:
            PlayerCheckFloor(pp);
            if (!advance_ok(i))
                advance_flag = 0;
            break;
        case 3:
            PlayerCheckFloor(pp);
            if (!MBBackgroundLoading() && game_mode != 0x4013 && game_mode != 0x4017)
                activate_player(i);
            else if (!lbl_00BD4D4C || (game_mode != 0x400B && game_mode != 0x400D &&
                                       game_mode != 0x400F && game_mode != 0x4016)) {
                update_class_spec(i);
                WritePlayerInfo(i);
            }
            if (!advance_ok(i))
                advance_flag = 0;
            break;
        }
        pp->pstate = state;
    }

    if (game_mode != 0x400B && game_mode != 0x400D && game_mode != 0x4012 &&
        game_mode != 0x400F && game_mode != 0x4016) {
        for (i = 0, pp = players; i < 4; i++, pp++) {
            if (pp->state && (pp->anim_flag & 1) &&
                !(pp->anim_flag & 0x20))
                UpdateObjWorldMat(&pp->objgrp);
        }
    }

    start = lbl_00136A60++ % 4;
    for (j = 0; j < 4; j++) {
        k = (j + start) % 4;
        pp = &players[k];
        grabbed = pp->grabbed;
        if (grabbed) {
            if (pp->state == 1 && game_mode == 0x4010) {
                GrabPowerup(pp, grabbed);
                for (i = 0; i < 4; i++) {
                    if (i != k && players[i].grabbed == pp->grabbed)
                        players[i].grabbed = 0;
                }
            }
            pp->grabbed = 0;
        }
    }

    for (i = 0, pp = players; i < 4; i++, pp++) {
        if ((pp->state == 1 || pp->state == 4) && pp->touching_exit)
            break;
    }
    if (i < 4 && game_mode != 0x4012)
        AudioExitAnim(0, players[i].objgrp.attn_pos);
    else
        AudioExitAnim(2, 0);

    if (game_mode != 0x400D && game_mode != 0x4012 && game_mode != 0x4016 &&
        !start_of_stage) {
        if (!lbl_00BEC01C && lbl_00BEC024 <= 0)
            lbl_00BEBF98 = 0;
        WritePlayerInfo(-1);
        do_got_it();
        DoTimestopSound();
    }
    return advance_flag;
}

