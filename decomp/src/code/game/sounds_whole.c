/* code\game\sounds.c, the part of the object that the register-argument
 * statics AudioWithName and AudioHasItem tie together. Not a unit itself:
 * each unit that includes it keeps only its own range (cc.py drops the
 * functions outside it), and calls to the two statics become externals the
 * asm still defines. AudioWithName and AudioHasItem are written only far
 * enough for cl to give them the original's register arguments. */
#include "game/sounds.h"
#include "shared/gamedefs.h"
#include "shared/player.h"
#include "shared/gdl_static.h"

extern int pantab[5];
extern int audio_select_state;
extern int snd_pcolor1[4];
extern int snd_pcolor2[4];
extern int snd_pcolor1s[4];
extern int snd_pcolor2s[4];
extern int snd_pname1[4][16];
extern int snd_pname2[4][16];
extern int snd_pname1s[4][16];
extern int snd_pname2s[4][16];
extern int lvl_snd[16][9];

/* Speak the player's colour and class name between up to three lines. */
GDL_STATIC void AudioWithName(float max, int before, int player, int after, int after2)
{
    int pan = pantab[player];
    struct player *p = &players[player];
    int alt = p->alttype;
    int color = p->plyr_color;
    int csnd;
    int nsnd;

    if (p->atts.special & 0x400) {
        csnd = -1;
        nsnd = (before == -1) + 0x1002A;
    } else if (audio_select_state) {
        if (before != -1) {
            csnd = snd_pcolor1s[color];
            nsnd = snd_pname1s[color][alt];
        } else {
            csnd = snd_pcolor2s[color];
            nsnd = snd_pname2s[color][alt];
        }
    } else if (before != -1) {
        csnd = snd_pcolor1[color];
        nsnd = snd_pname1[color][alt];
    } else {
        csnd = snd_pcolor2[color];
        nsnd = snd_pname2[color][alt];
    }

    if (before >= 0) {
        if (lbl_00BED368 > 2)
            return;
        if (AudioAnyQueAdd4(1, before, 224, pan, 2, -1.0f, max) == 0.0f)
            return;
        max = -1.0f;
    }
    if (csnd >= 0) {
        if (lbl_00BED368 > 2)
            return;
        if (AudioAnyQueAdd4(1, csnd, 224, pan, 2, -1.0f, max) == 0.0f)
            return;
        max = -1.0f;
    }
    if (nsnd >= 0) {
        if (lbl_00BED368 > 2)
            return;
        if (AudioAnyQueAdd4(1, nsnd, 224, pan, 2, -1.0f, max) == 0.0f)
            return;
        max = -1.0f;
    }
    if (after >= 0) {
        if (lbl_00BED368 > 2)
            return;
        if (AudioAnyQueAdd4(1, after, 224, pan, 2, -1.0f, max) == 0.0f)
            return;
        max = -1.0f;
    }
    if (after2 >= 0) {
        if (lbl_00BED368 > 2)
            return;
        AudioAnyQueAdd4(1, after2, 224, pan, 2, -1.0f, max);
    }
}

static void AudioHasItem(int player, int sound)
{
    float max = 4.0f;

    if (sound == 0x1003D)
        max = 1.0f;
    AudioWithName(max, -1, player, 0x20010, sound);
}

int AudioExp(int player, int type, int lv)
{
    int snd;

    if (lv >= 99)
        snd = 0x1003F;
    else
        snd = lvl_snd[type][lv / 10 - 1];
    AudioWithName(5.0f, -1, player, snd, -1);
    return snd;
}

void AudioHelp(int player, int sound, int sound2)
{
    int pan = pantab[player];

    if (NumActivePlayers <= 1) {
        switch (sound) {
        case 0x1002C:
            AudioWithName(5.0f, -1, player, 0x1002C, sound2);
            break;
        case 0x2000F:
            AudioWithName(5.0f, -1, player, 0x2000F, sound2);
            break;
        case 0x1003D:
        case 0x2002C:
            AudioHasItem(player, sound);
            break;
        default:
            if (lbl_00BED368 <= 2)
                AudioAnyQueAdd4(1, sound, 224, pan, 2, -1.0f, 0.5f);
            break;
        }
    } else {
        switch (sound) {
        case 0x1002C:
            AudioWithName(5.0f, -1, player, 0x1002C, sound2);
            break;
        case 0x2000F:
            AudioWithName(5.0f, -1, player, 0x2000F, sound2);
            break;
        case 0x1003D:
        case 0x20011: case 0x20012: case 0x20013: case 0x20014:
        case 0x20015: case 0x20016: case 0x20017: case 0x20018:
        case 0x20019: case 0x2001A: case 0x2001B: case 0x2001C:
        case 0x2001D: case 0x2001E: case 0x2001F: case 0x20020:
        case 0x20021: case 0x20022: case 0x20023: case 0x20024:
        case 0x20025: case 0x20026: case 0x20027: case 0x20028:
        case 0x2002B: case 0x2002C: case 0x2002D: case 0x2002E:
        case 0x2002F: case 0x20030: case 0x20031:
        case 0x20035: case 0x20036: case 0x20037: case 0x20038:
        case 0x20039: case 0x2003A: case 0x2003B: case 0x2003C:
        case 0x2003D:
            AudioHasItem(player, sound);
            break;
        default:
            if (lbl_00BED368 <= 2)
                AudioAnyQueAdd4(1, sound, 224, pan, 2, -1.0f, 0.5f);
            break;
        }
    }
}

void AudioGainedLevel(int player, int gained)
{
    if (gained > 0)
        AudioWithName(3.0f, -1, player, 0x20010, 0x1003D);
    else if (gained < 0)
        AudioWithName(3.0f, -1, player, 0x1003E, -1);
}
