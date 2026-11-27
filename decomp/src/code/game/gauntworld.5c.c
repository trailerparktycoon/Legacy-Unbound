/* code\game\gauntworld.c, fifth part, third unit: 0x4A930-0x4AFC0
 * (world_update), the per-frame world work of every gameplay and flyby
 * frame: world animation, the dynamic-object grid, the good wizard, the
 * fog fade-in, the boss-level lightning, the end-of-world fade and the
 * quest-item sequence.
 *
 * A non-matching unit (nonmatching.txt), written from the disassembly. */
#include "shared/gauntworld.h"
#include "shared/mb_node.h"
#include "shared/objgrp.h"
#include "shared/world.h"
#include "game/critter.h"

struct blitinst;

#include "game/effect.h"

struct lname { char c[4]; };

void DoWorldAnimation(void);
void SetupDynGrid(void);
void CreateDynobjGrid(void);
void DoGoodWizard(void);
void ProcessSpewItems(void);
void FogFadeIn(float val, unsigned int color);
void InitFog(void);
int CamGetPlayerAvgPos(float *avgpos, int flags);
void StartEnterFX(float *pos);
void AudioPlayerEnter(float *pos);
struct worldobj *FindWorldObject(char *desc);
void SetAmbientSpecial(float dtime, float value);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);
void MBTreeSetAlpha(struct mbnode *node, int alpha, int subtree);
float Random(float range);
void TransitionBlitShow(int fullscreen);
void MBBlitSetAlpha(struct blitinst *blit, int alpha);
int AudioQueUpdate(void);
void PrintWorldMemSizes(void);
int DeleteEffect(int idx, int force);
void AudioLegendItem(int a, float *pos);
int MBOX_FindObject(char *name);
void MBSetObject(struct mbnode *node, int idx);
void AudioEndGame();

/* Stubs folded into AudioEndGame, called with their own arguments. */
#define WorldDebugf ((void (*)(char *))AudioEndGame)
#define WorldFog ((void (*)(int, int, float, float, float, int, int))AudioEndGame)

extern int help;
extern int paused;
extern int game_mode;
extern int cam_wait;
extern int did_fog_init;
extern unsigned int fog_fadein_color;
extern int BossIsDead;
extern int QuestWeaponSfx;
extern int QuestWallSfx;
extern int lightning_num;
extern struct worldobj *lightning_wobj[4];
extern float lightning_time[4];
extern float Time;
extern float ATime;
extern float WorldStartTime;
extern float WorldEndTime;
extern float QuestItemTimer;
extern float GlobalInten;
extern struct blitinst *TransitionBlit;
extern struct crit_inst *BossCritInst;
extern struct effect Effects[64];
extern struct level_data *level_data;
extern float lbl_00BB4F50[3];                /* the players' default entry point */
extern int lbl_00BD4CF0;                     /* world entry state: 0, 1 to start, 2 */
extern int lbl_00BD4BB4;                     /* enemies may act */
extern int lbl_00BD4C18;                     /* world ending: 1, 2 once the audio queue drains */
extern int lbl_00BD4B20;                     /* quest-item sequence state */
extern int lbl_00BED088;                     /* BossType */
extern int lbl_00BED368;                     /* the good wizard is active */
extern struct lname lbl_0011E104;            /* "C5" */
extern char lbl_0011E108[], lbl_0011E114[], lbl_0011E134[], lbl_0011E140[];
extern char lbl_0011E160[];                  /* "PBOSSEYEBALL" */

#define BossType lbl_00BED088

/* A level name test: a zero byte in the level's name matches anything. */
#define LevelIs(n) (level_data->name[0] == (n).c[0] \
    && (!level_data->name[1] || level_data->name[1] == (n).c[1]) \
    && (!level_data->name[2] || level_data->name[2] == (n).c[2]) \
    && (!level_data->name[3] || level_data->name[3] == (n).c[3]))

/* Shows a world object, or says it is missing. */
#define ShowWorldObject(desc, err) do { \
    w = FindWorldObject(desc); \
    if (w && w->nodeptr) \
        w->nodeptr->flags |= 2; \
    else \
        WorldDebugf(err); \
} while (0)

void world_update(void)
{
    float avgpos[4];
    float dtime;
    float t;
    int i;
    int alpha;
    struct worldobj *w;
    struct mbnode *node;
    int obj;

    if (lbl_00BD4CF0 && !level_data->earlyenemies)
        lbl_00BD4BB4 = 0;
    else
        lbl_00BD4BB4 = 1;
    if (paused | help)
        return;
    DoWorldAnimation();
    SetupDynGrid();
    CreateDynobjGrid();
    if (BossType >= 0 && game_mode == 0x4010) {
        if (lbl_00BED368)
            DoGoodWizard();
        ProcessSpewItems();
    }
    if (game_mode == 0x4010 || game_mode == 0x400C) {
        if (lbl_00BD4CF0) {
            dtime = Time - WorldStartTime;
            if (dtime < 0.1) {
                FogFadeIn((float)(dtime * 0.5), fog_fadein_color);
            } else {
                if (!did_fog_init)
                    InitFog();
                if (lbl_00BD4CF0 == 1) {
                    lbl_00BD4CF0 = 2;
                    if (CamGetPlayerAvgPos(avgpos, 2)) {
                        StartEnterFX(avgpos);
                        AudioPlayerEnter(avgpos);
                    } else {
                        StartEnterFX(lbl_00BB4F50);
                        AudioPlayerEnter(lbl_00BB4F50);
                    }
                }
                if (dtime >= 3.0 && cam_wait > 1)
                    cam_wait = 1;
            }
        } else if (!did_fog_init) {
            InitFog();
        }
    }
    if (LevelIs(lbl_0011E104) && game_mode == 0x4010 && BossCritInst && BossCritInst->state) {
        ShowWorldObject(lbl_0011E108, lbl_0011E114);
        ShowWorldObject(lbl_0011E134, lbl_0011E140);
    }
    for (i = 0; i < lightning_num; i++) {
        w = lightning_wobj[i];
        if (!w || !(node = w->nodeptr))
            continue;
        if (node->flags & 2) {
            if (Time >= lightning_time[i]) {
                SetAmbientSpecial(0.1f, 0.5f);
                MBTreeClearFlags(w->nodeptr, 2, 0);
                lightning_time[i] = (float)(Time + 0.2);
            }
        } else if (Time >= lightning_time[i]) {
            MBTreeSetFlags(node, 2, 0);
            lightning_time[i] = (float)(Random(10.0f) + Time + 5.0);
        }
    }
    if (game_mode == 0x4010 && lbl_00BD4C18) {
        if (WorldEndTime == 0.0) {
            WorldEndTime = Time;
            if (BossType != 0x2C)
                TransitionBlitShow(0);
            if (TransitionBlit)
                MBBlitSetAlpha(TransitionBlit, 0xFF);
            WorldFog(0, 0, 0, 0, 0, 0, 0);
        } else {
            t = Time - WorldEndTime;
            if (t < 2.0) {
                if (TransitionBlit)
                    MBBlitSetAlpha(TransitionBlit, (int)((1.0 - t * 0.5) * 255.0));
                GlobalInten = (float)(1.0 - t);
            } else {
                if (TransitionBlit)
                    MBBlitSetAlpha(TransitionBlit, 0);
                GlobalInten = -1.0f;
                if (!AudioQueUpdate())
                    lbl_00BD4C18 = 2;
            }
        }
    }
    PrintWorldMemSizes();
    if (BossIsDead)
        lbl_00BD4B20 = 99;
    switch (lbl_00BD4B20) {
    case 2:
        if (QuestItemTimer == 0.0) {
            if (BossType != 0x23 && (BossType <= 0x28 || BossType > 0x2A))
                QuestItemTimer = (float)(Time + 3.0);
            else
                QuestItemTimer = (float)(Time + 1.0);
        } else if (Time >= QuestItemTimer) {
            lbl_00BD4B20 = 3;
            QuestItemTimer = 0;
        }
        /* fall through */
    case 3:
        SetAmbientSpecial(0.1f, -0.8f);
        return;
    case 4:
        lbl_00BD4B20 = 5;
        QuestItemTimer = Time;
        return;
    case 5:
        t = Time - QuestItemTimer;
        switch (BossType) {
        case 0x27:
        case 0x28:
            if (29.0 - t <= 0.0) {
                BossCritInst->maxfballtime = 0;
            weapon:
                if (QuestWeaponSfx >= 0) {
                    QuestWeaponSfx = DeleteEffect(QuestWeaponSfx, 1);
                    AudioLegendItem(3, BossCritInst->objgrp.attn_pos);
                    AudioLegendItem(4, BossCritInst->objgrp.attn_pos);
                }
            done:
                lbl_00BD4B20 = 6;
            }
            break;
        case 0x2A:
            if (29.0 - t <= 0.0) {
                BossCritInst->maxfballtime = 0;
                goto weapon;
            }
            break;
        case 0x24:
            if (29.0 - t <= 0.0)
                goto weapon;
            break;
        case 0x26:
            if (29.0 - t <= 0.0) {
                obj = MBOX_FindObject(lbl_0011E160);
                if (BossCritInst->eyenode && BossCritInst->eyenode->child)
                    MBSetObject(BossCritInst->eyenode->child, obj);
                BossCritInst->blindtime = 0;
                goto done;
            }
            break;
        }
        if (QuestWallSfx < 0)
            return;
        t = Effects[QuestWallSfx].endtime - ATime;
        if (t < 3.0 && !(Effects[QuestWallSfx].flags & 0x4020)
            && (node = Effects[QuestWallSfx].node) != 0) {
            alpha = (int)(t * 255.0f);
            while (alpha > 0xFF)
                alpha -= 0xFF;
            MBTreeSetAlpha(node->child->child, alpha, 2);
        }
        return;
    }
}
