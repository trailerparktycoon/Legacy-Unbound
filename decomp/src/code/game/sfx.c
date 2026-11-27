/* code\game\sfx.c: InitCustomEffectSub to InitEffects (0x78FA0-0x79B10).
 * InitCustomEffectSub is a register-argument static (fxdesc in eax); this
 * unit holds it, InitCustomEffect and ClearCustomEffect (0x78FA0-0x79180),
 * which match, and exports InitCustomEffectSub (statics.txt) for the asm
 * InitEffects. InitEffects is the non-matching unit sfx.1b.c, which
 * includes this file: 2432 of 2437 bytes, it differs in the first loop
 * (the original keeps `d` in esi, tests it against NULL, and loads the two
 * values zmod first into a stack slot, alpha into ebp) and in the order of
 * the loads before each InitCustomEffectSub call (the original loads the
 * second call's list into ecx before storing the first result). */
#include <string.h>
#include "game/atree.h"
#include "game/sfx.h"

struct mbnode;
struct texmod;

extern int lbl_00BED088;
#define BossType lbl_00BED088
extern int lbl_00BD4B20;                /* the quest-item sequence state */
extern struct atreelist *lbl_00BD4920;
extern struct atreelist *lbl_00BD12C4;
extern struct atreelist *lbl_00BD4880;
extern struct atreelist *lbl_00BD487C;

/* Effect headers: 12 bytes each; the custom ones start at 0x61. */
struct fxhdr {
    struct atreeheader *hdr;
    int zmod;
    int alpha;
};
extern struct fxhdr EffectHeaders[0xda];
#define EH(i) EffectHeaders[i]
extern int lbl_00BAF33C;

/* One sound effect description: an animation name and its two values. */
struct fxdesc {
    char name[0x20];
    int zmod;                   /* 0x20 */
    int alpha;                  /* 0x24 */
};
extern struct fxdesc lbl_00126860[0x50];

extern struct atreelist *lbl_00BDAF80[45];
extern int lbl_00BDB040[45];
extern int lbl_00BDB100[45];
extern int lbl_00BAE780[45];
extern int lbl_00BAF280[45];
extern int lbl_00BD4C00;
extern int lbl_00BAE838;
extern struct mbnode *lbl_00BAE764;
extern int lbl_00BAE760;
extern int lbl_00BAE834;
extern int lbl_00BAE83C;
extern int lbl_00BAF334;
extern int lbl_00BAF338;
extern int lbl_00BAF340;
/* The skin texture mods, one int[16] table (enemy.28.c), whose first
 * entries this unit sets by their own Xbox addresses: through the table, so
 * other builds, where those names would be separate objects, set it too. */
extern int lbl_00BB2F60[5];             /* TextureDeath */
#define lbl_00BB2F64 (lbl_00BB2F60[1])
#define lbl_00BB2F68 (lbl_00BB2F60[2])
#define lbl_00BB2F6C (lbl_00BB2F60[3])
#define lbl_00BB2F70 (lbl_00BB2F60[4])
extern int lbl_00BB2F74;                /* TextureExit, its own int */
extern unsigned int SfxId[2];
extern int gore_level;
extern int powerup_model;
extern int weapon_model;
extern float unitmat[4][4];
extern struct mbnode *MBSortObjParentNode;

extern char lbl_001275CC[];
extern char lbl_001275D4[];
extern char lbl_001275D8[];
extern char lbl_001275F4[];
extern char lbl_00127610[];
extern char lbl_00127624[];
extern char lbl_00127630[];
extern char lbl_00127638[];
extern char lbl_00127640[];
extern char lbl_00127648[];
extern char lbl_00127650[];
extern char lbl_00127658[];
extern char lbl_00127660[];
extern char lbl_00127668[];
extern char lbl_00127674[];
extern char lbl_00127680[];
extern char lbl_0012768C[];
extern char lbl_00127698[];
extern char lbl_001276A0[];
extern char lbl_001276A8[];
extern char lbl_001276B0[];
extern char lbl_001276B8[];
extern char lbl_001276C4[];
extern char lbl_001276D0[];
extern char lbl_001276DC[];
extern char lbl_001276E8[];
extern char lbl_001276EC[];
extern char lbl_001276F0[];
extern char lbl_001276FC[];
extern char lbl_00127708[];
extern char lbl_00127714[];
extern char lbl_00127720[];
extern char lbl_00127730[];
extern char lbl_0012773C[];
extern char lbl_00127748[];
extern char lbl_00127750[];
extern char lbl_0012775C[];
extern char lbl_00127768[];
extern char lbl_00127774[];
extern char lbl_00127780[];
extern char lbl_0012778C[];
extern char lbl_00127798[];
extern char lbl_001277A4[];
extern char lbl_001277B0[];

int sprintf(char *buf, const char *fmt, ...);
void AudioEndGame(char *fmt, ...);
struct atreeheader *AtreeMatch(struct atreelist *list, char *desc, int warn);
struct mbnode *MBNewNode(struct mbnode *parent, float (*mat)[4], int type);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBNodeOrder(struct mbnode *first, struct mbnode *second);
int InLevel(char *desc);
int FindTexMod(struct atreelist *list, char *name, struct texmod **tmod);
int MBOX_FindTexture_Sub(char *name, void *tex, int mbidx_min, int mbidx_max, int err);

/* Looks a sequence up in a list; MATCH_W complains when it is missing. */
#define MATCH(dst, list, name)                                  \
    do {                                                        \
        if ((list) && (name) && *(name))                        \
            (dst) = AtreeMatch(list, name, 0);                  \
        else                                                    \
            (dst) = 0;                                          \
    } while (0)
#define MATCH_W(dst, list, name)                                \
    do {                                                        \
        if ((list) && (name) && *(name)) {                      \
            (dst) = AtreeMatch(list, name, 0);                  \
            if (!(dst))                                         \
                AudioEndGame(lbl_00127610, name);               \
        } else                                                  \
            (dst) = 0;                                          \
    } while (0)
/* A header with the two usual fill values. */
#define SETFX(i, z) (EH(i).zmod = (z), EH(i).alpha = 0)

static int InitCustomEffectSub(char *fxdesc, struct atreelist *list, int zmod,
                               int alpha, int warn)
{
    char buf[32];
    struct atreeheader *hdr;
    int i;
    int n;
    int idx;

    if (!fxdesc || !*fxdesc)
        return -1;
    if (lbl_00BD4B20 && BossType >= 0 && BossType == 0x23) {
        if (!strcmp(fxdesc, lbl_001275CC)) {
            sprintf(buf, lbl_001275D4, fxdesc);
            fxdesc = buf;
        }
    }
    hdr = 0;
    if (list)
        hdr = AtreeMatch(list, fxdesc, 0);
    if (!hdr && lbl_00BD4920)
        hdr = AtreeMatch(lbl_00BD4920, fxdesc, 0);
    if (!hdr && lbl_00BD12C4)
        hdr = AtreeMatch(lbl_00BD12C4, fxdesc, 0);
    if (!hdr && lbl_00BD4880)
        hdr = AtreeMatch(lbl_00BD4880, fxdesc, 0);
    if (!hdr && lbl_00BD487C)
        hdr = AtreeMatch(lbl_00BD487C, fxdesc, 0);
    if (!hdr) {
        if (warn)
            AudioEndGame(lbl_001275D8, fxdesc);
        return -1;
    }
    n = lbl_00BAF33C;
    for (i = 0; i < n; i++)
        if (!EffectHeaders[0x61 + i].hdr)
            break;
    if (i >= n) {
        if (n >= 0x79) {
            AudioEndGame(lbl_001275F4, n);
            return -1;
        }
        lbl_00BAF33C = n + 1;
    }
    idx = i + 0x61;
    EffectHeaders[idx].hdr = hdr;
    EffectHeaders[idx].zmod = zmod;
    EffectHeaders[idx].alpha = alpha;
    return idx;
}

int InitCustomEffect(struct atreelist *list, char *fxdesc, int zmod, int alpha)
{
    return InitCustomEffectSub(fxdesc, list, zmod, alpha, 1);
}

void ClearCustomEffect(int idx)
{
    if (idx >= 0 && idx < 0xda)
        EffectHeaders[idx].hdr = 0;
}

void InitEffects(void)
{
    int i;
    char *nm;
    struct fxhdr *h;
    struct atreelist *list;
    struct atreeheader *hdr;
    int alpha;
    int zmod;

    for (i = 0; i < 64; i++) {
        Effects[i].node = 0;
        Effects[i].atree.root = 0;
        Effects[i].poly = 0;
    }
    lbl_00BAE838 = 0;
    lbl_00BAF33C = 0;
    SfxId[0] = 0x100;
    lbl_00BAE764 = MBNewNode(0, unitmat, 4);
    MBTreeSetFlags(lbl_00BAE764, 4, 0);
    MBNodeOrder(MBSortObjParentNode, lbl_00BAE764);

    h = &EH(0);
    nm = (char *)lbl_00126860;
    for (i = 0; i < 0x50; i++, h++, nm += sizeof(struct fxdesc)) {
        zmod = ((struct fxdesc *)nm)->zmod;
        alpha = ((struct fxdesc *)nm)->alpha;
        MATCH(h->hdr, lbl_00BD4920, nm);
        h->zmod = zmod;
        h->alpha = alpha;
        if (!h->hdr) {
            zmod = ((struct fxdesc *)nm)->zmod;
            alpha = ((struct fxdesc *)nm)->alpha;
            MATCH_W(h->hdr, lbl_00BD12C4, nm);
            h->zmod = zmod;
            h->alpha = alpha;
        }
    }
    for (i = 0x50; i < 0xda; i++) {
        EH(i).hdr = 0;
        EH(i).zmod = 0;
        EH(i).alpha = 0;
    }

    for (i = 0; i < 45; i++) {
        list = lbl_00BDAF80[i];
        lbl_00BDB100[i] = 0;
        if (list) {
            if (lbl_00BDB040[i] != 4 && !EH(0x50).hdr) {
                MATCH(EH(0x50).hdr, list, lbl_00127624);
                SETFX(0x50, -512);
            }
            if (!EH(0x51).hdr) {
                MATCH(EH(0x51).hdr, lbl_00BDAF80[i], lbl_00127630);
                SETFX(0x51, -512);
                lbl_00BDB100[i] = 1;
            }
            if (!EH(0x52).hdr) {
                MATCH(EH(0x52).hdr, lbl_00BDAF80[i], lbl_00127638);
                SETFX(0x52, -512);
                lbl_00BDB100[i] = 1;
            }
            if (!EH(0x53).hdr) {
                MATCH(EH(0x53).hdr, lbl_00BDAF80[i], lbl_00127640);
                SETFX(0x53, -512);
                lbl_00BDB100[i] = 1;
            }
            if (i == 0xb || i == 0x15) {
                MATCH_W(EH(0x54).hdr, lbl_00BDAF80[i], lbl_00127648);
                SETFX(0x54, -512);
                MATCH_W(EH(0x55).hdr, lbl_00BDAF80[i], lbl_00127650);
                SETFX(0x55, -512);
            }
            if (i == 0x1b) {
                MATCH_W(EH(0x56).hdr, lbl_00BDAF80[0x1b], lbl_00127658);
                SETFX(0x56, -512);
                MATCH_W(EH(0x57).hdr, lbl_00BDAF80[0x1b], lbl_00127660);
                SETFX(0x57, -512);
                MATCH_W(EH(0x58).hdr, lbl_00BDAF80[0x1b], lbl_00127668);
                SETFX(0x58, -512);
                MATCH_W(EH(0x59).hdr, lbl_00BDAF80[0x1b], lbl_00127674);
                SETFX(0x59, -512);
            } else if (i == 0x1e) {
                MATCH_W(EH(0x5f).hdr, lbl_00BDAF80[0x1e], lbl_00127680);
                SETFX(0x5f, -512);
                MATCH_W(EH(0x60).hdr, lbl_00BDAF80[0x1e], lbl_0012768C);
                SETFX(0x60, -512);
            }
            list = lbl_00BDAF80[i];
            lbl_00BAE780[i] = InitCustomEffectSub(lbl_00127698, list, 0, 0, 0);
            list = lbl_00BDAF80[i];
            lbl_00BAF280[i] = InitCustomEffectSub(lbl_001276A0, list, 0, 0, 0);
        } else {
            lbl_00BAE780[i] = -1;
            lbl_00BAF280[i] = -1;
        }
    }

    if (lbl_00BD4C00 == 5 || lbl_00BD4C00 == 6) {
        list = lbl_00BD4880;
        lbl_00BAE780[0] = InitCustomEffectSub(lbl_001276A8, list, 0, 0, 0);
        list = lbl_00BD4880;
        lbl_00BAF280[0] = InitCustomEffectSub(lbl_001276B0, list, 0, 0, 0);
    }

    if (BossType >= 0) {
        MATCH(EH(0x5a).hdr, lbl_00BD487C, lbl_001276B8);
        SETFX(0x5a, 0);
        MATCH(EH(0x5b).hdr, lbl_00BD487C, lbl_001276C4);
        SETFX(0x5b, 0);
        MATCH(EH(0x5d).hdr, lbl_00BD487C, lbl_001276D0);
        SETFX(0x5d, 0);
        MATCH(EH(0x5c).hdr, lbl_00BD487C, lbl_001276DC);
        SETFX(0x5c, 0);
    }
    if (!EH(0x52).hdr)
        EH(0x52) = EH(0x51);
    if (!EH(0x53).hdr)
        EH(0x53) = EH(0x51);

    if (InLevel(lbl_001276E8) || InLevel(lbl_001276EC)) {
        MATCH_W(EH(30).hdr, lbl_00BD487C, lbl_001276F0);
        SETFX(30, 0);
    }
    MATCH(hdr, lbl_00BD4880, lbl_001276FC);
    EH(0x5e).hdr = hdr;
    SETFX(0x5e, -512);
    if (!EH(0x5e).hdr) {
        MATCH(EH(0x5e).hdr, lbl_00BD487C, lbl_00127708);
        SETFX(0x5e, -512);
    }

    lbl_00BAE834 = MBOX_FindTexture_Sub(lbl_00127714, 0, powerup_model, powerup_model, 1);
    lbl_00BAF334 = MBOX_FindTexture_Sub(lbl_00127720, 0, weapon_model, weapon_model, 1);
    lbl_00BAF338 = MBOX_FindTexture_Sub(lbl_00127730, 0, weapon_model, weapon_model, 1);
    lbl_00BB2F74 = FindTexMod(lbl_00BD4920, lbl_0012773C, 0);
    lbl_00BAF340 = MBOX_FindTexture_Sub(lbl_00127748, 0, powerup_model, powerup_model, 1);
    lbl_00BB2F60[0] = FindTexMod(lbl_00BD4920, gore_level ? lbl_00127750 : lbl_0012775C, 0);
    lbl_00BB2F64 = FindTexMod(lbl_00BD4920, lbl_00127768, 0);
    lbl_00BB2F68 = FindTexMod(lbl_00BD4920, lbl_00127774, 0);
    lbl_00BB2F6C = FindTexMod(lbl_00BD4920, lbl_00127780, 0);
    lbl_00BB2F70 = FindTexMod(lbl_00BD4920, lbl_0012778C, 0);
    if (lbl_00BDAF80[0x1d])
        lbl_00BAE760 = FindTexMod(lbl_00BDAF80[0x1d], lbl_00127798, 0);
    else
        lbl_00BAE760 = 0;
    if (lbl_00BDAF80[0xb])
        lbl_00BAE83C = FindTexMod(lbl_00BDAF80[0xb], lbl_001277A4, 0);
    else if (lbl_00BDAF80[5])
        lbl_00BAE83C = FindTexMod(lbl_00BDAF80[5], lbl_001277B0, 0);
    else
        lbl_00BAE83C = -1;
}
