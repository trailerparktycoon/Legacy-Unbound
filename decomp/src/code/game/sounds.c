/* code\game\sounds.c: one-line sound effect wrappers.
 * Covers 0x84950-0x84EF0 so far (AudioExitAnim to AudioKey). Data with
 * no name yet is referred to by address (lbl_XXXXXXXX); the bss in this
 * build is reordered against the PDB, so those still need evidence. */
#include "game/audio.h"
#include "shared/rdata.h"
#include "shared/player.h"

float AudioAnyQueAdd4(int que, int idx, int vol, int pan, int pri, float len, float maxdt);
void AudioSFX(int idx, float *pos, int svol, int pri);
void AudioSFX2(int idx, int pan, int svol, int pri);
void AudioSFX3(int idx, float *pos, int svol, int pri);
float AudioSoundLength(int snd);
int AudioPriExists(int pri);
void AudioTrackKill(int trackmask);
int AudioSoundExists(int idx);
void AudioSoundKill(int idx);
void AudioLOOP(int idx, float *pos, int svol, int pri);
int AudioAng(float *pos);
void AudioTrackPan(int trackmask, int pan);
void LowerBGMusic(float time, float amt);

/* sounds.c file statics (PDB). */
extern int pantab[5];

/* Not named yet. */
extern int lbl_00BD4C00;            /* current world, 0..13: indexes the world tables */
extern int lbl_00BD4C18;
extern int lbl_00BD4CF0;
extern int lbl_00BED088;
extern int lbl_00BED368;
extern int lbl_00128B28[][14];      /* trap switch sound by switch and world */
extern int lbl_00128B98[14];        /* bridge open sound by world */
extern int lbl_00128BD0[14];        /* bridge close sound by world */
extern int lbl_00128C08[14][4];     /* door sound by world and door type */
extern int lbl_00128CE8[4];         /* gold pickup sounds by player, world 12 */
extern int lbl_00128CF8[4];
extern int lbl_00128D08[4];

void AudioExitAnim(int n, float *pos)
{
    int track;

    if (n == 0) {
        if (!AudioSoundExists(3))
            AudioLOOP(3, pos, 224, 118);
        track = AudioPriExists(118);
        if (track)
            AudioTrackPan(track, AudioAng(pos));
    } else
        AudioSoundKill(3);
}

void AudioSplash(float *pos)
{
    AudioSFX3(36, pos, 180, 120);
}

void AudioUnpojo(int player)
{
    AudioSFX(99, players[player].objgrp.attn_pos, 224, 40);
}

void AudioUngrow(int player)
{
    AudioSFX(87, players[player].objgrp.attn_pos, 224, 40);
}

void AudioUnshrink(void)
{
    AudioSFX2(85, 127, 224, 40);
}

void AudioLevitatedown(int player)
{
    AudioSFX(89, players[player].objgrp.attn_pos, 224, 40);
}

void AudioFireShield(int player)
{
    AudioSFX(80, players[player].objgrp.attn_pos, 224, 40);
}

void AudioBuzzer(void)
{
    AudioFX(10, 127, 48);
}

void AudioCursorV(void)
{
    AudioFX(13, 127, 3);
}

void AudioCursorH(void)
{
    AudioFX(14, 127, 3);
}

void AudioCursorChar(void)
{
    AudioFX(15, 127, 3);
}

void AudioCursorSelect(void)
{
    AudioFX(17, 127, 3);
}

void AudioMenuExit(void)
{
    AudioFX(16, 127, 3);
}

void AudioMenuBurn(void)
{
    AudioFX(19, 224, 3);
}

void AudioPlayerStart(int player)
{
    AudioFX(12, 224, 4);
}

void AudioEndGame(void)
{
}

void AudioSelChar(void)
{
    if (lbl_00BED368 <= 2)
        AudioAnyQueAdd4(1, 0x10006, 224, 127, 2, -1.0f, 10.0f);
}

void AudioStunPlayers(void)
{
    if (lbl_00BED368 <= 2)
        AudioAnyQueAdd4(1, 0x2000D, 224, 127, 2, -1.0f, 10.0f);
}

void AudioPlayerEnter(float *pos)
{
    AudioFX(2, 224, 9);
}

void AudioPlayerExit(float *pos)
{
    AudioSFX(4, pos, 127, 9);
}

void AudioTrapSwitch(float *pos, int idx)
{
    int snd = lbl_00128B28[idx][lbl_00BD4C00];

    if (!lbl_00BD4CF0 && !lbl_00BD4C18 && lbl_00BED088 < 0 && snd >= 0)
        AudioSFX(snd, pos, 224, 30);
}

void AudioBridgeOpen(float *pos)
{
    int snd = lbl_00128B98[lbl_00BD4C00];

    if (!lbl_00BD4CF0 && !lbl_00BD4C18 && snd >= 0)
        AudioSFX(snd, pos, 224, 30);
}

void AudioBridgeClose(float *pos)
{
    int snd = lbl_00128BD0[lbl_00BD4C00];

    if (!lbl_00BD4CF0 && !lbl_00BD4C18 && snd >= 0)
        AudioSFX(snd, pos, 224, 68);
}

void AudioDoor(float *pos, int type)
{
    int snd = lbl_00128C08[lbl_00BD4C00][type];

    if (snd >= 0)
        AudioSFX3(snd, pos, 127, 64);
}

void AudioOpenChest(float *pos)
{
    AudioSFX3(44, pos, 127, 64);
}

void AudioPickup(int player)
{
    AudioSFX2(38, pantab[player], 127, 66);
}

void AudioPickupGold(int player, int value)
{
    int pan = pantab[player];
    int snd = 38;

    if (lbl_00BD4C00 == 12) {
        switch (value) {
        case 50:
            snd = lbl_00128CE8[player];
            break;
        case 100:
            snd = lbl_00128CF8[player];
            break;
        default:
            snd = lbl_00128D08[player];
            break;
        }
    }
    AudioSFX2(snd, pan, 127, 66);
}

void AudioPickupSpecial(int player, int subtype, int sp)
{
    int pan = pantab[player];
    int snd = 39;
    int vol = 127;

    switch (subtype) {
    case 6:
        if (sp & 0x200000)
            snd = 41;
        break;
    case 9:
        if (sp & 0x1)
            snd = 88;
        else if (sp & 0x100) {
            snd = 86;
            vol = 180;
        } else if (sp & 0x200) {
            snd = 84;
            vol = 180;
        } else if (sp & 0x400)
            snd = 94;
        break;
    case 15:
        snd = 38;
        break;
    }
    AudioSFX2(snd, pan, vol, 66);
}

void AudioPickupRune(int player)
{
    AudioSFX2(40, pantab[player], 127, 40);
    LowerBGMusic(AudioSoundLength(40) - _real_3ff0000000000000, 0.5f);
}

void AudioKey(int player)
{
    AudioSFX2(37, pantab[player], 127, 66);
}
