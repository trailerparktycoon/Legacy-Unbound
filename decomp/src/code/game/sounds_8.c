/* code\game\sounds.c, eighth unit: AudioLoadStage to InitNameAudio
 * (0x81F30-0x829E0): music streams, the level sound banks, death, item and
 * timestop sounds; see sounds_3.c. BGPlayStream before it is sounds_8a.c. The
 * strings are literals of this file in its initialised .data, still asm,
 * so they are referred to by address. */
#include <string.h>
#include "game/sounds.h"
#include "shared/player.h"

int sprintf(char *buf, const char *fmt, ...);
char LevelLetter(int testok);
void AudioWorldInit(void);
void BGPlayStream(void);
int AudioFindSound(char *name, int len, int warn);
int AudioFindSoundTracks(int idx);
int AudioFindTID(int tid);
void AudioReplaceBank(char *pname, char *bname, int play);
void AudioQueEmpty(void);
int AudioStillLoading(int dtime);
int AudioStillPlaying(int dtime);
void DefunctThreads(unsigned int Flags);
void audio_stop_all(void);
int stream_playing(void);
void set_stream_playing(int yes);
int FileExists(char *dir, char *name);
int AudioStreamPlay(unsigned short volume, int loop, int mode);
void AudioStreamStop(void);
void AudioStreamSetVolume(int vol);
void AudioEndGame(char *fmt, ...);
int AudioEnabled(void);
void AudioPriKill(int pri);
void AudioTrackMusicVol(int trackmask, int vol);
void AudioTrackVol(int trackmask, int vol);
void FatalErrorf(char *fmt, ...);
int SumnerActive(void);
struct blitinst;
void MBBlitSetHide(struct blitinst *blit, int hide);
void modify_sandglass(float total, float cur);
void LowerBGMusic(float time, float amt);

extern float Time;
extern int game_mode;

/* sounds.c globals and statics in its initialised .data (PDB names). */
extern int lbl_00127E04;            /* BGMusicIdx */
extern int lbl_00127E08;            /* BGMusicArea */
extern float lbl_00127E0C;          /* BGMusicLowerAmt */
extern char lbl_00127E90[16];       /* BGPlayStream's letter: "abcdefghijk" */

/* Other files' data. */
extern int lbl_001186AC;            /* music volume */
extern char lbl_00123B60[16][4];    /* player_desc_uc */
extern char *lbl_00123BD4[4];       /* player_color_uc */
extern int lbl_00134218;
extern struct blitinst *lbl_00BD4CC0[4];
extern float lbl_00BCDB30;
extern int lbl_00BD4884;
extern int lbl_00BD4AD0;            /* wanted music area */
extern int lbl_00BD4C18;
extern int lbl_00BD4C40;
extern int lbl_00BED370;
extern int lbl_00BED374;
extern int lbl_00BED980;            /* stream part */
extern int lbl_00BEDA94;
extern char lbl_00BEDB40[];         /* stream file name */

/* Strings. */
extern char lbl_00127EA0[];         /* "%s" */
extern char lbl_00127EA4[];         /* "%s%c" */
extern char lbl_00127EAC[];         /* "%s_%d" */
extern char lbl_00127EB4[];         /* ".ads" */
extern char lbl_00127EBC[];         /* "streams" */
extern char lbl_00127EC4[];         /* "Audio stream does not exist: %s" */
extern char lbl_00127EE4[];         /* "%s" */
extern char lbl_00127EE8[];         /* "Audio stream won't play: %s" */
extern char lbl_00127F04[];         /* "PLAYER%d" */
extern char lbl_00127F10[];         /* "LEVELS" */
extern char lbl_00127F18[];         /* "TOWAMB" */
extern char lbl_00127F20[];         /* "VOICE2" */
extern char lbl_00127F28[];         /* "VOICE2" */
extern char lbl_00127F30[];         /* "VOICE2" */
extern char lbl_00127F38[];         /* "SELECT" */
extern char lbl_00127F40[];         /* "MAP_%c" */
extern char lbl_00127F48[];         /* "S_MAP_%c" */
extern char lbl_00127F54[];         /* "SHOP_%c" */
extern char lbl_00127F5C[];         /* "S_SHOP_%c" */
extern char lbl_001281F0[];         /* "%s" */
extern char lbl_001281F4[];         /* ".ads" */
extern char lbl_001281FC[];         /* "ITEM-SOUND 0x%08x TID %d **BAD** TRACK %08x\n" */
extern char lbl_0012822C[];         /* "S_%s%s1" */
extern char lbl_00128234[];         /* "S_%s%s2" */
extern char lbl_0012823C[];         /* "S_%s%s1S" */
extern char lbl_00128248[];         /* "S_%s%s2S" */

/* sounds.c statics, defined in src/bss/code/game/sounds.c for now. */
extern char tbuf[0x40];
extern int audio_select_state;
extern int BGMusicCurVol;
extern float BGMusicLowerTime;
extern float ricochet_time;
extern int snd_pname1[4][16];
extern int snd_pname2[4][16];
extern int snd_pname1s[4][16];
extern int snd_pname2s[4][16];
extern int snd_pcolor1[4];
extern int snd_pcolor2[4];
extern int snd_pcolor1s[4];
extern int snd_pcolor2s[4];

/* BGPlayStream (0x81CC0) is in sounds_8a.c, non-matching. */

void AudioLoadStage(char *desc, int bgload)
{
    char tbuf1[16];
    int play = (bgload != 0) + 1;
    int i;

    if (!bgload)
        AudioQueEmpty();
    for (i = 0; i < 4; i++) {
        if (players[i].state != 0 && players[i].state != 2) {
            sprintf(tbuf1, lbl_00127F04, i + 1);
            AudioReplaceBank(tbuf1, lbl_00123B60[players[i].type], play);
        }
    }
    AudioReplaceBank(lbl_00127F10, desc, play);
    if (lbl_00BD4C00 == 13)
        AudioReplaceBank(lbl_00127F20, lbl_00127F18, play);
    else
        AudioReplaceBank(lbl_00127F30, lbl_00127F28, play);
    if (!bgload) {
        while (AudioStillLoading(1))
            DefunctThreads(-1);
    }
}

#pragma optimize("a", on)
void BGMusicStart(void)
{
    int idx = (lbl_00BD4C00 << 8) | (lbl_00BD4BC0 & 0xFF);

    while (AudioStillPlaying(1))
        DefunctThreads(-1);
    audio_stop_all();
    audio_select_state = 0;
    AudioLoadStage(level_data->audio->bank, 0);
    lbl_00127E04 = idx;
    BGMusicCurVol = lbl_001186AC;
    lbl_00127E08 = 0;
    BGMusicLowerTime = 0;
    lbl_00BD4AD0 = 0;
    lbl_00BD4884 = 0;
    ricochet_time = 0;
    lbl_00BED980 = 0;
    BGPlayStream();
    AudioWorldInit();
}

#pragma optimize("a", off)

void BGMusicStop(void)
{
    if (lbl_00127E04 >= 0)
        AudioStreamStop();
    lbl_00127E08 = lbl_00127E04 = -1;
}

void BGMusicUpdate(void)
{
    int vol;
    int diff;

    if (AudioEnabled() && lbl_00127E04 >= 0) {
        BGPlayStream();
        if (lbl_00BD4884 == 1 && lbl_00BD4AD0 != lbl_00127E08
            && level_data->audio->nareas > 1) {
            vol = BGMusicCurVol;
            if (BGMusicCurVol > 3)
                vol -= 3;
        } else if (Time < BGMusicLowerTime)
            vol = (int)(lbl_001186AC * lbl_00127E0C);
        else
            vol = lbl_001186AC;
        if (vol != BGMusicCurVol) {
            diff = vol - BGMusicCurVol;
            if (diff > 8)
                vol = BGMusicCurVol + 8;
            if (diff < -8)
                vol = BGMusicCurVol - 8;
            BGMusicCurVol = vol;
            AudioStreamSetVolume((int)(vol * level_data->musicvol));
        }
    }
}

void AudioSelect(int state)
{
    if (audio_select_state != state) {
        if (audio_select_state == 0)
            AudioLoadStage(lbl_00127F38, 0);
        switch (state) {
        case 1:
            AudioFX(0xC0000, lbl_001186AC, 1);
            break;
        default:
            AudioSoundKill(0xC0000);
        }
        audio_select_state = state;
    }
}

void MapMusicStart(void)
{
    char c = LevelLetter(0);
    int snd;

    AudioSoundKill(0xC0000);
    if (lbl_00127E04 >= 0)
        AudioStreamStop();
    lbl_00127E04 = -1;
    lbl_00127E08 = -1;
    if (c != 'S' && c != 'L') {
        sprintf(tbuf, lbl_00127F40, c);
        AudioLoadStage(tbuf, 0);
        sprintf(tbuf, lbl_00127F48, LevelLetter(0));
        snd = AudioFindSound(tbuf, -1, 1);
        if (snd >= 0)
            AudioFX(snd, lbl_001186AC, 1);
    }
}

void ShopMusicStart(void)
{
    char c;
    int snd;

    AudioSoundKill(0xC0000);
    if (lbl_00127E04 >= 0)
        AudioStreamStop();
    lbl_00127E04 = -1;
    lbl_00127E08 = -1;
    c = LevelLetter(0);
    if (c >= 'L')
        c = 'A';
    sprintf(tbuf, lbl_00127F54, c);
    AudioLoadStage(tbuf, 0);
    sprintf(tbuf, lbl_00127F5C, c);
    snd = AudioFindSound(tbuf, -1, 1);
    if (snd >= 0)
        AudioFX(snd, lbl_001186AC, 1);
}

void ShopMusicEnd(void)
{
    AudioPriKill(1);
}

void AudioTuneUpdateVol(int vol)
{
    int track = AudioPriExists(1);

    if (track)
        AudioTrackMusicVol(track, vol);
}

void LowerBGMusic(float time, float amt)
{
    BGMusicLowerTime = Time + time;
    if (amt < 0.0)
        lbl_00127E0C = 0.0f;
    else if (amt < 0.2)
        lbl_00127E0C = 0.2f;
    else if (amt > 1.0)
        lbl_00127E0C = 1.0f;
    else
        lbl_00127E0C = amt;
}

int AudioStreamStart(char *desc, int stereo)
{
    sprintf(lbl_00BEDB40, lbl_001281F0, desc);
    strcat(lbl_00BEDB40, lbl_001281F4);
    return AudioStreamPlay((unsigned short)lbl_001186AC, 0, stereo);
}

void do_death_sound(float *pos, int player)
{
    int track;

    if (!AudioSoundExists(0x66))
        AudioLOOP(0x66, pos, 127, 111);
    track = AudioPriExists(111);
    if (track)
        AudioTrackPan(track, AudioAng(pos));
}

void kill_death_sound(void)
{
    AudioSoundKill(0x66);
}

void AudioDeathShatter(float *pos)
{
    AudioSFX(0x67, pos, 224, 13);
}

void AudioDeathLaugh(float *pos)
{
    AudioSFX(0x68, pos, 224, 12);
}

void AudioDeathDies(float *pos)
{
    AudioSFX(0x65, pos, 127, 22);
}

void AudioDeathHurt(float *pos)
{
    if (!AudioSoundExists(0x65))
        AudioSFX(0x65, pos, 127, 22);
}

int DoItemSound(int s, float *pos, float rate, int lowerbg, int *tid, int *track)
{
    int pri;
    int vol;
    int ret;
    int pan;

    if (s < 0)
        return 0;
    vol = (int)(rate * level_data->soundvol * 224.0f);
    if (SumnerActive() || lbl_00134218 || lbl_00BD4C40)
        vol = 16;
    pri = 0x70;
    if (game_mode == 0x4014 || game_mode == 0x400C || lbl_00BD4C18) {
        *tid = 0;
        *track = 0;
        AudioSoundKill(s);
        return 0;
    }
    if (vol < 0)
        vol = 0;
    if (lbl_00BD4C00 == 12 && lbl_00BD4BC0 == 0) {
        vol <<= 2;
        if (vol < 0x40)
            vol = 0x40;
        else if (vol > 0xFF)
            vol = 0xFF;
    }
    if (lowerbg & 2)
        pri = 3;
    ret = 1;
    if (*track && !(*track & AudioFindSoundTracks(s)))
        *track = 0;
    if (!*track) {
        if (!*tid) {
            *tid = AudioLOOP(s, pos, vol, pri);
            ret = 3;
        }
        if (*tid) {
            *track = AudioFindTID(*tid);
            if (*track & (*track - 1))
                FatalErrorf(lbl_001281FC, s, *tid, *track);
            ret = 2;
        }
    }
    if (*track) {
        pan = AudioAng(pos);
        AudioTrackVol(*track, vol);
        AudioTrackPan(*track, pan);
    }
    if (lowerbg & 1)
        LowerBGMusic(0.5f, 1.0 - rate * 0.5);
    return ret;
}

void KillItemSound(int track)
{
    AudioTrackKill(track);
}

void DoTimestopSound(void)
{
    int i;
    int j;
    int track;

    for (i = 0; i < 4; i++) {
        if (players[i].state == 1 && players[i].hourglass_flag)
            goto found;
    }
    if (lbl_00BD4C00 != 12) {
        for (j = 0; j < 4; j++) {
            if (lbl_00BD4CC0[j])
                MBBlitSetHide(lbl_00BD4CC0[j], 1);
        }
    }
    AudioSoundKill(0x53);
    return;
found:
    for (j = 0; j < 4; j++) {
        if (lbl_00BD4CC0[j])
            MBBlitSetHide(lbl_00BD4CC0[j], 0);
    }
    for (j = 0; j < 32; j++) {
        if (players[i].powerups[j].specialflags & 8) {
            modify_sandglass(lbl_00BCDB30, players[i].powerups[j].timeleft);
            break;
        }
    }
    if (!AudioSoundExists(0x53))
        AudioLOOP(0x53, players[i].objgrp.attn_pos, 127, 113);
    track = AudioPriExists(113);
    if (track)
        AudioTrackPan(track, AudioAng(players[i].objgrp.attn_pos));
}

void AudioSecretTimer(int left)
{
    int snd;

    if (left == 0)
        snd = 0x19;
    else
        snd = (left & 1) ? 0x18 : 0x17;
    AudioSFX(snd, 0, 127, 4);
}

void InitNameAudio(void)
{
    int i;
    int j;

    for (i = 0; i < 4; i++) {
        for (j = 0; j < 16; j++) {
            sprintf(tbuf, lbl_0012822C, lbl_00123BD4[i], lbl_00123B60[j]);
            snd_pname1[i][j] = AudioFindSound(tbuf, -1, 1);
            sprintf(tbuf, lbl_00128234, lbl_00123BD4[i], lbl_00123B60[j]);
            snd_pname2[i][j] = AudioFindSound(tbuf, -1, 1);
        }
        snd_pcolor1[i] = -1;
        snd_pcolor2[i] = -1;
    }
    for (i = 0; i < 4; i++) {
        for (j = 0; j < 16; j++) {
            sprintf(tbuf, lbl_0012823C, lbl_00123BD4[i], lbl_00123B60[j]);
            snd_pname1s[i][j] = AudioFindSound(tbuf, -1, 1);
            sprintf(tbuf, lbl_00128248, lbl_00123BD4[i], lbl_00123B60[j]);
            snd_pname2s[i][j] = AudioFindSound(tbuf, -1, 1);
        }
        snd_pcolor1s[i] = -1;
        snd_pcolor2s[i] = -1;
    }
}
