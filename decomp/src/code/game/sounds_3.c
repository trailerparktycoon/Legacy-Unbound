/* code\game\sounds.c, third unit: AudioMapDot to AudioPlayerEatFood
 * (0x82F20-0x83270). The file is in several units: the functions before
 * this call the register-argument static AudioWithName and AudioEffect
 * calls PlayWorldSound, which can only be built in one unit with all their
 * callers (docs/matching.md); AudioEnterNextStage before it is in
 * sounds.5.c and AudioPlayerEatSFX after it is parked (draft at the end). */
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

void AudioMapDot(void)
{
    if (lbl_00128254[lbl_00BD4C00] >= 0)
        AudioFX(lbl_00128254[lbl_00BD4C00], 224, 30);
}

void DoAudioTallySFX(int flag)
{
    int snd = lbl_0012828C[lbl_00BD4BB0];

    if (snd >= 0) {
        if (flag) {
            if (!AudioSoundExists(snd))
                AudioLOOP(snd, 0, 224, 123);
        } else if (AudioSoundExists(snd))
            AudioSoundKill(snd);
    }
}

void AudioNumRunesFound(int num)
{
    if (num > 0) {
        if (num == 1) {
            SPEECH(0x10030, -1.0f);
        } else if (num <= 12) {
            SPEECH(lbl_001282BC[num], -1.0f);
            SPEECH(0x10031, -1.0f);
        }
    }
}

void AudioCountDown(int num)
{
    if (num >= 0 && num <= 10)
        AudioFX(lbl_001282F0[num], 224, num + 21);
}

int AudioSecretChar(void)
{
    int snd = 0x3B0025;

    SPEECH(snd, 1.0f);
    return snd;
}

void AudioGameOver(void)
{
    AudioFX(0x1005A, 224, 20);
}

void AudioGrabGold(void)
{
    SPEECH(0x10029, 1.0f);
}

void AudioTimeRunsOut(void)
{
    AudioFX(0xC0085, 224, 20);
}

void AudioPlayerPain(int player)
{
    int pan, snd;

    if (players[player].state == 1) {
        pan = AudioAng(players[player].objgrp.worldmat[3]);
        snd = lbl_00128320[players[player].type][RandInt(4)];
        if (players[player].atts.special & 0x400)
            snd = 0x60;
        AudioQueAdd4(snd, 224, pan, 100, -1.0f, 1.0f);
    }
}

void AudioPlayerSeverePain(int player)
{
    int snd;

    if (players[player].state == 1 && !(players[player].atts.armortype & 0x10000)) {
        snd = lbl_001283A0[players[player].type];
        if (snd >= 0) {
            if (players[player].atts.special & 0x400)
                snd = 0x60;
            AudioSFX(snd, players[player].objgrp.worldmat[3], 224, 62);
        }
    }
}

void AudioPlayerEatFood(int player, int type)
{
    int pan;

    if (!(players[player].atts.special & 0x400) && lbl_001283C0[players[player].type][type] >= 0) {
        pan = AudioAng(players[player].objgrp.worldmat[3]);
        AudioQueAdd4(lbl_001283C0[players[player].type][type], 192, pan, 66, -1.0f, 1.0f);
    }
}

#if 0
/* Parked (docs/matching.md): the original computes player * 0x6140 into
 * esi before the RandInt call and keeps players' address in each operand;
 * this draft tail-calls AudioPlayerEatFood, and a struct pointer adds
 * players into esi. */
void AudioPlayerEatSFX(int player, int type)
{
    if (RandInt(4) == 0)
        AudioPlayerEatFood(player, type);
    else if (lbl_00128440[players[player].type] >= 0)
        AudioQueAdd4(players[player].atts.special & 0x400 ? 0x61 : lbl_00128440[players[player].type],
                     192, AudioAng(players[player].objgrp.worldmat[3]), 66, -1.0f, 1.0f);
}

#endif
