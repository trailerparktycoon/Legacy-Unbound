/* code\game\select.c, player_selected to init_player_change (0x77290-0x7748F).
 * All four are register-argument statics (PDB: player_selected pidx in ebx,
 * alttype in eax; LimitSeltype pp in edx, seltype in eax, dsel in ecx;
 * vmu_formating p1 in edx; init_player_change pp in eax), and
 * player_selected calls the asm static setup_tex with pnum in eax and
 * mbflags in edi. cl gives them those conventions only with their callers
 * and callees in the translation unit, so setup_tex and do_player_select
 * are here as drafts that make the same calls; objfix drops them (they lie
 * outside the unit) and statics.txt exports the four for the asm
 * do_player_select. */
#include <stdarg.h>
#include "shared/gdl_static.h"
#include "shared/player.h"

struct blitinst;

struct chr_select_blits {
    struct blitinst *blit;                       /* 0x0 */
    int state;                                   /* 0x4 */
    int timer;                                   /* 0x8 */
};

extern struct chr_select_blits sel_bg[4][11];
extern char lbl_00123B60[17][4];                 /* player_desc_uc */
extern char lbl_00125BDC[];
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
int other_players_next_level(int me);
void change_player(int num, int alttype);
int set_hidden_player(struct player *pp);
void AudioWelcome(int player, int withname);
void AudioWelcomeBack(int player, int withname);

/* 0x75210, asm (draft for its register arguments). */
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

GDL_STATIC void player_selected(int pidx, int alttype)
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

GDL_STATIC int LimitSeltype(struct player *pp, int seltype, int dsel)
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

GDL_STATIC int vmu_formating(struct player *p1)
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

/* init_player_change's last three state/timer pairs keep the original's
 * store order only through an inlined helper (written out, cl groups the
 * zero stores); the first pair is written out. */
static __inline void set_blit_state(int i, int k, int s)
{
    sel_bg[i][k].state = s;
    sel_bg[i][k].timer = 0;
}

GDL_STATIC void init_player_change(struct player *pp)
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

/* 0x77490, asm (draft: only the calls into the statics above). Only the
 * 32-bit Xbox build compiles it (pc64 is MSVC too), so it doesn't stand in
 * for the real one (select.5.c). */
#if defined(_MSC_VER) && defined(_M_IX86)
void do_player_select(int pidx)
{
    struct player *pp = &players[pidx];
    int sel;

    if (pp->mstate == 1)
        init_player_change(pp);
    if (pp->confirm == -1)
        pp->mstate = vmu_formating(pp) ? 11 : 12;
    pp->pstate = 2;
    sel = LimitSeltype(pp, pp->seltype + pp->confirm, pp->confirm);
    if (sel == 16)
        player_selected(pidx, pp->alttype);
}
#endif
