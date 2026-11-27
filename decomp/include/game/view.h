/* code\game\view.c: the debug viewer's globals and helpers used by more
 * than one of its units. */
#ifndef GAME_VIEW_H
#define GAME_VIEW_H

struct mbnode;
struct blitinst;
struct polyinst;
struct TEXDEF;

extern int MenuSelect;
extern int MenuActive;
extern int MenuPrev;
extern int TexWhite;
extern int texwhiteon;
extern int bgcolor;
extern int mbmodels;
extern int whichobject[16];
extern int whichtex[16];
extern int whichatree[24];
extern int whichseq[24];
extern int whichmodel;
extern struct mbnode *objnode;
extern int worldloaded;
extern int inputdelay;
extern int nextdelay;
extern unsigned int view_levels[4];
extern struct blitinst *view_blit;
extern struct blitinst *view_bgblit;
extern struct blitinst *view_mipblits[8];
extern struct polyinst *view_polys[8];
extern float objstartpos[3];
extern float objpos[3];
extern float objpyr[3];
/* PDB MENU: a top menu item, its name and the sub-menu it runs (returns 1
 * to go back to the top menu, 2 to leave the viewer). */
struct MENU {
    char desc[8];
    int (*func)(void);
};

extern struct MENU lbl_0012BB8C[5]; /* Menu, the top menu */
extern char lbl_0012BBD0[];         /* the white texture's name */

void xyechofc(int color, int x, int y, const char *fmt, ...);
int MBOX_FindTexture(char *name, struct TEXDEF **tex);
void BGMusicStop(void);
void AudioStopAll(void);
void text_clear(void);
void MBTreeInit(void);
void DebugCamInit(void);

void MenuGetModelInfo(void);

#endif
