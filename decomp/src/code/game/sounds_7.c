/* code\game\sounds.c, seventh unit: AudioWorldInit (0x81B90-0x81CC0),
 * the elevator sounds; see sounds_3.c. BGPlayStream after it is parked
 * (block order), and sounds_8.c goes on from AudioLoadStage. The strings
 * are literals of this file in its initialised .data, still asm, so they
 * are referred to by address. */
#include "game/sounds.h"

int sprintf(char *buf, const char *fmt, ...);
char LevelLetter(int testok);
int AudioFindSound(char *name, int len, int warn);

extern char lbl_00127E10[6][8];     /* elev_desc (PDB file static) */
extern char lbl_00127E40[];         /* "S_%sROTATE" */
extern char lbl_00127E4C[];         /* "S_ELV%s%cB" */
extern char lbl_00127E58[];         /* "S_ELV%s%c" */
extern char lbl_00127E64[];         /* "S_%sSTOP" */
extern char lbl_00127E70[];         /* "S_ELV%sSTP%cB" */
extern char lbl_00127E80[];         /* "S_ELV%sSTP%c" */

/* sounds.c statics, defined in src/bss/code/game/sounds.c for now. */
extern char tbuf[0x40];
extern int elev_sound[6][2];

/* static in the PDB; global while BGMusicStart is in another unit. */
void AudioWorldInit(void)
{
    unsigned int i;
    int found = -1;
    char *desc;

    for (i = 0; i < 6; i++) {
        desc = lbl_00127E10[i];
        if (*desc == '*')
            sprintf(tbuf, lbl_00127E40, desc + 1);
        else if (level_data->bosstype >= 0)
            sprintf(tbuf, lbl_00127E4C, desc, LevelLetter(0));
        else
            sprintf(tbuf, lbl_00127E58, desc, LevelLetter(0));
        elev_sound[i][0] = AudioFindSound(tbuf, -1, 0);
        if (elev_sound[i][0] >= 0) {
            if (*desc == '*')
                sprintf(tbuf, lbl_00127E64, ++desc);
            else if (level_data->bosstype >= 0)
                sprintf(tbuf, lbl_00127E70, desc, LevelLetter(0));
            else
                sprintf(tbuf, lbl_00127E80, desc, LevelLetter(0));
            elev_sound[i][1] = AudioFindSound(tbuf, -1, 0);
            if (found < 0 && elev_sound[i][0] >= 0 && elev_sound[i][1] >= 0)
                found = elev_sound[i][0];
        }
    }
}

