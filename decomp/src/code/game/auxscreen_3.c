/* code\game\auxscreen.c, a run: init_mapscreen, do_mapscreen (0x1B020-0x1B630),
 * the between-levels map screen. */
#include <stdio.h>
#include <string.h>
#include "shared/gauntworld.h"

struct blitinst;

void AudioEndGame(void);
void MapMusicStart(void);
void ShopMusicEnd(void);
void next_world(void);
void ResetModels(int a, int b, int c);
void setup_player_display(int player);
int LoadGauntWorldStart(int wave);
int LoadGauntWorldDone(int a, int b);
struct atreelist;
struct TEXDEF;
int LoadModel(char *name, struct atreelist **atreelist, int dotexmodinit, int preload_model);
struct blitinst *MBOX_NewBlit(char *name, int x, int y);
int MBOX_FindTexture(char *name, struct TEXDEF **tex);
int MBOX_FindTexture_Sub(char *name, struct TEXDEF **tex, int b, int c, int d);
struct blitinst *MBNewBlit(void *node, int texidx, int x, int y, int width, int height);
void MBBlitSetZ(struct blitinst *blit, float z);
void MBBlitSetAlpha(struct blitinst *blit, int alpha);
void MBBlitSetHide(struct blitinst *blit, int hide);
void AllocMBMem(void);
void AudioEnterNextStage(void);
int AudioStillPlaying(int a);
int AudioStillLoading(int a);
void AudioLoadStage(char *desc, int bgload);
void AudioMapDot(void);
void DrawGlowText(int x, int y, float scale, char *text);

extern int game_wave;
extern int game_mode;
extern int vb_elapsed;
extern int paused;
extern int screenblitxy[][2];

/* The file's .bss (src/bss/code/game/auxscreen.c). */
extern int mapmodel;
extern int maploaddone;
extern int maploaddelay;
extern int maptime;
extern int maptimeleft;
extern struct blitinst *map_glow_blit;
extern int map_glow_timer;
extern int map2_alpha;
extern struct blitinst *mapblit[4];
extern struct blitinst *mapblit2[4];
extern struct blitinst *map_dash_blit[8];
extern char tbuf_00134138[0x40];

/* The file's .data: mapglow_fade, mapglow_fade_hold, mapglow_tottime,
 * map2_tottime, then the format strings. */
extern int lbl_00118B3C;
extern int lbl_00118B40;
extern int lbl_00118B44;
extern int lbl_00118B48;
extern char lbl_00118B50[];
extern char lbl_00118B60[];
extern char lbl_00118B6C[];
extern char lbl_00118B7C[];
extern char lbl_00118B90[];
extern char lbl_00118B98[];
extern char lbl_00118BA0[];
extern char lbl_00118BAC[];
#define mapglow_fade lbl_00118B3C
#define mapglow_fade_hold lbl_00118B40
#define mapglow_tottime lbl_00118B44
#define map2_tottime lbl_00118B48

/* level_data->mapdata (0x68 on the disc): the glow position, then the eight dash positions. */
struct mapdots {
    float glow[2];
    float dash[8][2];
};

#define LEVEL_NAME (level_data->name)
#define LEVEL_DOTS ((struct mapdots *)level_data->mapdata)

int init_mapscreen(int time, int comeback)
{
    int model;
    int i;
    int wave;
    struct mapdots *dots;

    AudioEndGame();
    MapMusicStart();
    next_world();
    wave = game_wave;
    game_mode = 0x400F;
    ResetModels(-2, 1, -1);
    for (i = 0; i < 4; i++)
        setup_player_display(i);
    model = LoadGauntWorldStart(wave);
    if (!comeback && LEVEL_DOTS) {
        sprintf(tbuf_00134138, lbl_00118B50, LEVEL_NAME);
        mapmodel = LoadModel(tbuf_00134138, 0, 0, -1);
        for (i = 0; i < 4; i++) {
            sprintf(tbuf_00134138, lbl_00118B60, LEVEL_NAME, i);
            mapblit[i] = MBOX_NewBlit(tbuf_00134138, screenblitxy[i][0], screenblitxy[i][1]);
            MBBlitSetZ(mapblit[i], 64100.0f);
            sprintf(tbuf_00134138, lbl_00118B6C, LEVEL_NAME, i);
            mapblit2[i] = MBOX_NewBlit(tbuf_00134138, screenblitxy[i][0], screenblitxy[i][1]);
            MBBlitSetZ(mapblit2[i], 63950.0f);
            MBBlitSetAlpha(mapblit2[i], 0xFF);
        }
    } else {
        i = MBOX_FindTexture(lbl_00118B7C, 0);
        mapblit[0] = MBNewBlit(0, i, 0, 0, 0x200, 0x140);
        MBBlitSetZ(mapblit[0], 64100.0f);
        mapblit[1] = mapblit[2] = mapblit[3] = 0;
        mapblit2[0] = mapblit2[1] = mapblit2[2] = mapblit2[3] = 0;
    }
    maptimeleft = time;
    dots = LEVEL_DOTS;
    maptime = 0;
    maploaddelay = 2;
    maploaddone = 0;
    map_glow_blit = 0;
    map_glow_timer = 0;
    map2_alpha = 0;
    if (!comeback && dots && dots->glow[0] >= 0.0f) {
        sprintf(tbuf_00134138, lbl_00118B90, LEVEL_NAME);
        strcat(tbuf_00134138, lbl_00118B98);
        map_glow_blit = MBOX_NewBlit(tbuf_00134138, (int)dots->glow[0], (int)dots->glow[1]);
        if (map_glow_blit)
            MBBlitSetHide(map_glow_blit, 1);
        MBBlitSetAlpha(map_glow_blit, 0xFF);
        MBBlitSetZ(map_glow_blit, 64080.0f);
    }
    memset(map_dash_blit, 0, sizeof(map_dash_blit));
    AllocMBMem();
    return model;
}

int do_mapscreen(int comeback)
{
    int done = 1;
    int i;
    int t;
    int tex;
    int a;
    int fade;
    float *pos;
    struct mapdots *dots;

    switch (maploaddone) {
    case 0:
        if (!comeback)
            AudioEnterNextStage();
        maploaddone++;
        break;
    case 1:
        if (maploaddelay)
            maploaddelay--;
        else if (LoadGauntWorldDone(1, 0))
            maploaddone++;
        break;
    case 2:
        if (!AudioStillPlaying(10))
            maploaddone++;
        break;
    case 3:
        AudioLoadStage(level_data->audio->bank, 1);
        maploaddone++;
        break;
    case 4:
        if (!AudioStillLoading(10))
            maploaddone++;
        break;
    default:
        maploaddone = 99;
        break;
    }
    maptime += vb_elapsed;
    if (!comeback && LEVEL_DOTS) {
        for (i = 0, t = 0; i < 8; i++, t += 30) {
            dots = LEVEL_DOTS;
            if (!dots || !(pos = dots->dash[i]) || pos[0] < 0.0f) {
                i = 8;
                break;
            }
            if (!map_dash_blit[i]) {
                if (maptime <= t)
                    break;
                sprintf(tbuf_00134138, lbl_00118BA0, LEVEL_NAME, i + 1);
                tex = MBOX_FindTexture_Sub(tbuf_00134138, 0, mapmodel, mapmodel, 1);
                map_dash_blit[i] = MBNewBlit(0, tex, (int)pos[0], (int)pos[1], -1, -1);
                MBBlitSetZ(map_dash_blit[i], 64060.0f);
                AudioMapDot();
            }
        }
        if (map_glow_blit && i == 8) {
            map_glow_timer += vb_elapsed;
            if (map_glow_timer > mapglow_tottime) {
                a = map_glow_timer - mapglow_tottime;
                if (a < map2_tottime)
                    done = 0;
                map2_alpha = a << 2;
                if (map2_alpha < 0)
                    map2_alpha = 0;
                else if (map2_alpha > 0xFF)
                    map2_alpha = 0xFF;
                MBBlitSetAlpha(map_glow_blit, map2_alpha);
                for (i = 0; i < 4; i++)
                    MBBlitSetAlpha(mapblit2[i], 0xFF - map2_alpha);
                if (map2_alpha == 0xFF)
                    DrawGlowText(0x154, 0x140, 1.0f, lbl_00118BAC);
                else
                    maptimeleft = 60;
            } else {
                fade = mapglow_fade;
                a = map_glow_timer % (fade * 2 + mapglow_fade_hold);
                if (a > fade * 2)
                    a = 0;
                else if (a > fade)
                    a = fade * 2 - a;
                a = (a * 0xFF + fade - 1) / fade;
                if (a < 4)
                    a = 4;
                else if (a > 0xFA)
                    a = 0xFA;
                MBBlitSetHide(map_glow_blit, 0);
                MBBlitSetAlpha(map_glow_blit, 0xFF - a);
                maptimeleft = 60;
            }
        } else
            maptimeleft = 60;
    }
    maptimeleft -= vb_elapsed;
    if (!paused && maploaddone == 99 && done && maptimeleft <= 0) {
        ShopMusicEnd();
        return 1;
    }
    return 0;
}
