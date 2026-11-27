/* code\game\sounds.c, fifth unit: AudioEnemyBite to AudioItSwap
 * (0x84180-0x844B0); see sounds_3.c. AudioEffect after it calls the
 * register-argument static PlayWorldSound. */
#include "game/sounds.h"
#include "shared/enemy.h"

extern int lbl_00128858;            /* golwalk (PDB file static) */
extern int lbl_0012885C;            /* golborn */
extern int lbl_00128860;            /* golswing */

/* sounds.c statics, defined in src/bss/code/game/sounds.c for now. */
extern int enemy_idx[0x2D];
extern int monbite[8];
extern int monbiteL3[8];
extern int monkill1[8];
extern int monkill1L3[8];
extern int monkill2[8];
extern int monkill2L3[8];
extern int monhurt1[8];
extern int monhurt1L3D0[8];
extern int monhurt1L3D1[8];
extern int monhurt2[8];
extern int monhurt2L3D0[8];
extern int monhurt2L3D1[8];

void AudioEnemyBite(struct enemy *e_ptr)
{
    int idx = enemy_idx[e_ptr->type];
    int snd;

    if (idx >= 0) {
        if (e_ptr->org_lvl >= 2)
            snd = monbiteL3[idx];
        else
            snd = monbite[idx];
        AudioSFX3(snd, e_ptr->objgrp.worldmat[3], 180, 75);
    }
}

void AudioEnemyWalk(struct enemy *e_ptr)
{
    if (e_ptr->type == 0x1D || e_ptr->type == 0x20)
        AudioSFX3(lbl_00128858, e_ptr->objgrp.worldmat[3], 127, 28);
}

void AudioEnemyDies(struct enemy *e_ptr, int dist)
{
    int idx = enemy_idx[e_ptr->type];
    int snd;

    if (idx >= 0) {
        if (dist == 1) {
            if (e_ptr->org_lvl >= 2)
                snd = monkill1L3[idx];
            else
                snd = monkill1[idx];
            AudioSFX3(snd, e_ptr->objgrp.worldmat[3], 224, 25);
        } else {
            if (e_ptr->org_lvl >= 2)
                snd = monkill2L3[idx];
            else
                snd = monkill2[idx];
            AudioSFX3(snd, e_ptr->objgrp.worldmat[3], 224, 85);
        }
    }
}

void AudioEnemyHurt(struct enemy *e_ptr, int dist)
{
    int idx = enemy_idx[e_ptr->type];
    int snd;

    if (idx >= 0) {
        if (dist == 1) {
            if (e_ptr->org_lvl >= 2) {
                if (e_ptr->damage_count <= 1)
                    snd = monhurt1L3D0[idx];
                else
                    snd = monhurt1L3D1[idx];
            } else
                snd = monhurt1[idx];
            AudioSFX3(snd, e_ptr->objgrp.worldmat[3], 224, 35);
        } else {
            if (e_ptr->org_lvl >= 2) {
                if (e_ptr->damage_count <= 1)
                    snd = monhurt2L3D0[idx];
                else
                    snd = monhurt2L3D1[idx];
            } else
                snd = monhurt2[idx];
            AudioSFX3(snd, e_ptr->objgrp.worldmat[3], 224, 95);
        }
    }
}

void AudioEnemyWeaponHit(int type, float *pos)
{
    AudioSFX3(0x3C, pos, 127, 120);
}

void AudioEnemyShootArrow(float *pos)
{
    AudioSFX3(0x30, pos, 127, 126);
}

void AudioEnemyShootFireball(float *pos)
{
    AudioSFX3(0x32, pos, 127, 126);
}

void AudioGolemBorn(float *pos)
{
    AudioSFX(lbl_0012885C, pos, 224, 13);
}

void AudioGolemSwing(float *pos)
{
    AudioSFX3(lbl_00128860, pos, 224, 12);
}

void AudioSuicideYell(float *pos)
{
    AudioSFX3(0x37, pos, 224, 52);
}

void AudioSuicideYellKill(void)
{
    AudioSoundKill(0x37);
}

void AudioDemonFireBall(float *pos)
{
    int world = lbl_00BD4C00;
    int snd = 0x260027;

    if (world == 3)
        snd = 0x270032;
    else if (world == 4)
        snd = 0x280000;
    else if (world == 6)
        snd = 0x38001F;
    AudioSFX3(snd, pos, 127, 50);
}

void AudioItSwap(float *pos)
{
    AudioSFX(0x3A, pos, 180, 20);
}
