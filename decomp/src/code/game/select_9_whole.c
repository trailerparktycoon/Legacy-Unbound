/* code\game\select.c, sel_activate_loadsave to setup_file_entries
 * (0x75AA0-0x760DF), the select screen's menu setup. Not a unit itself:
 * select.9.c and select.9b.c include it and cc.py drops the functions outside
 * each unit's range. sel_activate_loadsave, setup_sel_menu and
 * setup_file_entries are parked (see their comments).
 * sel_set_choice (pidx in ecx, choice in edi), sel_set_inactive (pidx in
 * eax, choice in esi) and verify_vmu_file_ok (pp in ecx, file in edi) take
 * register arguments, and cl gives them those conventions only with callers
 * in the translation unit: verify_vmu_file_ok has setup_file_entries, and
 * the file carries a draft of do_player_select's two calls for the others
 * (dropped: it lies outside the unit). */
#include "shared/gdl_static.h"
#include "shared/player.h"
#include "game/options.h"
#include "game/memcard.h"

extern OPTMENU sel_menus[4];
extern OPTMENU sel_def_menu;
extern OPTMENU_ENTRY sel_active_entries[];
extern OPTMENU_ENTRY sel_yesno_entries[];
extern OPTMENU_ENTRY lbl_00BB34C0[];             /* the memory unit entries */
extern OPTMENU_ENTRY lbl_00BB2FA0[4][9];         /* each player's file entries */
extern char lbl_00BB2F80[MC_PORTS][16];          /* sel_vmu_descs: the memory unit names */
extern int sel_xpos[4];
extern int sel_confirm_y;
extern int LastFinishedWorld;
extern int LastFinishedLevel;
extern char *player_sumner_desc;
extern int lbl_00136240;                         /* demo mode */
extern int lbl_00BEAEE8[];                       /* multitap status per port */
extern char letter_001260C0[];
extern char lbl_00125DD8[];
extern char lbl_001260C4[], lbl_001260D0[], lbl_001260DC[];

int sprintf(char *buf, const char *fmt, ...);
#include <stddef.h>
int strncmp(const char *a, const char *b, size_t n);
int get_vmu_directory(int port, int slot);
void start_optmenu_nostack(OPTMENU *menu, int pidx);
void ClearPlayerControl(int player, int mode);
int other_players_next_level(int me);

/* 0x75AA0, parked (select-09): the original keeps n and the first usable
 * index in stack slots with -1 in ecx and a six-entry jump table (cases
 * 1000-1005); every shape tried (for and while loops, a case 1005 stub)
 * compiles to 336 bytes with n and first in registers. Compiled only in
 * select.9a.c and select.9c.c (SELECT_9_PARKED), the non-matching units. */
#ifdef SELECT_9_PARKED
int sel_activate_loadsave(int pidx, int mode)
{
    int n = 0;
    int first = -1;
    OPTMENU_ENTRY *e = sel_menus[pidx].entries;

    while (e->desc) {
        switch (e->arg) {
        case 1001:
            if (lbl_00136240)
                e->sel = -1;
            else if (LastFinishedWorld == 8 && LastFinishedLevel == 3)
                e->sel = -1;
            else
                e->sel = vmu_exists() >= 1 ? 0 : -1;
            break;
        case 1002:
            if (lbl_00136240)
                e->sel = -1;
            else
                e->sel = vmu_exists() >= 1 ? 0 : -1;
            break;
        case 1004:
            if (LastFinishedWorld == 8 && LastFinishedLevel == 3)
                e->sel = -1;
            else
                e->sel = 0;
            break;
        case 1003:
            if (LastFinishedWorld == 8 && LastFinishedLevel == 3) {
                e->sel = -1;
            } else if (players[pidx].hidden && players[pidx].hidden != player_sumner_desc) {
                e->sel = -1;
            } else {
                e->sel = 0;
            }
            break;
        case 1000:
            e->sel = 0;
            break;
        case 1005:
            break;
        }
        if (e->sel >= 0 && first < 0)
            first = n;
        n++;
        e = &sel_menus[pidx].entries[n];
    }
    return first;
}

#endif

/* 0x75BF0 */
GDL_STATIC __declspec(noinline) void sel_set_choice(int pidx, int choice)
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

/* 0x75C40 */
GDL_STATIC __declspec(noinline) void sel_set_inactive(int pidx, int choice)
{
    OPTMENU_ENTRY *e;
    int n;

    for (n = 0; (e = &sel_menus[pidx].entries[n])->desc; n++) {
        if (e->arg == choice && e->sel >= 0)
            e->sel = -1;
    }
}

/* 0x75C80 */
void reset_sel_menu(int pidx)
{
    sel_menus[pidx].active = 0;
}

/* 0x75CA0: matches with the entries store in cases 5 and 10 before the
 * port + slot sum (found by permute.py; the other order also moved the
 * shared call of cases 0 and 1 and the 1000 of the memory unit search).
 * Compiled only in select.9a.c and select.9c.c (SELECT_9_PARKED); select.9c.c
 * is its unit. */
#ifdef SELECT_9_PARKED
void setup_sel_menu(int pidx, int mode)
{
    int xp;
    int n;
    int id;

    ClearPlayerControl(pidx, 2);
    xp = sel_xpos[pidx];
    sel_menus[pidx] = sel_def_menu;
    sel_menus[pidx].x -= xp;
    sel_menus[pidx].mode = mode;
    switch (mode) {
    case 0:
        sel_menus[pidx].entries = (OPTMENU_ENTRY *)lbl_00125DD8;
        sel_menus[pidx].choice = sel_activate_loadsave(pidx, 0);
        break;
    case 1:
        sel_menus[pidx].entries = sel_active_entries;
        sel_menus[pidx].choice = sel_activate_loadsave(pidx, 1);
        break;
    case 15:
        sel_menus[pidx].entries = sel_yesno_entries;
        sel_menus[pidx].choice = 1;
        sel_menus[pidx].y = sel_confirm_y + 64;
        break;
    case 5:
    case 10:
        sel_menus[pidx].x = xp + 4;
        sel_menus[pidx].entries = lbl_00BB34C0;
        id = players[pidx].port + players[pidx].slot;
        sel_menus[pidx].y = 70;
        sel_menus[pidx].scale = 0.6f;
        sel_menus[pidx].choice = 0;
        for (n = 0; lbl_00BB34C0[n].desc; n++) {
            if (lbl_00BB34C0[n].arg == id + 1000) {
                sel_menus[pidx].choice = n;
                break;
            }
        }
        break;
    case 8:
    case 13:
        sel_menus[pidx].x = xp + 8;
        sel_menus[pidx].entries = lbl_00BB2FA0[pidx];
        sel_menus[pidx].y = 70;
        sel_menus[pidx].scale = 0.6f;
        sel_menus[pidx].choice = players[pidx].save_file;
        if (sel_menus[pidx].choice < 0)
            sel_menus[pidx].choice = 0;
        break;
    }
    start_optmenu_nostack(&sel_menus[pidx], pidx);
}

#endif

/* 0x75EA0 */
void setup_vmu_entries(void)
{
    int n = 0;
    int port;
    int slot;

    for (port = 0; port < MC_PORTS; port++) {
        for (slot = 0; slot < MC_SLOTS; slot++) {
            if (aabCardState[port][slot] != 3)
                continue;
            if (lbl_00BEAEE8[port] == 2)
                sprintf(lbl_00BB2F80[port], lbl_001260C4, port + 1, letter_001260C0[slot]);
            else
                sprintf(lbl_00BB2F80[port], lbl_001260D0, port + 1);
            lbl_00BB34C0[n].arg = 1000 + port * 4 + slot;
            lbl_00BB34C0[n].sel = aabCardType[port][slot] == 1 ? 0 : -1;
            lbl_00BB34C0[n].dy = 4;
            n++;
        }
    }
    lbl_00BB34C0[n].desc = 0;
}

/* 0x75F50 */
GDL_STATIC __declspec(noinline) int verify_vmu_file_ok(struct player *pp, int file)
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

/* 0x75FA0, parked (select-09): 304 of 309 bytes. The copy of "return 0" for
 * a failed directory read lands after the loop here, where the original has
 * it before the loop and jumps back to it from the end. Kept compiled for
 * verify_vmu_file_ok's calling convention. */
int setup_file_entries(struct player *pp, int save)
{
    int port = pp->port;
    int slot = pp->slot;
    int idx = port + slot;
    int all = 1;
    int n;
    int i;
    OPTMENU_ENTRY *e;
    struct _saved_file_info *f;

    if (aabCardState[port][slot] == 1)
        return -1;
    if (aabCardState[port][slot] != 3 || aabCardType[port][slot] != 1)
        return -2;
    n = get_vmu_directory(port, slot);
    if (n < 0)
        return 0;
    for (i = 0; i < n; i++) {
        e = &lbl_00BB2FA0[pp->index][i];
        f = &all_dirs[port][slot].files[i];
        e->desc = f->name;
        e->arg = 1000 + i;
        e->sel = 0;
        e->dy = 4;
        if (!save) {
            if (strncmp(f->name, lbl_001260DC, 5) == 0)
                e->sel = -1;
            else
                all = 0;
        }
        if (!verify_vmu_file_ok(pp, i))
            e->sel = -1;
    }
    lbl_00BB2FA0[pp->index][i].desc = 0;
    if (save || !all)
        return 1;
    return 0;
}

/* 0x77490, asm (draft: only the calls into the register-argument statics).
 * Only the 32-bit Xbox build compiles it, so it doesn't stand in for the
 * real one (select.5.c) in the port. */
#if defined(_MSC_VER) && defined(_M_IX86)
void do_player_select(int pidx)
{
    sel_set_choice(pidx, 1005);
    sel_set_inactive(pidx, 1003);
}
#endif
