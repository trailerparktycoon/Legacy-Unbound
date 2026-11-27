/* code\game\select.c, do_player_select (0x77490-0x78C7F), the per-frame
 * player select screen. It calls eleven register-argument statics
 * (useable_class pp in edx; init_blit_fx num, idx, state in eax, edx, ecx;
 * setup_tex pnum in eax, mbflags in edi; set_selected_blit pnum in ecx,
 * seltype in eax; sel_set_choice pidx in ecx, choice in edi;
 * sel_set_inactive pidx in eax, choice in esi; verify_vmu_file_ok pp in
 * ecx, file in edi; and select.4.c's four). cl gives them those
 * conventions only with their bodies in the translation unit, so they are
 * here as drafts; objfix drops them (they lie outside the unit). Their
 * shapes matter beyond their own code: a draft that comes out with other
 * registers shifts cl's temporaries through the rest of do_player_select.
 * Outside the 32-bit cl build, useable_class, init_blit_fx,
 * set_selected_blit, sel_set_choice, sel_set_inactive and verify_vmu_file_ok
 * are prototypes of the matching copies in select_7_whole.c and
 * select_9_whole.c. */
#include <stdarg.h>
#include "shared/player.h"
#include "shared/playercontrol.h"
#include "game/options.h"
#include "game/memcard.h"

struct chr_select_blits {
    struct blitinst *blit;                       /* 0x0 */
    int state;                                   /* 0x4 */
    int timer;                                   /* 0x8 */
};

extern struct chr_select_blits sel_bg[4][11];
extern OPTMENU sel_menus[4];
extern OPTMENU sel_def_menu;
extern OPTMENU_ENTRY sel_yesno_entries[];
extern OPTMENU_ENTRY lbl_00BB34C0[];             /* the memory unit entries */
extern OPTMENU_ENTRY lbl_00BB2FA0[4][9];         /* each player's file entries */
extern int sel_xpos[4];
extern int sel_confirm_y;
extern int psel_abort_req;
extern int psel_done;
extern int psel_load_audio;
extern int psel_save_delay;
extern int save_file_size;
extern int controls_poll_mtap;
extern int active_players;
extern int vb_elapsed;
extern int vb_elapsed_ctl;
extern unsigned __int64 AuxLevels;
extern int LastFinishedWorld;
extern int LastFinishedLevel;
extern int game_mode;
extern char *player_sumner_desc;
extern char lbl_00123B60[17][4];                 /* player_desc_uc */
extern char *lbl_00123BD4[4];                    /* the colour names */
extern char lbl_00125BDC[];
extern char lbl_00126598[], lbl_001265A4[], lbl_001265A8[], lbl_001265B0[];
extern char lbl_001265B8[], lbl_001265C4[], lbl_001265D0[], lbl_001265E0[];
extern char lbl_001265EC[], lbl_001265F8[], lbl_00126604[], lbl_0012660C[];
extern int lbl_00136240;                         /* demo mode */

int vsprintf(char *buf, const char *fmt, va_list args);  /* char * on x86 */
int MBOX_FindTexture_Err(char *name, void *tex, int err);
int MBBlitSetTex(struct blitinst *blit, int texidx, int texadd);
void MBBlitSetHide(struct blitinst *blit, int hide);
void MBBlitSetSize(struct blitinst *blit, int width, int height);
void MBBlitSetFlags(struct blitinst *blit, int mask, int flags);
void MBBlitSetAlpha(struct blitinst *blit, unsigned int alpha);
void MBBlitSetColor4(struct blitinst *blit, unsigned int c0, unsigned int c1,
                     unsigned int c2, unsigned int c3);
#include "game/fontmsg.h"
void DrawGlowText(int x, int y, float scale, char *str);
int other_players_next_level(int me);
void change_player(int num, int alttype);
int set_hidden_player(struct player *pp);
void AudioWelcome(int player, int withname);
void AudioWelcomeBack(int player, int withname);
void AudioSelect(int on);
void AudioCursorSelect(void);
void AudioCursorChar(void);
void AudioBuzzer(void);
int check_active_players(void);
int serve_blits(int num);
void setup_vmu_entries(void);
void setup_sel_menu(int pidx, int mode);
void do_sel_menu(int pidx, int mode);
int setup_file_entries(struct player *pp, int save);
void update_class_spec(int num);
void update_class_attr(int num);
void show_optmenu(OPTMENU *menu);
int do_optmenu(OPTMENU *menu, int input);
void remove_optmenu(OPTMENU *menu);
void start_optmenu_nostack(OPTMENU *menu, int pidx);
void ClearPlayerControl(int player, int mode);
void inactivate_player(int player);
void clear_player(int player, int full);
void new_player(int player);
void LoadPlyrData(int player, int seltype, int flag);
int PlayerLoadSaveFile(int player, int file);
int PlayerWriteSaveFile(int player, int file);
int LoadGauntWorldDone(int a, int b);
void InitGetName(int player);
int DoGetName(int player);
int new_menu_accept(int hc, int startok);
int LoadTowerDone(void);
void EndTower(void);
int init_attract_mode(int mode);
void init_titlescreen(void);
void WritePlayerInfo(int which);

#if defined(_MSC_VER) && defined(_M_IX86)
/* 0x74E70, asm (draft for its register argument). */
static __declspec(noinline) int useable_class(struct player *pp)
{
    if (pp->seltype < 8)
        return 1;
    return (pp->save.class_unlock & (1 << (pp->seltype - 8))) != 0;
}

/* 0x74EA0, asm (draft). */
static __declspec(noinline) void init_blit_fx(int num, int idx, int state)
{
    sel_bg[num][idx].state = state;
    sel_bg[num][idx].timer = 0;
    if (state == 5) {
        MBBlitSetHide(sel_bg[num][idx].blit, 0);
        MBBlitSetAlpha(sel_bg[num][idx].blit, 255);
    }
}
#else
int useable_class(struct player *pp);           /* select_7_whole.c */
void init_blit_fx(int num, int idx, int state);
#endif

/* 0x75210, asm (draft). */
static void setup_tex(int pnum, int idx, int mbflags, int hide, char *fmt, ...)
{
    char desc[0x20];
    int tex;

#if defined(_M_IX86) || defined(__i386__)
    vsprintf(desc, fmt, (char *)(&fmt + 1));
#else
    {
        va_list ap;                              /* aarch64 passes them in registers */

        va_start(ap, fmt);
        vsprintf(desc, fmt, ap);
        va_end(ap);
    }
#endif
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

#if defined(_MSC_VER) && defined(_M_IX86)
/* 0x75340, asm (draft). */
static void set_selected_blit(int pnum, int seltype)
{
    setup_tex(pnum, 2, 0, 0, lbl_00125BDC, lbl_00123B60[seltype & 7]);
    MBBlitSetSize(sel_bg[pnum][2].blit, -1, 320);
}
#else
void set_selected_blit(int pnum, int seltype);  /* select_7_whole.c */
#endif

#if defined(_MSC_VER) && defined(_M_IX86)
/* 0x75BF0, asm (draft). */
static void sel_set_choice(int pidx, int choice)
{
    OPTMENU_ENTRY *e;
    int n;
    int idx = -1;

    for (n = 0; (e = &sel_menus[pidx].entries[n])->desc; n++) {
        if (e->arg == choice && e->sel >= 0) {
            idx = n;
            break;
        }
    }
    if (idx >= 0)
        sel_menus[pidx].choice = idx;
}
#else
void sel_set_choice(int pidx, int choice);      /* select_9_whole.c */
#endif

#if defined(_MSC_VER) && defined(_M_IX86)
/* 0x75C40, asm (draft). */
static void sel_set_inactive(int pidx, int choice)
{
    int n;

    for (n = 0; sel_menus[pidx].entries[n].desc; n++) {
        if (sel_menus[pidx].entries[n].arg == choice &&
            sel_menus[pidx].entries[n].sel >= 0)
            sel_menus[pidx].entries[n].sel = -1;
    }
}
#else
void sel_set_inactive(int pidx, int choice);    /* select_9_whole.c */
#endif

#if defined(_MSC_VER) && defined(_M_IX86)
/* 0x75F50, asm (draft). */
static int verify_vmu_file_ok(struct player *pp, int file)
{
    int i;
    int port = pp->port;
    int slot = pp->slot;
    struct player *p;

    for (i = 0; i < 4; i++) {
        p = &players[i];
        if (p != pp && p->state && p->port == port && p->slot == slot &&
            p->save_file == file)
            return 0;
    }
    return 1;
}
#else
int verify_vmu_file_ok(struct player *pp, int file); /* select_9_whole.c */
#endif

/* 0x77290-0x7748F: select.4.c (drafts here for their conventions). */
static void player_selected(int pidx, int alttype)
{
    struct player *pp = &players[pidx];
    char *hidden;
    int withname;

    pp->state = 3;
    pp->next_level = other_players_next_level(pidx);
    hidden = pp->hidden;
    change_player(pidx, alttype);
    pp->hidden = hidden;
    setup_tex(pidx, 2, 0, 0, lbl_00125BDC, lbl_00123B60[alttype & 7]);
    MBBlitSetSize(sel_bg[pidx][2].blit, -1, 320);
    withname = pp->hidden == 0;
    if (pp->exp == 0)
        AudioWelcome(pidx, withname);
    else
        AudioWelcomeBack(pidx, withname);
}

static int LimitSeltype(struct player *pp, int seltype, int dsel)
{
    if (lbl_00136240) {
        if (seltype < 4)
            return 7;
        if (seltype > 7)
            return 4;
        return seltype;
    }
    for (;;) {
        if (seltype > 16)
            seltype = 0;
        else if (seltype < 0)
            seltype = 16;
        if (seltype != 16 || (pp->save.class_unlock & 0x100))
            return seltype;
        seltype += dsel;
    }
}

static int vmu_formating(struct player *p1)
{
    int i;
    struct player *p;

    for (i = 0; i < 4; i++) {
        p = &players[i];
        if (p->state != 2 || p1 == p)
            continue;
        if (p->port != p1->port || p->slot != p1->slot)
            continue;
        switch (p->mstate) {
        case 6:
        case 11:
        case 12:
            return 1;
        }
    }
    return 0;
}

static __inline void set_blit_state(int i, int k, int s)
{
    sel_bg[i][k].state = s;
    sel_bg[i][k].timer = 0;
}

static void init_player_change(struct player *pp)
{
    if (set_hidden_player(pp)) {
        int i = pp->index;

        player_selected(i, pp->alttype);
        sel_bg[i][2].state = 5;
        sel_bg[i][2].timer = 0;
        MBBlitSetHide(sel_bg[i][2].blit, 0);
        MBBlitSetAlpha(sel_bg[i][2].blit, 255);
        set_blit_state(i, 3, 7);
        set_blit_state(i, 6, 1);
        set_blit_state(i, 5, 1);
    } else {
        pp->seltype = LimitSeltype(pp, pp->alttype, 0);
        pp->mstate = 4;
    }
}

/* The yes/no box several menu states open. */
#define START_YESNO(i)                                                   \
    do {                                                                 \
        ClearPlayerControl(i, 2);                                        \
        sel_menus[i] = sel_def_menu;                                     \
        sel_menus[i].x -= sel_xpos[i];                                   \
        sel_menus[i].mode = 15;                                          \
        sel_menus[i].entries = sel_yesno_entries;                        \
        sel_menus[i].choice = 1;                                         \
        sel_menus[i].y = sel_confirm_y + 64;                             \
        start_optmenu_nostack(&sel_menus[i], i);                         \
    } while (0)

int do_player_select(void)
{
    int done;
    int fxactive;
    int color;
    int seltype;
    int dsel;
    int i;
    int j;
    int n;
    int ret;
    int ok;
    int changed;
    int withname;
    int selecting;
    char *colorstr;
    struct player *pp;
    OPTMENU *menu;

    done = 1;
    fxactive = 0;
    selecting = 0;
    if (psel_load_audio > 0) {
        if (--psel_load_audio == 0)
            AudioSelect(1);
        else
            DrawGlowText(0x154, 0x104, 1.0f, lbl_00126598);
    }
    controls_poll_mtap = 1;
    check_active_players();
    setup_vmu_entries();
    for (i = 0, pp = players; i < 4; i++, pp++) {
        switch (pp->state) {
        case 3:
            selecting = 1;
            break;
        case 2:
            done = 0;
            selecting = 1;
            break;
        }
    }
    if (active_players == 0)
        psel_abort_req = 1;
    if (selecting) {
        for (i = 0; i < 4; i++) {
            if (serve_blits(i))
                fxactive |= 1 << i;
        }
        if (fxactive)
            done = 0;
    } else {
        for (i = 0; i <= 3; i++) {
            for (j = 0; j < 11; j++) {
                if (sel_bg[i][j].blit) {
                    MBBlitSetHide(sel_bg[i][j].blit, 1);
                    sel_bg[i][j].state = 0;
                }
            }
        }
    }
    if (psel_save_delay > 0) {
        psel_save_delay -= vb_elapsed_ctl;
        if (psel_save_delay < 0)
            psel_save_delay = 0;
    }

    for (i = 0, pp = players; i < 4; i++, pp++) {
        color = pp->plyr_color;
        if (psel_load_audio) {
            done = 0;
            continue;
        }
        if (psel_abort_req)
            continue;
        switch (pp->state) {
        case 1:
            break;
        default:
            sel_bg[i][2].state = 1;
            sel_bg[i][2].timer = 0;
            break;
        case 3:
            if (!done && !(fxactive & (1 << i))) {
                n = -64 - sel_xpos[i];
                DrawTextScaled(n, 0x8E, 0, 0xFFFFFF, 1.2f, lbl_001265C4);
                DrawTextScaled(n, 0x9A, 0, 0xFFFFFF, 1.2f, lbl_001265D0);
                DrawTextScaled(n, 0xA6, 0, 0xFFFFFF, 1.2f, lbl_001265E0);
                DrawTextScaled(n, 0xB2, 0, 0xFFFFFF, 1.2f, lbl_001265EC);
                if (PlayerControl[i].edges & 0x40000) {
                    pp->state = 2;
                    pp->mstate = 1;
                    pp->pmstate = 1;
                }
            }
            if (pp->alttype == 2 && pp->hidden == player_sumner_desc)
                setup_tex(i, 8, 0, 0, lbl_001265F8);
            else
                setup_tex(i, 8, 0, 0, lbl_00126604, lbl_00123B60[pp->alttype]);
            break;
        case 2:
            switch (pp->mstate) {
            case 0:
                pp->pmstate = 0;
                if (AuxLevels & 4) {
                    pp->state = 3;
                    *(int *)pp->save.name = *(int *)lbl_001265A4;
                    break;
                }
                if (!sel_menus[i].active) {
                    setup_sel_menu(i, 0);
                    if (vmu_exists() >= 2 && vmu_directory_exists())
                        sel_set_choice(i, 1001);
                }
                menu = &sel_menus[i];
                show_optmenu(menu);
                ret = do_optmenu(menu, 1);
                do_sel_menu(i, 0);
                switch (ret) {
                case 1001:
                    remove_optmenu(menu);
                    pp->confirm = 1;
                    pp->mstate = 5;
                    AudioCursorSelect();
                    break;
                case 1000:
                    remove_optmenu(menu);
                    pp->confirm = 1;
                    pp->mstate = 3;
                    AudioCursorSelect();
                    break;
                case -1:
                    remove_optmenu(menu);
                    if (active_players & ~(1 << i)) {
                        inactivate_player(i);
                    } else {
                        clear_player(i, 1);
                        psel_abort_req = 1;
                    }
                    break;
                }
                break;
            case 1:
                pp->pmstate = 1;
                if (!sel_menus[i].active) {
                    setup_sel_menu(i, 1);
                    if (vmu_exists() < 2 || !vmu_directory_exists())
                        sel_set_choice(i, 1005);
                    if (LastFinishedWorld == 8 && LastFinishedLevel == 3) {
                        sel_set_inactive(i, 1003);
                        sel_set_inactive(i, 1001);
                        sel_set_inactive(i, 1004);
                    }
                }
                menu = &sel_menus[i];
                show_optmenu(menu);
                ret = do_optmenu(menu, 1);
                do_sel_menu(i, 1);
                switch (ret) {
                case 1005:
                    AudioCursorSelect();
                    remove_optmenu(menu);
                    pp->state = 3;
                    break;
                case 1001:
                    remove_optmenu(menu);
                    pp->mstate = 5;
                    pp->confirm = pp->save.saved != 0;
                    break;
                case 1002:
                    remove_optmenu(menu);
                    pp->mstate = 10;
                    break;
                case 1003:
                    remove_optmenu(menu);
                    init_player_change(pp);
                    break;
                case 1004:
                    remove_optmenu(menu);
                    pp->mstate = 2;
                    pp->confirm = pp->save.saved != 0;
                    break;
                }
                break;
            case 2:
                if (pp->confirm) {
                    if (active_players & ~(1 << i)) {
                        inactivate_player(i);
                    } else {
                        clear_player(i, 1);
                        psel_abort_req = 1;
                    }
                    break;
                }
                if (!sel_menus[i].active)
                    START_YESNO(i);
                menu = &sel_menus[i];
                show_optmenu(menu);
                ret = do_optmenu(menu, 1);
                do_sel_menu(i, 4);
                switch (ret) {
                case -1:
                case 1007:
                    remove_optmenu(menu);
                    pp->mstate = 1;
                    break;
                case 1006:
                    remove_optmenu(menu);
                    pp->confirm = 1;
                    break;
                }
                break;
            case 5:
                if (!pp->confirm) {
                    if (!sel_menus[i].active)
                        START_YESNO(i);
                    menu = &sel_menus[i];
                    show_optmenu(menu);
                    ret = do_optmenu(menu, 1);
                    switch (ret) {
                    case -1:
                    case 1007:
                        remove_optmenu(menu);
                        pp->mstate = pp->pmstate;
                        break;
                    case 1006:
                        remove_optmenu(menu);
                        pp->confirm = 1;
                        break;
                    }
                    do_sel_menu(i, 5);
                    if (!pp->confirm)
                        break;
                }
                if (!sel_menus[i].active)
                    setup_sel_menu(i, 5);
                sel_menus[i].nentries = 0;
                menu = &sel_menus[i];
                show_optmenu(menu);
                ret = do_optmenu(menu, 1);
                if (vmu_exists() <= 0)
                    ret = -1;
                do_sel_menu(i, 5);
                if (ret != -1) {
                    if (ret >= 1000) {
                        set_directory_refresh_flags(-1);
                        remove_optmenu(menu);
                        pp->port = ret - 1000;
                        pp->slot = 0;
                        n = setup_file_entries(pp, 1);
                        if (n == -1) {
                            pp->mstate = vmu_formating(pp) ? 5 : 6;
                            pp->confirm = 0;
                        } else if (n <= 0) {
                            pp->mstate = 7;
                            pp->confirm = 1;
                        } else {
                            pp->mstate = 8;
                        }
                    }
                } else {
                    remove_optmenu(menu);
                    pp->mstate = pp->pmstate;
                }
                break;
            case 7:
                do_sel_menu(i, 7);
                pp->confirm += vb_elapsed;
                if (pp->confirm >= 120) {
                    pp->mstate = pp->pmstate;
                    pp->confirm = 0;
                }
                break;
            case 8:
                if (!sel_menus[i].active)
                    setup_sel_menu(i, 8);
                sel_menus[i].nentries = 0;
                menu = &sel_menus[i];
                show_optmenu(menu);
                ret = do_optmenu(menu, 1);
                if (aabCardType[pp->port][pp->slot] != 1 ||
                    aabCardState[pp->port][pp->slot] != 3)
                    ret = -1;
                setup_file_entries(pp, 0);
                do_sel_menu(i, 8);
                if (ret != -1) {
                    if (ret >= 1000) {
                        n = ret - 1000;
                        if (verify_vmu_file_ok(pp, n)) {
                            remove_optmenu(menu);
                            pp->mstate = 9;
                            pp->cur_file = n;
                            pp->save_file = n;
                            pp->confirm = 0;
                        }
                    }
                } else {
                    remove_optmenu(menu);
                    pp->mstate = 5;
                }
                break;
            case 9:
                switch (pp->confirm) {
                case 0:
                case 1:
                case 2:
                    if (LoadGauntWorldDone(0, 0))
                        pp->confirm++;
                    break;
                case 3:
                    if (PlayerLoadSaveFile(i, pp->cur_file))
                        pp->confirm++;
                    else
                        pp->confirm = -1;
                    break;
                default:
                    if (pp->confirm >= 0) {
                        pp->confirm += vb_elapsed;
                        if (pp->confirm >= 120) {
                            init_player_change(pp);
                            pp->has_played = 1;
                            pp->confirm = -1;
                        }
                    } else {
                        pp->confirm -= vb_elapsed;
                        if (pp->confirm <= -120) {
                            pp->mstate = pp->pmstate;
                            pp->confirm = -1;
                        }
                    }
                    break;
                }
                do_sel_menu(i, 9);
                break;
            case 10:
                if (!sel_menus[i].active) {
                    ClearPlayerControl(i, 2);
                    sel_menus[i] = sel_def_menu;
                    sel_menus[i].x = sel_xpos[i] + 4;
                    sel_menus[i].entries = lbl_00BB34C0;
                    sel_menus[i].y = 70;
                    sel_menus[i].scale = 0.6f;
                    sel_menus[i].choice = 0;
                    sel_menus[i].mode = 10;
                    n = players[i].port + players[i].slot;
                    for (j = 0; lbl_00BB34C0[j].desc; j++) {
                        if (lbl_00BB34C0[j].arg == n + 1000) {
                            sel_menus[i].choice = j;
                            break;
                        }
                    }
                    start_optmenu_nostack(&sel_menus[i], i);
                }
                sel_menus[i].nentries = 0;
                menu = &sel_menus[i];
                show_optmenu(menu);
                ret = do_optmenu(menu, 1);
                if (vmu_exists() <= 0)
                    ret = -1;
                do_sel_menu(i, 10);
                if (ret != -1) {
                    if (ret >= 1000) {
                        set_directory_refresh_flags(-1);
                        remove_optmenu(menu);
                        pp->port = ret - 1000;
                        pp->slot = 0;
                        n = setup_file_entries(pp, 1);
                        if (n == -2) {
                            remove_optmenu(menu);
                            pp->mstate = 10;
                        } else if (n == -1) {
                            pp->mstate = vmu_formating(pp) ? 10 : 11;
                            pp->confirm = 0;
                        } else if (n == 0) {
                            pp->mstate = vmu_formating(pp) ? 10 : 12;
                            pp->confirm = 0;
                        } else {
                            pp->mstate = 13;
                        }
                    }
                } else {
                    remove_optmenu(menu);
                    pp->mstate = pp->pmstate;
                }
                break;
            case 6:
            case 11:
            case 12:
                switch (pp->confirm) {
                case 0:
                    if (!sel_menus[i].active)
                        START_YESNO(i);
                    menu = &sel_menus[i];
                    show_optmenu(menu);
                    ret = do_optmenu(menu, 1);
                    if (aabCardType[pp->port][pp->slot] != 1)
                        ret = -1;
                    if (setup_file_entries(pp, 1) > 0)
                        ret = -1;
                    if (vmu_formating(pp))
                        ret = -1;
                    switch (ret) {
                    case -1:
                    case 1007:
                        remove_optmenu(menu);
                        if (pp->mstate == 6) {
                            pp->mstate = 5;
                            pp->confirm = 1;
                        } else {
                            pp->mstate = 10;
                        }
                        break;
                    case 1006:
                        remove_optmenu(menu);
                        pp->confirm = 1;
                        break;
                    }
                    break;
                case 1:
                case 2:
                    if (LoadGauntWorldDone(0, 0))
                        pp->confirm++;
                    break;
                case 3:
                    if (pp->mstate == 6) {
                        ok = saveMount(pp->port, pp->slot, 1);
                        if (ok < 0)
                            ok = 0;
                    } else if (pp->mstate == 12 &&
                               saveGetFreeBytes(pp->port, pp->slot) < save_file_size) {
                        pp->confirm = 1000;
                        break;
                    } else {
                        ok = MemCardCreateGaunt(pp->port, pp->slot);
                    }
                    if (ok)
                        pp->confirm++;
                    else
                        pp->confirm = -1;
                    break;
                default:
                    if (pp->confirm >= 1000) {
                        pp->confirm += vb_elapsed;
                        if (pp->confirm >= 1120) {
                            pp->confirm = 0;
                            pp->mstate = pp->pmstate;
                        }
                    } else if (pp->confirm >= 0) {
                        pp->confirm += vb_elapsed;
                        if (pp->confirm >= 120) {
                            if (pp->mstate == 6) {
                                pp->mstate = 5;
                                pp->confirm = 1;
                            } else {
                                pp->mstate = 13;
                                setup_file_entries(pp, 1);
                                pp->confirm = 0;
                            }
                        }
                    } else {
                        pp->confirm -= vb_elapsed;
                        if (pp->confirm <= -120) {
                            pp->mstate = pp->pmstate;
                            pp->confirm = 0;
                        }
                    }
                    break;
                }
                if (pp->mstate == 11)
                    do_sel_menu(i, 11);
                else if (pp->mstate == 6)
                    do_sel_menu(i, 6);
                else
                    do_sel_menu(i, 12);
                break;
            case 13:
                if (!sel_menus[i].active) {
                    ClearPlayerControl(i, 2);
                    sel_menus[i] = sel_def_menu;
                    sel_menus[i].entries = lbl_00BB2FA0[i];
                    sel_menus[i].x = sel_xpos[i] + 8;
                    sel_menus[i].mode = 13;
                    sel_menus[i].y = 70;
                    sel_menus[i].scale = 0.6f;
                    sel_menus[i].choice = players[i].save_file;
                    if (sel_menus[i].choice < 0)
                        sel_menus[i].choice = 0;
                    start_optmenu_nostack(&sel_menus[i], i);
                }
                menu = &sel_menus[i];
                show_optmenu(menu);
                setup_file_entries(pp, 1);
                ret = do_optmenu(menu, 1);
                if (vmu_exists() <= 0)
                    ret = -1;
                do_sel_menu(i, 13);
                if (ret != -1) {
                    if (ret >= 1000 && !psel_save_delay) {
                        remove_optmenu(menu);
                        pp->mstate = 14;
                        pp->cur_file = ret - 1000;
                        pp->save_file = ret - 1000;
                        pp->confirm = 0;
                        psel_save_delay = 30;
                    }
                } else {
                    remove_optmenu(menu);
                    pp->mstate = 10;
                }
                break;
            case 14:
                switch (pp->confirm) {
                case 0:
                    if (all_dirs[pp->port][pp->slot].files[pp->cur_file].level < 0) {
                        pp->confirm = 1;
                        break;
                    }
                    if (!sel_menus[i].active)
                        START_YESNO(i);
                    menu = &sel_menus[i];
                    show_optmenu(menu);
                    ret = do_optmenu(menu, 1);
                    switch (ret) {
                    case -1:
                    case 1007:
                        remove_optmenu(menu);
                        pp->mstate = 13;
                        pp->save_file = -1;
                        break;
                    case 1006:
                        remove_optmenu(menu);
                        pp->confirm = 1;
                        break;
                    }
                    break;
                case 1:
                case 2:
                    if (LoadGauntWorldDone(0, 0))
                        pp->confirm++;
                    break;
                case 3:
                    if (PlayerWriteSaveFile(i, pp->cur_file)) {
                        pp->confirm++;
                        add_vmu_file(pp->port, pp->slot, pp->cur_file, pp->save.name,
                                     pp->save.leveltot, pp->alttype);
                    } else {
                        pp->confirm = -1;
                    }
                    break;
                default:
                    if (pp->confirm >= 0) {
                        pp->confirm += vb_elapsed;
                        if (pp->confirm >= 120) {
                            pp->confirm = 0;
                            pp->mstate = pp->pmstate;
                            setup_sel_menu(i, pp->pmstate);
                            sel_set_choice(i, 1005);
                        }
                    } else {
                        pp->confirm -= vb_elapsed;
                        if (pp->confirm <= -120) {
                            pp->mstate = pp->pmstate;
                            pp->confirm = 0;
                        }
                    }
                    break;
                }
                do_sel_menu(i, 14);
                break;
            case 3:
                if (pp->confirm >= 0 && pp->confirm <= 1) {
                    InitGetName(i);
                    pp->confirm = 2;
                }
                if (DoGetName(i)) {
                    init_player_change(pp);
                    pp->save_backup = pp->save;
                }
                ret = do_optmenu(&sel_menus[i], 0);
                do_sel_menu(i, 2);
                if (ret == -1)
                    pp->mstate = pp->pmstate;
                break;
            case 4:
                changed = 0;
                dsel = 0;
                seltype = pp->seltype;
                ret = do_optmenu(&sel_menus[i], 0);
                do_sel_menu(i, 3);
                switch (ret) {
                case 7:
                    if (++color >= 4)
                        color = 0;
                    changed = 1;
                    break;
                case 8:
                    if (--color < 0)
                        color = 3;
                    changed = 1;
                    break;
                case 3:
                    dsel = -1;
                    changed = 1;
                    break;
                case 4:
                    changed = 1;
                    dsel = 1;
                    break;
                case -1:
                    pp->mstate = pp->pmstate;
                    if (!pp->pmstate)
                        new_player(i);
                    MBBlitSetHide(sel_bg[i][3].blit, 1);
                    break;
                }
                seltype += dsel;
                if (changed || seltype != pp->seltype || pp->pstate != 2) {
                    pp->pstate = 2;
                    seltype = LimitSeltype(pp, seltype, dsel);
                    if (seltype != 16)
                        LoadPlyrData(i, seltype, 0);
                    if (changed || seltype != pp->seltype) {
                        if (useable_class(pp))
                            colorstr = lbl_00123BD4[pp->plyr_color];
                        else
                            colorstr = lbl_001265A8;
                        AudioCursorChar();
                        if (pp->seltype == 16)
                            setup_tex(i, 4, 0, 0, lbl_001265B0);
                        else
                            setup_tex(i, 4, 0, 0, lbl_001265B8,
                                      lbl_00123B60[pp->seltype], colorstr);
                        sel_bg[i][4].state = 2;
                        sel_bg[i][4].timer = 0;
                        if (serve_blits(i))
                            fxactive |= 1 << i;
                    }
                    pp->seltype = seltype;
                    pp->plyr_color = color;
                }
                if (new_menu_accept(i, 0)) {
                    if (useable_class(pp)) {
                        AudioCursorSelect();
                        if (pp->has_played) {
                            withname = 1;
                            change_player(i, pp->seltype);
                            pp->has_played = withname;
                            pp->mstate = withname;
                            setup_sel_menu(i, 1);
                            sel_set_choice(i, 1005);
                            set_selected_blit(i, pp->seltype);
                            if (pp->seltype == 16 || pp->hidden)
                                withname = 0;
                            if (pp->exp == 0)
                                AudioWelcome(i, withname);
                            else
                                AudioWelcomeBack(i, withname);
                        } else {
                            player_selected(i, pp->seltype);
                        }
                        init_blit_fx(i, 2, 5);
                        set_blit_state(i, 3, 7);
                        set_blit_state(i, 6, 1);
                        set_blit_state(i, 5, 1);
                    } else {
                        AudioBuzzer();
                    }
                }
                break;
            }
            if (pp->state == 2) {
                update_class_spec(i);
                update_class_attr(i);
            }
            break;
        }
    }

    if (game_mode == 0x400B) {
        if (!LoadTowerDone()) {
            if (done || psel_abort_req) {
                DrawGlowText(-256, 0xEA, 1.0f, lbl_0012660C);
                WritePlayerInfo(-1);
            }
            done = 0;
        } else if (LastFinishedWorld == 8 && LastFinishedLevel == 3) {
            if (done || psel_abort_req) {
                EndTower();
                for (i = 0; i < 4; i++)
                    inactivate_player(i);
                init_attract_mode(0x8000);
                controls_poll_mtap = 0;
                return 0;
            }
        } else if (psel_abort_req) {
            controls_poll_mtap = 0;
            init_titlescreen();
        }
    }
    if (done) {
        if (++psel_done > 8) {
            controls_poll_mtap = 0;
            return 1;
        }
    } else {
        psel_done = 0;
    }
    return 0;
}
