/* code\game\gamedefs.c: game options and player counts. Types from
 * shell3D.pdb. */
#ifndef SHARED_GAMEDEFS_H
#define SHARED_GAMEDEFS_H

typedef struct OPTIONS {
    int no_damage;   /* 0x00 */
    int unlimited;   /* 0x04 */
    int gen_active;  /* 0x08 */
    int players;     /* 0x0C */
    int items;       /* 0x10 */
    int showcam;     /* 0x14 */
    int fly;         /* 0x18 */
    int showfps;     /* 0x1C */
    int showpos;     /* 0x20 */
    int startwave;   /* 0x24 */
    int testai;      /* 0x28 */
    int skip;        /* 0x2C */
} OPTIONS;

extern OPTIONS Options;
extern int NumActivePlayers;
extern int NumLivePlayers;
extern int NumInGamePlayers;
extern int NumVirtualPlayers;
extern int game_mode;

void default_options(void);
void load_options(void);
void save_options(void);
void SetNumPlayers(int nplayers, int gameplayers, int liveplayers);

#endif
