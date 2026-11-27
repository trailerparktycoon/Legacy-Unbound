/* code\game\sounds.c, BGPlayStream (0x81CC0-0x81F30); see sounds_3.c. The
 * strings are literals of the file's initialised .data, still asm, so they
 * are referred to by address. */
#include <string.h>
#include "game/sounds.h"

int sprintf(char *buf, const char *fmt, ...);
int stream_playing(void);
void set_stream_playing(int yes);
int FileExists(char *dir, char *name);
int AudioStreamPlay(unsigned short volume, int loop, int mode);
void AudioStreamStop(void);
void AudioEndGame(char *fmt, ...);

extern int lbl_00127E08;            /* BGMusicArea */
extern char lbl_00127E90[16];       /* BGPlayStream's letter: "abcdefghijk" */
extern int lbl_00BD4884;
extern int lbl_00BD4AD0;            /* wanted music area */
extern int lbl_00BED370;
extern int lbl_00BED374;
extern int lbl_00BED980;            /* stream part */
extern int lbl_00BEDA94;
extern char lbl_00BEDB40[];         /* stream file name */

extern char lbl_00127EA0[];         /* "%s" */
extern char lbl_00127EA4[];         /* "%s%c" */
extern char lbl_00127EAC[];         /* "%s_%d" */
extern char lbl_00127EB4[];         /* ".ads" */
extern char lbl_00127EBC[];         /* "streams" */
extern char lbl_00127EC4[];         /* "Audio stream does not exist: %s" */
extern char lbl_00127EE4[];         /* "%s" */
extern char lbl_00127EE8[];         /* "Audio stream won't play: %s" */

extern char tbuf[0x40];
extern int BGMusicCurVol;

void BGPlayStream(void)
{
    char name[16];
    int loop = 0;
    int area;
    int stereo;
    int vol;

    if (stream_playing()) {
        if (lbl_00BD4AD0 == lbl_00127E08)
            return;
        if (lbl_00BD4884 < 1)
            return;
        if (lbl_00BD4884 < 2 && BGMusicCurVol > 3)
            return;
        if (level_data->audio->nareas <= 1) {
            lbl_00BD4AD0 = 0;
            lbl_00BD4884 = 0;
            return;
        }
    }
    if (level_data->audio == 0)
        return;
    if (lbl_00BEDA94 != 0)
        return;
    area = lbl_00BD4AD0;
    if (area < 0)
        area = 0;
    if (area >= level_data->audio->nareas)
        area = level_data->audio->nareas - 1;
    if (area != lbl_00127E08) {
        lbl_00BED980 = 0;
        lbl_00BED374 = 0;
    } else if (lbl_00BED980 == lbl_00BED370)
        lbl_00BED374++;
    else
        lbl_00BED374 = 0;
    lbl_00127E08 = area;
    lbl_00BED370 = lbl_00BED980;
    stereo = level_data->audio->stereo;
    if (level_data->audio->nareas == 1)
        sprintf(name, lbl_00127EA0, level_data->audio->stream);
    else
        sprintf(name, lbl_00127EA4, level_data->audio->stream, lbl_00127E90[area]);
    if (level_data->audio->nparts[lbl_00127E08] > 1)
        sprintf(tbuf, lbl_00127EAC, name, lbl_00BED980 + 1);
    else
        strcpy(tbuf, name);
    strcat(tbuf, lbl_00127EB4);
    if (lbl_00BED980 + 1 == level_data->audio->nparts[lbl_00127E08]) {
        loop = 1;
        if (level_data->audio->nareas == 1)
            loop = 2;
    }
    if (!FileExists(lbl_00127EBC, tbuf)) {
        AudioEndGame(lbl_00127EC4, tbuf);
    } else {
        sprintf(lbl_00BEDB40, lbl_00127EE4, tbuf);
        lbl_00BD4884 = 0;
        vol = (int)(BGMusicCurVol * level_data->musicvol);
        if (AudioStreamPlay(vol, loop, stereo) >= 0)
            return;
        AudioEndGame(lbl_00127EE8, tbuf);
    }
    AudioStreamStop();
    if (loop) {
        set_stream_playing(1);
    } else {
        lbl_00BED980++;
        set_stream_playing(0);
    }
}
