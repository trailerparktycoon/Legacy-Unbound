/* code\game\player.c, sixth part: 0x646F0-0x64980 (_PlayerModel to
 * _init_players). GetMaxPlayerModelSize is a static with no arguments;
 * symbols_manual.txt names it by its COFF name. */
#include "game/player.h"

extern int lbl_00136A5C;                         /* model sizes set */
extern char lbl_00136A0C[];                      /* name buffer */
extern char lbl_001243E8[];
extern char lbl_00124404[];

int sprintf(char *buf, const char *fmt, ...);
void *memset(void *dst, int c, unsigned int n);
void AudioEndGame(char *fmt, ...);
int BytesFree(void);
void *AllocMem(int amount);
int MBOX_AllocModelMem(int geosize, int texsize, char *desc);

int PlayerModel(int num)
{
    return lbl_00BCDA00[num].model;
}

static void GetMaxPlayerModelSize(void)
{
    int i;

    if (lbl_00136A5C)
        return;
    for (i = 0; i < 4; i++) {
        lbl_00BCDA00[i].geosize = 0xB800;
        lbl_00BCDA00[i].animsize = 0x4D800;
        lbl_00BCDA00[i].texsize = 0x10400;
        lbl_00BCDA00[i].anim2size = 0x1000;
        lbl_00BCDA00[i].geo2size = 0x2BC00;
        lbl_00BCDA00[i].anim3size = 0xC000;
        lbl_00BCDA00[i].tex2size = 0x25000;
    }
    for (i = 1; i < 4; i++) {
        if (lbl_00BCDA00[i].geosize > lbl_00BCDA00[0].geosize)
            lbl_00BCDA00[0].geosize = lbl_00BCDA00[i].geosize;
        if (lbl_00BCDA00[i].animsize > lbl_00BCDA00[0].animsize)
            lbl_00BCDA00[0].animsize = lbl_00BCDA00[i].animsize;
        if (lbl_00BCDA00[i].texsize > lbl_00BCDA00[0].texsize)
            lbl_00BCDA00[0].texsize = lbl_00BCDA00[i].texsize;
        if (lbl_00BCDA00[i].anim2size > lbl_00BCDA00[0].anim2size)
            lbl_00BCDA00[0].anim2size = lbl_00BCDA00[i].anim2size;
        if (lbl_00BCDA00[i].geo2size > lbl_00BCDA00[0].geo2size)
            lbl_00BCDA00[0].geo2size = lbl_00BCDA00[i].geo2size;
        if (lbl_00BCDA00[i].anim3size > lbl_00BCDA00[0].anim3size)
            lbl_00BCDA00[0].anim3size = lbl_00BCDA00[i].anim3size;
        if (lbl_00BCDA00[i].tex2size > lbl_00BCDA00[0].tex2size)
            lbl_00BCDA00[0].tex2size = lbl_00BCDA00[i].tex2size;
    }
    for (i = 1; i < 4; i++) {
        lbl_00BCDA00[i].geosize = lbl_00BCDA00[0].geosize;
        lbl_00BCDA00[i].animsize = lbl_00BCDA00[0].animsize;
        lbl_00BCDA00[i].texsize = lbl_00BCDA00[0].texsize;
        lbl_00BCDA00[i].anim2size = lbl_00BCDA00[0].anim2size;
        lbl_00BCDA00[i].geo2size = lbl_00BCDA00[0].geo2size;
        lbl_00BCDA00[i].anim3size = lbl_00BCDA00[0].anim3size;
        lbl_00BCDA00[i].tex2size = lbl_00BCDA00[0].tex2size;
    }
    lbl_00136A5C = 1;
}

void setup_player_models(void)
{
    int i;
    int model;

    GetMaxPlayerModelSize();
    for (i = 0; i < 4; i++) {
        AudioEndGame(lbl_001243E8, i, BytesFree());
        sprintf(lbl_00136A0C, lbl_00124404, i);
        model = MBOX_AllocModelMem(lbl_00BCDA00[i].geosize, lbl_00BCDA00[i].texsize,
                                   lbl_00136A0C);
        lbl_00BCDA00[i].type = -1;
        lbl_00BCDA00[i].hidden = 0;
        lbl_00BCDA00[i].model = model;
        lbl_00BCDA00[i].animmem = AllocMem(lbl_00BCDA00[i].animsize);
        lbl_00BCDA00[i].atree = -1;
        lbl_00BCDA00[i].anim2mem = AllocMem(lbl_00BCDA00[i].anim2size);
        lbl_00BCDA00[i].atree2 = -1;
        lbl_00BCDA00[i].model2 = MBOX_AllocModelMem(lbl_00BCDA00[i].geo2size,
                                                    lbl_00BCDA00[i].tex2size,
                                                    lbl_00136A0C);
        lbl_00BCDA00[i].anim3mem = AllocMem(lbl_00BCDA00[i].anim3size);
        lbl_00BCDA00[i].atree3 = -1;
    }
}

void init_players(void)
{
    int i;

    for (i = 0; i < 4; i++) {
        memset(&players[i], 0, sizeof(struct player));
        players[i].plyr_color = i;
        players[i].index = i;
    }
}
