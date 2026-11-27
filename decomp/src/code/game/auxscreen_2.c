/* code\game\auxscreen.c, a run: delete_map_blits, init_gamemovie,
 * do_gamemovie (0x1B9A0-0x1BB50), the movie screen. */

struct blitinst;

struct blitinst *MBRemoveBlit(struct blitinst *blit);
void del_player_blits(int p);
void BGMusicStop(void);
void AudioStopAll(void);
void MBOX_ResetUnlockedModels(int level);
void PlayVQMovie(char *name);
int active_player_edge(int mask);

extern int game_mode;
extern unsigned __int64 AuxLevels;
extern int skip_wave;
extern char *level_data;
extern int lbl_00136248;
extern char lbl_00118BB8[]; /* "victory" */
extern char lbl_00118BC0[]; /* "garm" */

/* The file's .bss (src/bss/code/game/auxscreen.c). */
extern int movieactive;
extern int kill_gamemovie;
extern int movietype;
extern struct blitinst *map_glow_blit;
extern struct blitinst *mapblit[4];
extern struct blitinst *mapblit2[4];
extern struct blitinst *map_dash_blit[8];

static void delete_map_blits(void)
{
    int i;
    for (i = 0; i < 4; i++) {
        if (mapblit[i]) {
            MBRemoveBlit(mapblit[i]);
            MBRemoveBlit(mapblit2[i]);
        }
        mapblit[i] = 0;
        mapblit2[i] = 0;
    }
    if (map_glow_blit)
        MBRemoveBlit(map_glow_blit);
    map_glow_blit = 0;
    for (i = 0; i < 8; i++) {
        if (map_dash_blit[i])
            MBRemoveBlit(map_dash_blit[i]);
        map_dash_blit[i] = 0;
    }
    for (i = 0; i < 4; i++)
        del_player_blits(i);
}

/* Each branch clears movieactive itself (one store after the merge): that
 * is what keeps 0 in ebx as the original does. */
int init_gamemovie(int flag)
{
    game_mode = 0x400E;
    movieactive = 0;
    BGMusicStop();
    AudioStopAll();
    MBOX_ResetUnlockedModels(2);
    delete_map_blits();
    movietype = 1;
    if (lbl_00136248 == 0 && (AuxLevels & 0x10) == 0 && skip_wave == 0) {
        if (flag == 0x2C) {
            PlayVQMovie(lbl_00118BB8);
            movietype = 2;
            movieactive = 0;
        } else if (flag == 0x2B) {
            PlayVQMovie(lbl_00118BC0);
            movietype = 2;
            movieactive = 0;
        } else if (level_data[0x34] != 0) {
            PlayVQMovie(level_data + 0x34);
            movieactive = 0;
        }
    }
    kill_gamemovie = 0;
    return movieactive;
}

int do_gamemovie(void)
{
    if (!movieactive)
        return movietype;
    if (active_player_edge(0x2000000) && movietype == 1) {
        kill_gamemovie = 1;
        movieactive = 0;
        return movietype;
    }
    if (kill_gamemovie || movieactive)
        movieactive = 0;
    return movietype;
}
