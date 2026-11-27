/* code\game\critter.c, first part: 0x30EA0-0x31280 (_CritterInitHeader,
 * CritterInitSfx). CritterInitSfx is global in C (symbols_manual.txt) so
 * the parked CritterInitMoves can call it from another unit.
 * CritterGetNodeIdx (0x31280) is parked: its register calling convention
 * needs its later callers. */
#include "game/critter.h"
#include "shared/gauntworld.h"

extern int sprintf(char *buf, const char *fmt, ...);
extern void *memset(void *dst, int c, unsigned int n);
extern void AudioEndGame(char *fmt, ...);
extern void FatalErrorC(const char *str, unsigned int color);
extern char MBSetupWad(void *wad, void *data);
extern void *MBGetFromWad(void *wad, unsigned int tag, int *length);
struct texmod;
extern int FindTexMod(struct atreelist *list, char *name, struct texmod **tmod);
extern int AtreeModel(struct atreelist *list);
extern int MBOX_FindTexture_Sub(char *name, void *tex, int mbidx_min,
                                int mbidx_max, int err);
extern int MBOX_FindTexture(char *name, void *tex);
extern int InitCustomEffect(struct atreelist *list, char *name, int zmod, int alphamod);
extern int AudioFindSound(char *name, int a, int b);

/* _CritterInit (0x30E00) is parked: the original keeps two zero registers
 * (edx for the BEAB60 group, the loop and the tail stores, ecx for the
 * BEACC0 group); cl here uses one. Draft below, under CRITTER_DRAFTS, which
 * critter.0b.c defines. */
#ifdef CRITTER_DRAFTS
extern void HealthMeterInit(void);
extern struct crit_type *lbl_00BEABE0[54];     /* by etype * 6 + subtype */
/* CritterLoadFile's file per header (critter.2b.c), one for each of
 * lbl_00BDFBA0's 4: the BEACC4, BEACC8 and BEACCC labels are its last 3. */
extern void *lbl_00BEACC0[4];
extern int lbl_00BEAB60;
extern int lbl_00BDFCE0;
extern short lbl_00BEAB40;
extern int lbl_00BEAD38;
extern struct crit_header lbl_00BDFBA0[4];
extern int lbl_00BEACB8;
extern int lbl_00BEABC0;
extern int lbl_00BEAD3C;
extern int lbl_00BEAB44;
extern float lbl_00BEAD34;
extern int BossIsDead;
#endif
extern struct level_data *level_data;

/* The wad tags and strings in .rdata (four chars spread over 0x20 bytes). */
extern char lbl_0011BEBC[0x100];
extern char lbl_0011BFBC[];
extern char lbl_0011BFD8[];

#define TAG(k) ((((lbl_0011BEBC[32 * (k)] << 8 | lbl_0011BEBC[32 * (k) + 9]) << 8 | \
                  lbl_0011BEBC[32 * (k) + 18]) << 8) | lbl_0011BEBC[32 * (k) + 27])

#ifdef CRITTER_DRAFTS
void CritterInit(void)
{
    int i;

    memset(lbl_00BEABE0, 0, sizeof(lbl_00BEABE0));
    memset(CritterInsts, 0, sizeof(CritterInsts));
    memset(CritterAnimInsts, 0, sizeof(CritterAnimInsts));
    lbl_00BEAB60 = 0;
    lbl_00BDFCE0 = 0;
    lbl_00BEAB40 = 0;
    lbl_00BEAD38 = 0;
    for (i = 0; i < 4; i++)
        lbl_00BDFBA0[i].initialized = 0;
    lbl_00BEACC0[0] = 0;
    lbl_00BEACC0[1] = 0;
    lbl_00BEACC0[2] = 0;
    lbl_00BEACC0[3] = 0;
    lbl_00BEACB8 = 0;
    lbl_00BEABC0 = 0;
    lbl_00BEAD3C = -1;
    lbl_00BEAB44 = 0;
    lbl_00BEAD34 = 0;
    BossIsDead = 0;
    HealthMeterInit();
}
#endif

#if GDL_PTR32
#define CritterHostTables(h)
#else
extern void *AllocMem(int amount);

/* A host copy of n records of the file's (disc size xsize, host struct
 * size hsize), each made by from(host, record). */
static void *CritterHostArray(void *file, int n, unsigned int xsize, unsigned int hsize,
                              void (*from)(void *, const char *))
{
    char *a;
    int i;

    if (!file)
        return 0;
    a = AllocMem((n > 0 ? n : 1) * hsize);
    for (i = 0; i < n; i++)
        from(a + i * hsize, (const char *)file + i * xsize);
    return a;
}

/* The pointer slots are widened as they are (0 on the disc); the game sets
 * them at run time. */
static void CritDescFromDisc(void *hp, const char *x)
{
    struct crit_desc *h = hp;

    gdl_xcopy(h, x, 0x28);
    h->atreelist = (struct atreelist *)(uintptr_t)gdl_xword(x, 0x28);
    GDL_XFIELD(h, x, 0x2C, dummy1);
}

static void CritAddanimFromDisc(void *hp, const char *x)
{
    struct crit_addanim *h = hp;

    gdl_xcopy(h, x, 0x04);
    h->atreehdr = (struct atreeheader *)(uintptr_t)gdl_xword(x, 0x04);
    h->next = (struct crit_addanim *)(uintptr_t)gdl_xword(x, 0x08);
    GDL_XFIELD(h, x, 0x0C, dummy1);
    GDL_XFIELD(h, x, 0x10, desc);
    GDL_XFIELD(h, x, 0x18, node);
    GDL_XFIELD(h, x, 0x20, offset);
    GDL_XFIELD(h, x, 0x2C, dummy2);
}

static void CritTypeFromDisc(void *hp, const char *x)
{
    struct crit_type *h = hp;

    gdl_xcopy(h, x, 0x120);
    h->desc = (struct crit_desc *)(uintptr_t)gdl_xword(x, 0x120);
    h->moves = (struct crit_move *)(uintptr_t)gdl_xword(x, 0x124);
    h->patterns = (struct crit_pattern *)(uintptr_t)gdl_xword(x, 0x128);
    h->colnodes = (struct crit_colnode *)(uintptr_t)gdl_xword(x, 0x12C);
    h->header = (struct crit_header *)(uintptr_t)gdl_xword(x, 0x130);
    h->addanim = (struct crit_addanim *)(uintptr_t)gdl_xword(x, 0x134);
    h->atreehdr = (struct atreeheader *)(uintptr_t)gdl_xword(x, 0x138);
    GDL_XFIELD(h, x, 0x13C, dummy2);
}

/* critter.h: the three tables with pointer slots get host copies, in the
 * game heap after the file (they last as long as it does). The other
 * tables have none and stay in the file. */
static void CritterHostTables(struct crit_header *h)
{
    h->critdesc = CritterHostArray(h->critdesc, h->ncritdesc, CRIT_DESC_DISC,
                                   sizeof(struct crit_desc), CritDescFromDisc);
    h->crittypes = CritterHostArray(h->crittypes, h->ncrittypes, CRIT_TYPE_DISC,
                                    sizeof(struct crit_type), CritTypeFromDisc);
    h->addanim = CritterHostArray(h->addanim, h->naddanim, CRIT_ADDANIM_DISC,
                                  sizeof(struct crit_addanim), CritAddanimFromDisc);
}
#endif

void CritterInitHeader(struct crit_header *h, void *data)
{
    int i;

    if (!h->initialized) {
        MBSetupWad(&h->wad, data);
        h->sfx = MBGetFromWad(&h->wad, TAG(0), &h->nsfx);
        h->damage = MBGetFromWad(&h->wad, TAG(1), &h->ndamage);
        h->moves = MBGetFromWad(&h->wad, TAG(2), &h->nmoves);
        h->patterns = MBGetFromWad(&h->wad, TAG(3), &h->npatterns);
        h->colnodes = MBGetFromWad(&h->wad, TAG(4), &h->ncolnodes);
        h->critdesc = MBGetFromWad(&h->wad, TAG(5), &h->ncritdesc);
        h->crittypes = MBGetFromWad(&h->wad, TAG(6), &h->ncrittypes);
        h->addanim = MBGetFromWad(&h->wad, TAG(7), &h->naddanim);
        CritterHostTables(h);
        if (!h->crittypes)
            FatalErrorC(lbl_0011BFBC, 0x800000);
        h->initialized = 1;
    }
    for (i = 0; i < h->ncritdesc; i++)
        h->critdesc[i].model = -1;
    for (i = 0; i < h->ncrittypes; i++)
        h->crittypes[i].addanim = 0;
    for (i = 0; i < h->naddanim; i++) {
        struct crit_addanim *a = &h->addanim[i];
        struct crit_type *t;
        struct crit_addanim *p;

        if (a->type > h->ncrittypes) {
            AudioEndGame(lbl_0011BFD8, a->type, h->ncrittypes);
        } else {
            t = &h->crittypes[a->type];
            if (t->addanim) {
                p = t->addanim;
                while (p->next)
                    p = p->next;
                p->next = a;
            } else {
                t->addanim = a;
            }
        }
    }
}

void CritterInitSfx(struct crit_header *h, int idx, struct atreelist *list)
{
    struct crit_sfx *sfx;
    char buf[32];

    if (idx < 0)
        return;
    sfx = &h->sfx[idx];
    if (sfx->sfxidx < 0) {
        if (sfx->flags & 0xf000100) {
            if (sfx->fxdesc[0]) {
                int model;

                sfx->sfxidx = FindTexMod(list, sfx->fxdesc, 0);
                if (sfx->sfxidx <= 0) {
                    model = AtreeModel(list);
                    sfx->sfxidx = MBOX_FindTexture_Sub(sfx->fxdesc, 0, model, model, -1);
                }
                if (sfx->sfxidx <= 0)
                    sfx->sfxidx = MBOX_FindTexture(sfx->fxdesc, 0);
            } else {
                sfx->sfxidx = -1;
            }
        } else {
            sfx->sfxidx = InitCustomEffect(list, sfx->fxdesc, sfx->zmod, sfx->alphamod);
        }
    }
    if (sfx->sndidx < 0) {
        if (sfx->snddesc[0]) {
            sprintf(buf, sfx->snddesc, level_data->name[0]);
            sfx->sndidx = AudioFindSound(buf, 0, 1);
        } else {
            sfx->sndidx = -1;
        }
    }
    CritterInitSfx(h, sfx->nextfxidx, list);
}
