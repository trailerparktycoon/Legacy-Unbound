/* code\game\auxscreen.c, a run: hide_rune_stones, StartGoodWizard
 * (0x1BDD0-0x1BEA0). calc_wizard_pos and calc_good_wiz_attn before them and
 * DoGoodWizard after are parked (docs/matching.md); their drafts are under
 * #if 0. The two calc statics take register arguments, so they can only land
 * with DoGoodWizard. hide_rune_stones is a file static, global here (with a
 * symbols_manual.txt entry) because the asm DoGoodWizard calls it. */
#include "shared/gdl_static.h"
#include <math.h>
#include "shared/player.h"
#include "shared/objgrp.h"
#include "game/atree.h"

struct atreelist;
struct atreeheader;

struct atreeheader *AtreeMatch(struct atreelist *list, char *desc, int warn);
struct anode *AtreeInit(struct atreeheader *atreeheader, struct atree *atree,
                        char *prefix, unsigned int flags);
int AnimateATree(struct atree *atree, int nextseq, int interrupt);
struct mbnode *MBNewNode(struct mbnode *parent, float (*mat)[4], int type);
void MBNodeSetParent(struct mbnode *node, struct mbnode *newparent);
void MBTreeSetAlpha(struct mbnode *node, int alpha, int subtree);
void CopyMat4(float (*a)[4], float (*b)[4]);
void CreatePYRMatrix(float (*mat)[4], const float *pyr);
void UpdateObjWorldMat(struct OBJGRP *obj);
void add_target(struct OBJGRP *objgrp);
int GetBossBeatFlag(int scene);
int GetBossRunes(int scene);
int IsGoldActive(void);
void AudioGoodWizard(int boss, int arg);
int AudioStillPlaying(int a);
int CaptionText(int sidx, int msg, int msgidx, int iframe, int y);
void SetSkinFX(struct skinfx *skinfx, int texidx, int nframes, float rate, int repeat);

extern float Time;
extern float SPF;
extern int vb_elapsed;
extern int auto_exit_timer;
extern int optmenu_disable;
extern float BossStartPos[3];
extern float unitmat[4][4];

/* Communal globals without names in symbols.txt. */
extern int lbl_00BD4C00;
extern int lbl_00BED088;
extern int lbl_00BED368;
extern struct atreelist *lbl_00BD487C;
extern struct OBJGRP lbl_00BED2A0;
extern struct atree lbl_00BED320;
extern struct mbnode *lbl_00BAE764;
extern int lbl_00BB2F60[5];    /* TextureDeath: skin texture mods by type (enemy.28.c) */
extern int lbl_00BB2F74;       /* TextureExit (its own int, after TextureDeath) */
#define CurWorld lbl_00BD4C00
#define BossType lbl_00BED088
#define GoodWizard lbl_00BED368
#define ItemModels lbl_00BD487C
#define good_wiz_objgrp lbl_00BED2A0
#define good_wiz_atree lbl_00BED320
#define SfxParentNode lbl_00BAE764  /* by its place among the PDB's globals */
#define TextureExit lbl_00BB2F74    /* likewise */

/* The file's .data: EXIT_SKIN_TIME, WizDelayGoldLeft, WizDelayNoGold and
 * the wizard's model name. */
extern int lbl_00118B4C;
extern int lbl_00118BCC;
extern int lbl_00118BD0;
extern char lbl_00118BD4[]; /* the wizard's model */
#define EXIT_SKIN_TIME lbl_00118B4C
#define WizDelayGoldLeft lbl_00118BCC
#define WizDelayNoGold lbl_00118BD0

/* The file's .bss (src/bss/code/game/auxscreen.c). */
extern int good_wiz_speech_idx;
extern float good_wiz_yaw;
extern int good_wiz_speech_frame;
extern int good_wiz_plyr_attn;
extern int good_wiz_speech_pause;
extern int good_wiz_alpha;
extern struct atree rune_stone_atree;
extern int all_rune_stones;
extern float good_wiz_timer;

#define PLAYER_POS(p) ((p)->objgrp.worldmat[3])
#define PSTUFF(p) (&(p)->save.stuff[(p)->alttype])

/* The good wizard: auxscreen_3b.c and auxscreen_4b.c include this file for
 * calc_wizard_pos, calc_good_wiz_attn and DoGoodWizard (cc.py drops what lies
 * outside each unit's range). */
GDL_STATIC void calc_wizard_pos(float *pos)
{
    float n = 1.0f;
    int i;

    pos[0] = BossStartPos[0];
    pos[1] = BossStartPos[1];
    pos[2] = BossStartPos[2];
    for (i = 0; i < 4; i++) {
        if (players[i].state == 1 || players[i].state == 8) {
            pos[0] += PLAYER_POS(&players[i])[0];
            pos[1] += PLAYER_POS(&players[i])[1];
            pos[2] += PLAYER_POS(&players[i])[2];
            if (n == 1.0)
                pos[1] = PLAYER_POS(&players[i])[1] * 2.0f;
            n += 1.0;
        }
    }
    n = 1.0f / n;
    pos[0] *= n;
    pos[1] *= n;
    pos[2] *= n;
}

GDL_STATIC void calc_good_wiz_attn(int init, int newattn)
{
    float maxdyaw;
    float pyr[3];
    float dyaw;
    int i;
    int n;

    if (newattn || good_wiz_plyr_attn < 0 || players[good_wiz_plyr_attn].state != 1) {
        i = good_wiz_plyr_attn;
        for (n = 0; n < 4; n++) {
            if (++i >= 4)
                i = 0;
            if (players[i].state == 1)
                break;
        }
        good_wiz_plyr_attn = i;
        if (n == 4)
            return;
    }
    i = good_wiz_plyr_attn;
    dyaw = atan2(PLAYER_POS(&players[i])[0] - good_wiz_objgrp.worldmat[3][0],
                 PLAYER_POS(&players[i])[2] - good_wiz_objgrp.worldmat[3][2]) - good_wiz_yaw;
    if (!init) {
        maxdyaw = SPF * 1.570796327;
        if (dyaw > maxdyaw)
            dyaw = maxdyaw;
        if (dyaw < -maxdyaw)
            dyaw = -maxdyaw;
    }
    good_wiz_yaw += dyaw;
    pyr[0] = 0;
    pyr[1] = good_wiz_yaw;
    pyr[2] = 0;
    CreatePYRMatrix(good_wiz_objgrp.worldmat, pyr);
    UpdateObjWorldMat(&good_wiz_objgrp);
}


int hide_rune_stones(struct atree *atree)
{
    int all = 1;
    unsigned int runes = 0;
    int i;
    int j;

    for (i = 0; i < 4; i++) {
        if (players[i].state == 1)
            runes |= PSTUFF(&players[i])->runes;
    }
    for (i = 0; i < 4; i++) {
        for (j = 0; j < 3; j++) {
            if (!(runes & (1 << (i * 3 + j))))
                all = 0;
        }
    }
    return all;
}

void StartGoodWizard(void)
{
    GoodWizard = 1;
    optmenu_disable = 1;
}

/* DoGoodWizard (0x1BEA0, parked): see docs/matching.md. */
void DoGoodWizard(void)
{
    float tpos[3];
    unsigned int shards = 0;
    unsigned int runes = 0;
    int beat;
    int got;
    int level;
    int msg;
    int r;
    int i;
    struct atreeheader *hdr;
    struct player *p;
    struct P_SAVE_STUFF *stuff;

    for (i = 0; i < 4; i++) {
        p = &players[i];
        if (p->state == 1) {
            runes |= p->save.stuff[p->alttype].runes;
            shards |= p->save.stuff[p->alttype].shards;
        }
    }
    beat = GetBossBeatFlag(CurWorld);
    i = GetBossRunes(CurWorld);
    got = beat & runes;
    if (got == beat)
        level = (i > 1) + 2;
    else
        level = got != 0;

    switch (GoodWizard) {
    case 1:
        if (BossType == 0x2A || BossType == 0x2C)
            good_wiz_timer = Time + 10.0;
        else
            good_wiz_timer = Time + 5.0;
        GoodWizard++;
    case 2:
        if (Time >= good_wiz_timer)
            GoodWizard++;
        break;
    case 3:
        hdr = AtreeMatch(ItemModels, lbl_00118BD4, 1);
        good_wiz_atree.root = AtreeInit(hdr, &good_wiz_atree, 0, 0x881880);
        good_wiz_atree.animinfo.repeat = 1;
        good_wiz_objgrp.node = MBNewNode(SfxParentNode, unitmat, 1);
        MBNodeSetParent(good_wiz_atree.root->node, good_wiz_objgrp.node);
        good_wiz_objgrp.flags = 0;
        if (BossType != 0x2A && BossType != 0x2B) {
            calc_wizard_pos(tpos);
            tpos[1] += 3.0;
        } else {
            tpos[0] = 0;
            tpos[1] = -12.0f;
            tpos[2] = 6.0f;
        }
        ((float (*)[4])good_wiz_objgrp.node)[3][0] = tpos[0];
        ((float (*)[4])good_wiz_objgrp.node)[3][1] = tpos[1];
        ((float (*)[4])good_wiz_objgrp.node)[3][2] = tpos[2];
        CopyMat4((float (*)[4])good_wiz_objgrp.node, good_wiz_objgrp.worldmat);
        good_wiz_objgrp.attn_pos[0] = ((float (*)[4])good_wiz_objgrp.node)[3][0];
        good_wiz_objgrp.attn_pos[1] = ((float (*)[4])good_wiz_objgrp.node)[3][1];
        good_wiz_objgrp.attn_pos[2] = ((float (*)[4])good_wiz_objgrp.node)[3][2];
        good_wiz_objgrp.attn_pos[1] += 10.0;
        good_wiz_objgrp.coll_pos[0] = good_wiz_objgrp.attn_pos[0];
        good_wiz_objgrp.coll_pos[1] = good_wiz_objgrp.attn_pos[1];
        good_wiz_objgrp.coll_pos[2] = good_wiz_objgrp.attn_pos[2];
        if (BossType < 0x2A)
            add_target(&good_wiz_objgrp);
        good_wiz_yaw = 0;
        good_wiz_plyr_attn = CurWorld % 4;
        calc_good_wiz_attn(1, 1);
        all_rune_stones = 0;
        if (BossType == 0x2A)
            all_rune_stones = hide_rune_stones(&rune_stone_atree);
        GoodWizard++;
        good_wiz_alpha = 0xFF;
    case 4:
        if (good_wiz_alpha > 0)
            good_wiz_alpha -= 4;
        if (good_wiz_alpha < 0)
            good_wiz_alpha = 0;
        MBTreeSetAlpha(good_wiz_atree.root->node, good_wiz_alpha, 1);
        AnimateATree(&good_wiz_atree, 0, 0);
        calc_good_wiz_attn(0, 0);
        if (good_wiz_alpha)
            break;
        GoodWizard++;
        good_wiz_speech_idx = 0;
        good_wiz_speech_frame = 0;
        good_wiz_speech_pause = 0;
        if (BossType >= 0x2A)
            AudioGoodWizard(BossType, all_rune_stones);
        else
            AudioGoodWizard(BossType, 0);
    case 5:
        good_wiz_speech_frame += vb_elapsed;
        if (good_wiz_speech_idx >= 0) {
            i = good_wiz_speech_frame >> 1;
            switch (BossType) {
            case 0x23: msg = 0x93; break;
            case 0x22: msg = 0x94; break;
            case 0x24: msg = 0x95; break;
            case 0x25: msg = 0x96; break;
            case 0x28: msg = 0x99; break;
            case 0x26: msg = 0x97; break;
            case 0x29: msg = 0x9A; break;
            case 0x27: msg = 0x98; break;
            case 0x2B: msg = 0x9F; break;
            case 0x2C: msg = 0xA2; break;
            case 0x2A: msg = 0xA3; break;
            default:
                good_wiz_speech_idx = -1;
                good_wiz_timer = Time;
                goto animate;
            }
            r = CaptionText(-1, msg, good_wiz_speech_idx, i, 16);
            if (r > 0) {
                if (good_wiz_speech_pause < 60)
                    good_wiz_speech_pause += vb_elapsed;
                else {
                    good_wiz_speech_idx++;
                    good_wiz_speech_pause = 0;
                    good_wiz_speech_frame = 0;
                    calc_good_wiz_attn(0, 1);
                }
            } else if (r < 0) {
                good_wiz_timer = Time + 0.5;
                good_wiz_speech_idx = -1;
            }
        } else if (Time >= good_wiz_timer) {
            good_wiz_speech_idx = 0;
            good_wiz_speech_frame = 0;
            good_wiz_speech_pause = 0;
            GoodWizard++;
            if (BossType < 0x2A)
                AudioGoodWizard(BossType, level + 1);
        }
        goto animate;
    case 6:
        good_wiz_speech_frame += vb_elapsed;
        if (good_wiz_speech_idx >= 0) {
            i = good_wiz_speech_frame >> 1;
            if (BossType < 0x22)
                goto timeout;
            if (BossType <= 0x29) {
                if (level == 0)
                    msg = 0x9B;
                else if (level == 1)
                    msg = 0x9C;
                else
                    msg = (level != 2) + 0x9D;
            } else if (BossType == 0x2A)
                msg = all_rune_stones ? 0xA0 : 0xA1;
            else
                goto timeout;
            r = CaptionText(-1, msg, good_wiz_speech_idx, i, 16);
            if (r > 0) {
                if (good_wiz_speech_pause < 60)
                    good_wiz_speech_pause += vb_elapsed;
                else {
                    good_wiz_speech_idx++;
                    good_wiz_speech_pause = 0;
                    good_wiz_speech_frame = 0;
                    calc_good_wiz_attn(0, 1);
                }
            } else if (r < 0) {
                good_wiz_timer = Time + 1.0;
                good_wiz_speech_idx = -1;
            }
        } else if (Time >= good_wiz_timer) {
            GoodWizard++;
            good_wiz_speech_idx = 0;
            good_wiz_speech_frame = 0;
            good_wiz_speech_pause = 0;
            if (BossType < 0x2A) {
                i = 5;
                if ((shards & 0x3FE) == 0x3FE && runes == 0xFFF)
                    i = 7;
                else if ((shards & 0x1FE) == 0x1FE)
                    i = 6;
                AudioGoodWizard(BossType, i);
            }
        }
        goto animate;
    case 7:
        good_wiz_speech_frame += vb_elapsed;
        if (good_wiz_speech_idx >= 0) {
        timeout:
            good_wiz_speech_idx = -1;
            good_wiz_timer = Time;
        } else if (Time >= good_wiz_timer) {
            GoodWizard++;
            good_wiz_speech_idx = 0;
            good_wiz_speech_frame = 0;
            good_wiz_speech_pause = 0;
        }
    case 11:
    animate:
        AnimateATree(&good_wiz_atree, 0, 0);
        calc_good_wiz_attn(0, 0);
        break;
    case 8:
        if (!IsGoldActive() && !all_rune_stones)
            auto_exit_timer = WizDelayNoGold;
        else
            auto_exit_timer = WizDelayGoldLeft;
        GoodWizard++;
    case 9:
        AnimateATree(&good_wiz_atree, 0, 0);
        calc_good_wiz_attn(0, 0);
        if (!AudioStillPlaying(1))
            GoodWizard++;
        break;
    case 10:
        AnimateATree(&good_wiz_atree, 0, 0);
        calc_good_wiz_attn(0, 0);
        if (auto_exit_timer <= EXIT_SKIN_TIME) {
            for (i = 0; i < 4; i++) {
                if (players[i].state == 1)
                    SetSkinFX(&players[i].skinfx, TextureExit, 10, 0.5f, 1);
            }
            GoodWizard++;
        }
        break;
    default:
        optmenu_disable = 0;
        break;
    }
    if (GoodWizard >= 9 && !IsGoldActive() && auto_exit_timer > WizDelayNoGold)
        auto_exit_timer = WizDelayNoGold;
}
