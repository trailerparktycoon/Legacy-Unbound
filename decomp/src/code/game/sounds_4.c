/* code\game\sounds.c, fourth unit: AudioPlayerPoison to SetEnemyAudio
 * (0x832F0-0x84180); see sounds_3.c. */
#include <string.h>
#include "game/sounds.h"
#include "shared/player.h"

/* Static locals of these functions (PDB), in .data. */
extern int lbl_00128254[14];        /* AudioMapDot snd, by world */
extern int lbl_0012828C[12];        /* DoAudioTallySFX snd, by world (0x30 bytes: lbl_001282BC follows) */
extern int lbl_001282BC[11];        /* AudioNumRunesFound snd */
extern int lbl_001282F0[11];        /* AudioCountDown snd */
extern int lbl_00128320[8][4];      /* AudioPlayerPain snd_pain */
extern int lbl_001283A0[8];         /* AudioPlayerSeverePain snd_pain */
extern int lbl_001283C0[8][4];      /* AudioPlayerEatFood snd_eat */
extern int lbl_00128440[8];         /* AudioPlayerEatSFX snd_eatsfx */
extern int lbl_00128460[8];         /* AudioPlayerPoison snd_poison */
extern int lbl_00128480[8];         /* AudioPlayerStolen snd_stolen */
extern int lbl_001284E0[8];         /* AudioThrowWeapon snd_throw */
extern int lbl_00128500[8][4];      /* AudioPlayerTurbo snd_turboA */
extern int lbl_00128580[8];         /* snd_turboB */
extern int lbl_001285A0[8];         /* snd_turboC */
extern int lbl_001285C0[14];        /* AudioBossKey snd, by world */
extern int lbl_001285F8[5][4];      /* AudioPlayerHit snd_dmg */
extern int lbl_00128648[8];         /* AudioPlayerDies snd_dievox */
extern int lbl_00128668[14][7];     /* AudioDamageTile snd, by world and type */
extern int lbl_001287F0[][5];       /* snd_potion (PDB file static) */
extern int lbl_00128818[2][5];      /* AudioWalk snd_walk */
extern int lbl_00128840[2];         /* AudioClick snd */
extern int lbl_00128848[2];         /* AudioClick2 snd */
extern int lbl_00128850[2];         /* AudioVolSfx snd */
extern int lbl_00128858;            /* golwalk (PDB file static) */
extern int lbl_0012885C;            /* golborn */
extern int lbl_00128860;            /* golswing */
extern char lbl_00128864[];         /* modify_boss_ene suffixes */
extern char lbl_00128868[];
extern char lbl_0012886C[];
extern int attract_audio_flag;
extern int lbl_00BED088;            /* BossType? (+0x70380) */

/* sounds.c statics, defined in src/bss/code/game/sounds.c for now. */
extern float ricochet_time;
extern int enemy_idx[0x2D];
extern unsigned int idx_00137B68;   /* AudioVolSfx static local idx */

extern int pantab[5];
extern float Time;

void AudioPlayerPoison(int player)
{
    int snd = lbl_00128460[players[player].type];
    int pan;

    if (snd >= 0) {
        pan = AudioAng(players[player].objgrp.worldmat[3]);
        if (players[player].atts.special & 0x400)
            snd = 0x62;
        AudioQueAdd4(snd, 192, pan, 66, -1.0f, 1.0f);
    }
}

void AudioPlayerStolen(int me, int thief)
{
    int pan;

    if (!(players[me].atts.special & 0x400) && lbl_00128480[players[me].type] >= 0) {
        pan = AudioAng(players[me].objgrp.worldmat[3]);
        AudioQueAdd4(lbl_00128480[players[me].type], 192, pan, 110, -1.0f, 1.0f);
    }
}

void AudioThrowWeapon(int player)
{
    int type = players[player].atts.damagetype;

    if (type & 0x580000) {
        AudioSFX3(0x42, players[player].objgrp.worldmat[3], 127, 40);
        return;
    }
    switch (type & 0xF) {
    case 1:
        AudioSFX3(0x44, players[player].objgrp.worldmat[3], 127, 40);
        break;
    case 2:
        AudioSFX3(0x46, players[player].objgrp.worldmat[3], 127, 40);
        break;
    case 3:
        AudioSFX3(0x45, players[player].objgrp.worldmat[3], 127, 40);
        break;
    case 4:
        AudioSFX3(0x43, players[player].objgrp.worldmat[3], 127, 40);
        break;
    default:
        AudioSFX3(lbl_001284E0[players[player].type], players[player].objgrp.worldmat[3], 127, 42);
        break;
    }
}

void AudioPlayerTurbo(int player, int level, int dist)
{
    float *pos = players[player].objgrp.worldmat[3];
    int type = players[player].type;

    if (players[player].atts.special & 0x400) {
        AudioSFX(0x5F, pos, 224, 16);
        return;
    }
    switch (level) {
    case 0:
        AudioSFX(lbl_00128500[type][dist], pos, 224, 19);
        break;
    case 1:
        AudioSFX(lbl_00128580[type], pos, 224, 17);
        break;
    case 2:
        AudioSFX(lbl_001285A0[type], pos, 224, 16);
        break;
    }
}

void AudioPlayerBreath(int player)
{
    int special = players[player].atts.special;
    int snd;

    if (special & 0x10)
        snd = 0x47;
    else if (special & 0x20)
        snd = 0x48;
    else if (special & 0x40)
        snd = 0x49;
    else
        return;
    AudioSFX(snd, players[player].objgrp.attn_pos, 224, 40);
}

void AudioHorn(int player)
{
    AudioSFX(0x5A, players[player].objgrp.attn_pos, 224, 40);
}

void AudioMask(int player)
{
    AudioSFX(0x5B, players[player].objgrp.attn_pos, 224, 40);
}

void AudioGauntletL(int player)
{
    AudioSFX(0x5C, players[player].objgrp.attn_pos, 224, 40);
}

void AudioGauntletR(int player)
{
    AudioSFX(0x5D, players[player].objgrp.attn_pos, 224, 40);
}

void AudioTurboDefense(int player)
{
    AudioSFX(5, players[player].objgrp.coll_pos, 127, 19);
}

void AudioBossKey(float *pos)
{
    int snd = lbl_001285C0[lbl_00BD4C00];

    if (snd >= 0)
        AudioSFX(snd, pos, 224, 6);
}

void AudioPlayerHit(int player, int type)
{
    if (players[player].state == 1)
        AudioSFX(lbl_001285F8[type][player], players[player].objgrp.worldmat[3], 127, 74);
}

void AudioPlayerDies(int player)
{
    int snd;

    if (players[player].state == 1) {
        AudioSFX(1, players[player].objgrp.worldmat[3], 127, 8);
        snd = lbl_00128648[players[player].type];
        if (players[player].atts.special & 0x400)
            snd = 0x62;
        AudioSFX(snd, players[player].objgrp.worldmat[3], 224, 7);
    }
}

void AudioHeartBeat(int player)
{
    float health = players[player].health;
    int pan = pantab[player];

    if (health <= 10.0)
        AudioSFX2(0, pan, 202, 9);
    else if (health < 25.0)
        AudioSFX2(0, pan, 177, 9);
    else if (health < 100.0)
        AudioSFX2(0, pan, 152, 9);
    else
        AudioSFX2(0, pan, 127, 9);
}

void AudioPlayerHalo(int player)
{
    AudioSFX(0x52, players[player].objgrp.attn_pos, 224, 60);
}

void AudioPlayerXray(int player)
{
    AudioSFX(0x51, players[player].objgrp.attn_pos, 127, 60);
}

void AudioDamageTile(float *pos, int type)
{
    int snd;

    if (type < 7) {
        snd = lbl_00128668[lbl_00BD4C00][type];
        if (snd == 0x260027 && lbl_00BED088 == 0x22)
            snd = 0x2E0009;
        if (snd >= 0) {
            if (snd != 0x250002 && snd != 0x28002E)
                AudioSFX(snd, pos, 127, 50);
            else
                AudioSFX(snd, pos, 180, 50);
        }
    }
}

void AudioPotion(int color, float *pos, int shield)
{
    AudioSFX(lbl_001287F0[shield][color], pos, 127, 15);
}

void AudioWalk(int player, int rightflag, int floortype)
{
    AudioSFX3(lbl_00128818[rightflag][floortype], players[player].objgrp.worldmat[3], 127, 125);
}

void AudioWeaponReflect(int type, float *pos)
{
    if (Time >= ricochet_time + 1.0) {
        AudioSFX3(0x41, pos, 127, 40);
        ricochet_time = Time;
    }
}

void AudioWeaponHitBarrel(float *pos)
{
    AudioSFX3(0x3C, pos, 127, 120);
}

void AudioClick(int player, int num)
{
    AudioSFX2(lbl_00128840[num], pantab[player], 127, 125);
}

void AudioClick2(int player, int num)
{
    AudioSFX2(lbl_00128848[num], pantab[player], 127, 125);
}

void AudioVolSfx(int change)
{
    int save = attract_audio_flag;

    attract_audio_flag = 1;
    if (change)
        AudioSFX2(0x14, 127, 127, 1);
    else {
        AudioSFX2(lbl_00128850[idx_00137B68], 127, 127, 1);
        if (++idx_00137B68 >= 2)
            idx_00137B68 = 0;
    }
    attract_audio_flag = save;
}

void InitEnemyAudio(void)
{
    int i;

    for (i = 0; i < 0x2D; i++)
        enemy_idx[i] = -1;
    lbl_00128858 = -1;
    lbl_0012885C = -1;
    lbl_00128860 = -1;
}

void modify_boss_ene(char *tbuf)
{
    switch (lbl_00BED088) {
    case 0x29:
        tbuf[14] = 0;
        strcat(tbuf, lbl_00128864);
        break;
    case 0x25:
        tbuf[14] = 0;
        strcat(tbuf, lbl_00128868);
        break;
    case 0x24:
        tbuf[14] = 0;
        strcat(tbuf, lbl_0012886C);
        break;
    }
}

int sprintf(char *buf, const char *fmt, ...);
char LevelLetter(int testok);
int AudioFindSound(char *name, int len, int warn);

extern int EnemyType[8];             /* enemy type by enemy table index */
extern int lbl_00BD4BE0[];          /* enemy level by enemy table index */

extern char tbuf[0x40];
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

extern char lbl_00128870[];         /* "DIE" */
extern char lbl_00128874[];         /* "GOL%c" */
extern char lbl_0012887C[];         /* "GOL%c" */
extern char lbl_00128884[];         /* "S_GOL%cSTOMP" */
extern char lbl_00128894[];         /* "S_GOL%cBORN" */
extern char lbl_001288A0[];         /* "S_GOL%cSWING" */
extern char lbl_001288B0[];         /* "KILL" */
extern char lbl_001288B8[];         /* "%s2" */
extern char lbl_001288BC[];         /* "%s2" */
extern char lbl_001288C0[];         /* "%s1" */
extern char lbl_001288C4[];         /* "%s2" */
extern char lbl_001288C8[];         /* "%s1" */
extern char lbl_001288CC[];         /* "%s1" */
extern char lbl_001288D0[];         /* "S_%s%sCLOSE" */
extern char lbl_001288DC[];         /* "S_%s%sCLOSE" */
extern char lbl_001288E8[];         /* "S_%s%sFAR" */
extern char lbl_001288F4[];         /* "S_%s%sFAR" */
extern char lbl_00128900[];         /* "S_%sHITCLOSE" */
extern char lbl_00128910[];         /* "S_%sHITFAR" */
extern char lbl_0012891C[];         /* "S_%sHIT1CLOSE" */
extern char lbl_0012892C[];         /* "S_%sHIT2CLOSE" */
extern char lbl_0012893C[];         /* "S_%sHIT1FAR" */
extern char lbl_00128948[];         /* "S_%sHIT2FAR" */
extern char lbl_00128954[];         /* "S_%sHITCLOSE" */
extern char lbl_00128964[];         /* "S_%sHITFAR" */
extern char lbl_00128970[];         /* "S_%sSTRIKE" */
extern char lbl_0012897C[];         /* "S_%sSTRIKE" */
extern char lbl_00128988[];         /* "S_%sBITE" */
extern char lbl_00128994[];         /* "S_%sBITE" */

/* Find an enemy sound by the name in tbuf, renamed for the boss. */
#define ENEMY_SOUND() \
    (lbl_00BED088 > 0 ? modify_boss_ene(tbuf) : (void)0, AudioFindSound(tbuf, -1, 1))

void SetEnemyAudio(int idx, char *name)
{
    char name2[0x20];
    char name1[0x20];
    int bite;
    int type = EnemyType[idx];
    char *die = lbl_00128870;
    int lvl;

    if (type < 0)
        return;
    if (name == 0 || *name == 0)
        idx = -1;
    enemy_idx[type] = idx;
    bite = 0;
    switch (type) {
    case 29:
        sprintf(name1, lbl_00128874, LevelLetter(0));
        sprintf(name2, lbl_0012887C, LevelLetter(0));
        lvl = 0;
        sprintf(tbuf, lbl_00128884, LevelLetter(0));
        lbl_00128858 = AudioFindSound(tbuf, -1, 1);
        sprintf(tbuf, lbl_00128894, LevelLetter(0));
        lbl_0012885C = AudioFindSound(tbuf, -1, 1);
        sprintf(tbuf, lbl_001288A0, LevelLetter(0));
        lbl_00128860 = AudioFindSound(tbuf, -1, 1);
        die = lbl_001288B0;
        break;
    case 1: case 2: case 4: case 5: case 7: case 8: case 10: case 11:
    case 13: case 14: case 16: case 17: case 19: case 20: case 23:
    case 24: case 25: case 26:
        if (lbl_00BD4BE0[idx] < 10 && lbl_00BED088 < 0) {
            sprintf(name1, lbl_001288C0, name);
            sprintf(name2, lbl_001288C4, name);
            lvl = 1;
        } else {
            sprintf(name1, lbl_001288B8, name);
            sprintf(name2, lbl_001288BC, name);
            lvl = 2;
        }
        if (type == 2 || type == 8 || type == 0x13 || type == 0x11
            || type == 0x18 || type == 0x19)
            bite = 1;
        else if (type == 0xB)
            bite = 2;
        break;
    case 27:
        sprintf(name1, lbl_001288C8, name);
        sprintf(name2, lbl_001288CC, name);
        lvl = 0;
        break;
    default:
        strcpy(name1, name);
        strcpy(name2, name);
        lvl = 0;
        if (type != 29)
            bite = 1;
        break;
    }
    sprintf(tbuf, lbl_001288D0, name1, die);
    monkill1[idx] = ENEMY_SOUND();
    sprintf(tbuf, lbl_001288DC, name2, die);
    monkill1L3[idx] = ENEMY_SOUND();
    sprintf(tbuf, lbl_001288E8, name1, die);
    monkill2[idx] = ENEMY_SOUND();
    sprintf(tbuf, lbl_001288F4, name2, die);
    monkill2L3[idx] = ENEMY_SOUND();
    if (lvl < 2) {
        sprintf(tbuf, lbl_00128900, name1);
        monhurt1[idx] = ENEMY_SOUND();
        sprintf(tbuf, lbl_00128910, name1);
        monhurt2[idx] = ENEMY_SOUND();
    }
    if (lvl) {
        sprintf(tbuf, lbl_0012891C, name2);
        monhurt1L3D0[idx] = ENEMY_SOUND();
        sprintf(tbuf, lbl_0012892C, name2);
        monhurt1L3D1[idx] = ENEMY_SOUND();
        sprintf(tbuf, lbl_0012893C, name2);
        monhurt2L3D0[idx] = ENEMY_SOUND();
        sprintf(tbuf, lbl_00128948, name2);
        monhurt2L3D1[idx] = ENEMY_SOUND();
    } else {
        sprintf(tbuf, lbl_00128954, name2);
        monhurt1L3D1[idx] = monhurt1L3D0[idx] = ENEMY_SOUND();
        sprintf(tbuf, lbl_00128964, name2);
        monhurt2L3D1[idx] = monhurt2L3D0[idx] = ENEMY_SOUND();
    }
    if (bite == 2) {
        sprintf(tbuf, lbl_00128970, name1);
        monbite[idx] = ENEMY_SOUND();
        sprintf(tbuf, lbl_0012897C, name2);
        monbiteL3[idx] = ENEMY_SOUND();
    } else if (bite == 1) {
        sprintf(tbuf, lbl_00128988, name1);
        monbite[idx] = ENEMY_SOUND();
        sprintf(tbuf, lbl_00128994, name2);
        monbiteL3[idx] = ENEMY_SOUND();
    }
}
