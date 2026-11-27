/* code\game\sounds.c, sixth unit: AudioWorldExplosion to setup_audio
 * (0x85240-0x856B0); see sounds_3.c. The sound tables are function
 * static locals (PDB) in initialised .data, still asm, so they are
 * referred to by address. */
#include "game/sounds.h"

void audio_init(void);
void InitNameAudio(void);

extern int lbl_00BED088;            /* BossType? (+0x70380) */
extern int lbl_00BEDA90;

extern int lbl_00128858;            /* golwalk (PDB file static) */
extern int lbl_0012885C;            /* golborn */
extern int lbl_00128860;            /* golswing */

/* Static locals "snd" of the functions below (PDB). */
extern int lbl_00129040[14];        /* AudioWorldExplosion */
extern int lbl_00129078[14];        /* AudioWorldHitPlyr */
extern int lbl_001290B0[13];        /* AudioGeneratorDies */
extern int lbl_001290E4[13];        /* AudioGeneratorDamaged */
extern int lbl_00129118[][8];       /* good wizard speech by boss (from 0x22) and line */
extern int lbl_00129278[9];         /* shard speech by world */
extern int lbl_0012929C[9];         /* crystal speech */
extern int lbl_001292C0[3];         /* gargoyle speech */
extern int lbl_001292CC[4];         /* AudioMissedLegend */
extern int lbl_001292DC[4];         /* AudioMissedRune */

/* sounds.c statics, defined in src/bss/code/game/sounds.c for now. */
extern int enemy_idx[0x2D];
extern int missed_idx_00137B6C;     /* AudioMissedLegend's missed_idx */
extern int missed_idx_00137B70;     /* AudioMissedRune's missed_idx */

void AudioWorldExplosion(float *pos)
{
    int snd = lbl_00129040[lbl_00BD4C00];

    if (snd >= 0)
        AudioSFX3(snd, pos, 127, 101);
}

void AudioWorldHitPlyr(float *pos)
{
    int snd = lbl_00129078[lbl_00BD4C00];

    if (snd >= 0)
        AudioSFX3(snd, pos, 127, 100);
}

void AudioGeneratorDies(float *pos, int etype)
{
    int snd = lbl_001290B0[lbl_00BD4C00];

    if (lbl_00BD4C00 == 10 && etype == 0x18)
        snd = 0x2C0025;
    if (lbl_00BED088 < 0 && snd >= 0)
        AudioSFX3(snd, pos, 127, 81);
}

void AudioGeneratorDamaged(float *pos, int etype)
{
    int snd = lbl_001290E4[lbl_00BD4C00];

    if (lbl_00BD4C00 == 10 && etype == 0x18)
        snd = 0x2C0024;
    AudioSFX3(snd, pos, 180, 91);
}

void AudioGoodWizard(int boss, int arg)
{
    int snd = lbl_00129118[boss - 0x22][arg];

    if (snd >= 0)
        AudioAnyQueAdd4(1, snd, 224, 127, 2, -1.0f, 10.0f);
}

void AudioShardSpeech(int wld)
{
    int snd;

    if (wld < 9)
        snd = lbl_00129278[wld];
    else if (wld == 15)
        snd = 0xE00AC;
    else if (wld == 16)
        snd = 0x3000B;
    else
        return;
    if (snd >= 0)
        AudioAnyQueAdd4(1, snd, 224, 127, 2, -1.0f, 10.0f);
}

int AudioCrystalSpeech(int idx)
{
    int snd = lbl_0012929C[idx];

    if (snd >= 0)
        AudioAnyQueAdd4(1, snd, 224, 127, 2, -1.0f, 10.0f);
    return snd;
}

int AudioGargSpeech(int idx)
{
    int snd = lbl_001292C0[idx];

    if (snd >= 0)
        AudioAnyQueAdd4(1, snd, 224, 127, 2, -1.0f, 10.0f);
    return snd;
}

int AudioRuneSpeech(int idx)
{
    int snd = -1;

    switch (idx) {
    case 0:
        snd = 0xE00A4;
        break;
    case 13:
        snd = 0xE00A8;
        break;
    case 36:
        snd = 0xE00A7;
        break;
    case 25:
        snd = 0xE00A5;
        break;
    case 26:
        snd = 0xE00A6;
        break;
    default:
        goto done;
    }
    AudioAnyQueAdd4(1, snd, 224, 127, 2, -1.0f, 10.0f);
done:
    return snd;
}

void AudioTowerFX(int idx)
{
    int snd;

    switch (idx) {
    case 1:
        snd = 0xE00A3;
        break;
    case 2:
        snd = 0x16;
        break;
    case 10:
        snd = 0xE00AA;
        break;
    case 14:
        snd = 0xE00AB;
        break;
    case 21:
        snd = 0xE00A9;
        break;
    default:
        return;
    }
    AudioSFX(snd, 0, 255, 10);
}

void AudioMissedLegend(void)
{
    int snd = lbl_001292CC[missed_idx_00137B6C];

    if (++missed_idx_00137B6C >= 4)
        missed_idx_00137B6C = 0;
    SPEECH(snd, 0.5f);
}

void AudioMissedRune(void)
{
    int snd = lbl_001292DC[missed_idx_00137B70];

    if (++missed_idx_00137B70 >= 4)
        missed_idx_00137B70 = 0;
    SPEECH(snd, 0.5f);
}

void AudioPlaySound(int snd, int vol, float *pos, int distvol)
{
    if (distvol)
        AudioSFX3(snd, pos, vol, 15);
    else
        AudioSFX(snd, pos, vol, 15);
}

void setup_audio(void)
{
    int i;

    lbl_00BEDA90 = 0;
    audio_init();
    InitNameAudio();
    for (i = 0; i < 0x2D; i++)
        enemy_idx[i] = -1;
    lbl_00128858 = -1;
    lbl_0012885C = -1;
    lbl_00128860 = -1;
}
