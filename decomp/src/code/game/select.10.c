/* code\game\select.c: init_player_select (0x78CE0-0x78FA0), setting up the
 * player select screen: the players' states, the help, targets and
 * camera, and each player's select-screen blits.
 *
 * A non-matching unit (nonmatching.txt): the same instructions, but cl 9466
 * orders the second loop's pointer increments and set-up differently.
 * setup_tex (0x75210) takes pnum in eax and mbflags in edi; cl gives it
 * that convention only with its body here, so this unit carries a copy as
 * a static (objfix drops it: it lies outside the unit). */
#include <stdarg.h>
#include <stddef.h>
#include "shared/player.h"
#include "shared/gamedefs.h"

struct blitinst;
struct mbnode;

struct chr_select_blits {
    struct blitinst *blit;                       /* 0x0 */
    int state;                                   /* 0x4 */
    int timer;                                   /* 0x8 */
};

struct sel_pos {
    int x;
    int y;
    int z;
};

void BGMusicStop(void);
int sceGsSyncV(void);
void TowerSetStartPos(void);
void PlayersRestoreHealth(void);
void inactivate_player(int player);
void player_store_in_save(struct player *pp);
void remove_player_geo(int player);
void InitHelp(void);
void init_targets(void);
void AudioStopAll(void);
void InitErrors(int errline, int max_scroll_err);
void LoadTowerAndSelect(void);
void InitCamera(int a);
int check_active_players(void);
struct blitinst *MBNewBlit(struct mbnode *node, int texidx, int x, int y, int width, int height);
void MBBlitSetHide(struct blitinst *blit, int hide);
void MBBlitSetZ(struct blitinst *blit, float z);
void MBBlitSetPos(struct blitinst *blit, int x, int y, float z);
void update_class_spec(int num);
void AllocMBMem(void);
int vsprintf(char *buf, const char *fmt, va_list args);
int MBOX_FindTexture_Err(char *name, void *tex, int err);
int MBBlitSetTex(struct blitinst *blit, int texidx, int texadd);
void MBBlitSetSize(struct blitinst *blit, int width, int height);
void MBBlitSetFlags(struct blitinst *blit, int mask, int flags);
void MBBlitSetAlpha(struct blitinst *blit, unsigned int alpha);
void MBBlitSetColor4(struct blitinst *blit, unsigned int c0, unsigned int c1,
                     unsigned int c2, unsigned int c3);

extern struct player players[4];
extern struct chr_select_blits sel_bg[4][11];
extern struct sel_pos sel_bg_pos[11];
extern int sel_xpos[4];
extern int save_file_size;
extern int game_mode;
extern int game_wave;
extern int paused;
extern int skip_wave;
extern int auto_exit_timer;
extern int recorded_wave;
extern int active_players;
extern int psel_abort_req;
extern int psel_done;
extern int psel_save_delay;
extern int psel_load_audio;
extern int selchar_voice;
extern int entini_timer;
extern int entini_flag;
extern int entpass_timer;
extern int entpass_flag;
extern int timer_started;
extern int lbl_00BCD840;
extern int lbl_00BB2F90;                         /* prev_world */
#define lbl_00BD4D4C (Options.skip)  /* Options.skip (0xBD4D4C); bit 0: no select screen art */
extern char lbl_00125BAC[], lbl_00125BB8[], lbl_00125BC4[], lbl_00125BD0[];

/* 0x75210, asm; a copy of select.5.c's draft for its register arguments. */
static void setup_tex(int pnum, int idx, int mbflags, int hide, char *fmt, ...)
{
    char desc[0x20];
    int tex;
    va_list ap;

    va_start(ap, fmt);
    vsprintf(desc, fmt, ap);
    va_end(ap);
    tex = MBOX_FindTexture_Err(desc, 0, 1);
    MBBlitSetTex(sel_bg[pnum][idx].blit, tex, 0);
    MBBlitSetHide(sel_bg[pnum][idx].blit, hide);
    MBBlitSetSize(sel_bg[pnum][idx].blit, -1, -1);
    MBBlitSetFlags(sel_bg[pnum][idx].blit, -1, mbflags);
    MBBlitSetAlpha(sel_bg[pnum][idx].blit, 0);
    if (mbflags & 0x4000)
        MBBlitSetColor4(sel_bg[pnum][idx].blit, 0x80808080, 0x80808080,
                        0x80808080, 0x80808080);
}

void init_player_select(int fromtower)
{
    int i;
    int j;
    struct player *pp;
    int *xp;

    BGMusicStop();
    save_file_size = sceGsSyncV();
    game_mode = 0x400B;
    paused = 0;
    skip_wave = 0;
    auto_exit_timer = 0;
    recorded_wave = -1;
    lbl_00BCD840 = 0;
    psel_abort_req = 0;
    psel_done = 0;
    psel_save_delay = 0;
    if (fromtower == 1) {
        TowerSetStartPos();
        PlayersRestoreHealth();
    }
    for (i = 0, pp = players; i < 4; i++, pp++) {
        if (!(active_players & (1 << i)))
            inactivate_player(i);
        pp->index = i;
        if (pp->state == 4)
            pp->state = 1;
        if (fromtower == 2 && pp->state == 5) {
            pp->state = 2;
            pp->mstate = 1;
        } else if (pp->state == 1) {
            pp->state = 3;
            player_store_in_save(pp);
            remove_player_geo(i);
        }
    }
    if (!fromtower)
        InitHelp();
    lbl_00BB2F90 = 0;
    init_targets();
    psel_load_audio = 0;
    if (fromtower) {
        AudioStopAll();
        psel_load_audio = 4;
    }
    InitErrors(2, -1);
    LoadTowerAndSelect();
    InitCamera(0);
    check_active_players();
    for (i = 0, xp = sel_xpos, pp = players; (intptr_t)xp < (intptr_t)(sel_xpos + 4); i++, xp++, pp++) {
        for (j = 0; j < 11; j++) {
            sel_bg[i][j].blit = MBNewBlit(0, 0, sel_bg_pos[j].x + *xp,
                                          sel_bg_pos[j].y, -1, -1);
            MBBlitSetHide(sel_bg[i][j].blit, 1);
            MBBlitSetZ(sel_bg[i][j].blit, (float)sel_bg_pos[j].z);
            sel_bg[i][j].state = 0;
        }
        pp->next_level = game_wave;
        if (!(lbl_00BD4D4C & 1)) {
            setup_tex(i, 0, 0, 0, lbl_00125BAC, i + 1);
            setup_tex(i, 1, 0, 0, lbl_00125BB8, i + 1);
            setup_tex(i, 9, 0x4000, 0, lbl_00125BC4);
            setup_tex(i, 10, 0x4000, 0, lbl_00125BD0);
            update_class_spec(i);
        }
        MBBlitSetPos(sel_bg[i][9].blit, *xp + sel_bg_pos[9].x, sel_bg_pos[9].y,
                     (float)sel_bg_pos[9].z);
        MBBlitSetPos(sel_bg[i][10].blit, *xp + sel_bg_pos[10].x, sel_bg_pos[10].y,
                     (float)sel_bg_pos[10].z);
    }
    if (!(lbl_00BD4D4C & 1)) {
        selchar_voice = 0;
        entini_timer = 0;
        entini_flag = 0;
        entpass_timer = 0;
        entpass_flag = 0;
    }
    timer_started = 0;
    AllocMBMem();
}
