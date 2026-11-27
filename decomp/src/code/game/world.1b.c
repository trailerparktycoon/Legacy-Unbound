/* code\game\world.c, InitWorldInfo (0x8C980-0x8CC70), between world.c and
 * world_2.c. Non-matching (nonmatching.txt; docs/matching.md, Parked): the
 * original keeps `format` in a stack slot (ours keeps it in ebp, 12 bytes
 * longer); everything else, including the worldmax/worldsize scheduling,
 * matches. The Xbox build keeps the original bytes; the non-matching and
 * 64-bit builds compile this.
 *
 * A world file (WORLDHEADER and its tables) is read whole and used in place.
 * Three of its tables hold structs with pointer fields that don't fit the
 * file's 4-byte slots on 64-bit builds:
 *   worldobj (0x3C): parent holds the object's MB flags until
 *     CreateWorldNode sets the parent; nodeptr is set at run time (1 marks
 *     a box object);
 *   iteminfo rows (0x50): header, set by InitItemInfoData;
 *   worldanim (0x10): seqinfo, an offset from the header, rebased here.
 * There those three get host copies (WorldHost below) and winfo points at
 * them; everything else (collision triangles, the grid, item instances,
 * locators, the world psys, the anim header) has no pointer fields, or
 * keeps offsets (anim.h), and stays in the file. */
#include "shared/world.h"
#include "game/anim.h"
#include "game/items.h"

void AudioEndGame(void);
#define printf ((void (*)())AudioEndGame)

void *AllocMem(int amount);
void InitDynobjGrid(void);
struct animheader *SetupAnimHeader(uintptr_t addr, struct animheader *newheader);
void InitAnimData(struct animdata *data, struct animseqinfo *animseq);

struct coltri {
    short miny;
    short maxy;
    float scale;
    float norm[3];
    float V1[3];
    short v2x;
    short v2z;
    short v3x;
    short v3z;
};

extern int lbl_00B891A0;            /* memory in use, in bytes */
extern char lbl_0012C108[];         /* "---- ALLOC World Data [%dK]\n" */

typedef char worldanim_size_check[(!GDL_PTR32 || sizeof(struct worldanim) == 0x10) ? 1 : -1];
typedef char iteminfo_row_size_check[(!GDL_PTR32 || sizeof(struct iteminfo_row) == 0x50) ? 1 : -1];

#if GDL_PTR32
#define WorldHost(winfo, whdr)
#else
#include <stdlib.h>

/* The disc layouts: the size of each record and, for iteminfo rows, the
 * bytes before the pointer (the same offsets in the host struct). */
#define WOBJ_DISC 0x3C
#define ITEMINFO_DISC 0x50
#define ITEMINFO_PLAIN 0x4C
#define WANIM_DISC 0x10

typedef char iteminfo_row_plain_check[offsetof(struct iteminfo_row, header) >= ITEMINFO_PLAIN &&
                                      offsetof(struct iteminfo_row, activeon) == 0x4A ? 1 : -1];
typedef char worldanim_plain_check[offsetof(struct worldanim, frame) == 0x08 ? 1 : -1];

/* The host copies for WorldInfo and ColWorldInfo, and the file they came
 * from. They live outside the game heap and are replaced when a world is
 * set up afresh. */
static struct worldhost {
    struct WORLDHEADER *whdr;
    struct worldobj *wobjs;
    struct iteminfo_row *iteminfo;
    struct worldanim *worldanims;
} world_hosts[2];

static void WorldObjFromDisc(struct worldobj *h, const char *x)
{
    GDL_XFIELD(h, x, 0x00, desc);
    GDL_XFIELD(h, x, 0x10, flags);
    GDL_XFIELD(h, x, 0x14, triggertype);
    GDL_XFIELD(h, x, 0x16, triggerstate);
    GDL_XFIELD(h, x, 0x17, ptriggerstate);
    /* Both slots hold plain values on the disc (MB flags, and 0 or 1),
     * which the code reads back as int. */
    h->parent = (struct worldobj *)(uintptr_t)gdl_xword(x, 0x18);
    GDL_XFIELD(h, x, 0x1C, pos);
    h->nodeptr = (struct mbnode *)(uintptr_t)gdl_xword(x, 0x28);
    GDL_XFIELD(h, x, 0x2C, nextidx);
    GDL_XFIELD(h, x, 0x2E, childidx);
    GDL_XFIELD(h, x, 0x30, rad);
    GDL_XFIELD(h, x, 0x34, checked);
    GDL_XFIELD(h, x, 0x35, nocol);
    GDL_XFIELD(h, x, 0x36, nctris);
    GDL_XFIELD(h, x, 0x38, ctriidx);
}

static void WorldAnimFromDisc(struct worldanim *h, const char *x, struct WORLDHEADER *whdr)
{
    gdl_xcopy(h, x, 0x0C);
    /* The anim loop's rebase, done here: the host field can hold the
     * pointer, and 0x8000 tells that loop it is done. */
    if (!(h->flags & 0x8000)) {
        h->seqinfo = (struct animseqinfo *)((char *)whdr + (int32_t)gdl_xword(x, 0x0C));
        h->flags |= 0x8000;
    }
}

/* Points winfo's object, item info and world anim tables at host copies of
 * the file's. A world set up again while it is still the inited one keeps
 * the copies it has, as the original keeps its in-place changes. */
static void WorldHost(struct WORLDINFO *winfo, struct WORLDHEADER *whdr)
{
    struct worldhost *wh = &world_hosts[winfo == &WorldInfo ? 0 : 1];
    char *x;
    int i;

    if (winfo->inited && wh->whdr == whdr) {
        winfo->wobjs = wh->wobjs;
        winfo->iteminfo = (struct iteminfo *)wh->iteminfo;
        return;
    }
    free(wh->wobjs);
    free(wh->iteminfo);
    free(wh->worldanims);
    wh->whdr = whdr;
    wh->wobjs = calloc(whdr->nwobjs > 0 ? whdr->nwobjs : 1, sizeof(struct worldobj));
    wh->iteminfo = calloc(whdr->niteminfos > 0 ? whdr->niteminfos : 1, sizeof(struct iteminfo_row));
    wh->worldanims = calloc(whdr->nworldanims > 0 ? whdr->nworldanims : 1, sizeof(struct worldanim));
    x = (char *)whdr + whdr->wobjoffset;
    for (i = 0; i < whdr->nwobjs; i++)
        WorldObjFromDisc(&wh->wobjs[i], x + i * WOBJ_DISC);
    /* The header is set by InitItemInfoData. */
    x = (char *)whdr + whdr->iteminfooffset;
    for (i = 0; i < whdr->niteminfos; i++)
        gdl_xcopy(&wh->iteminfo[i], x + i * ITEMINFO_DISC, ITEMINFO_PLAIN);
    if ((whdr->worldformat & 0xF00BAB00) == 0xF00BAB00 && (whdr->worldformat & 0xFF) >= 1 &&
        whdr->animheaderoffset) {
        x = (char *)whdr + whdr->worldanimoffset;
        for (i = 0; i < whdr->nworldanims; i++)
            WorldAnimFromDisc(&wh->worldanims[i], x + i * WANIM_DISC, whdr);
    }
    winfo->wobjs = wh->wobjs;
    winfo->iteminfo = (struct iteminfo *)wh->iteminfo;
}
#endif

struct worldobj *InitWorldInfo(struct WORLDINFO *winfo, struct WORLDHEADER *whdr)
{
    int memstart;
    int format;
    int i;

    memstart = lbl_00B891A0;
    winfo->wobjs = (struct worldobj *)((char *)whdr + whdr->wobjoffset);
    winfo->ctris = (struct coltri *)((char *)whdr + whdr->ctrioffset);
    winfo->gridrow = (struct GRIDROW *)((char *)whdr + whdr->gridrowoffset);
    winfo->grid = (struct GRIDENTRY *)((char *)whdr + whdr->gridentryoffset);
    winfo->gridobjlist = (char *)whdr + whdr->gridlistoffset;
    winfo->iteminfo = (struct iteminfo *)((char *)whdr + whdr->iteminfooffset);
    winfo->iteminst = (struct iteminst *)((char *)whdr + whdr->iteminstoffset);
    winfo->locators = (struct locator *)((char *)whdr + whdr->locatoroffset);
    WorldHost(winfo, whdr);
    winfo->nwobjs = whdr->nwobjs;
    winfo->nctris = whdr->nctris;
    winfo->niteminfos = whdr->niteminfos;
    winfo->niteminsts = whdr->niteminsts;
    winfo->nlocators = whdr->nlocators;
    for (i = 0; i < 3; i++)
        winfo->worldmin[i] = whdr->worldmin[i];
    ((int *)winfo->worldmax)[0] = ((int *)whdr->worldmax)[0];
    ((int *)winfo->worldmax)[1] = ((int *)whdr->worldmax)[1];
    ((int *)winfo->worldmax)[2] = ((int *)whdr->worldmax)[2];
    winfo->worldsize[0] = winfo->worldmax[0] - winfo->worldmin[0];
    winfo->worldsize[1] = winfo->worldmax[1] - winfo->worldmin[1];
    winfo->worldsize[2] = winfo->worldmax[2] - winfo->worldmin[2];
    for (i = 0; i < 3; i++)
        winfo->worldcenter[i] = winfo->worldsize[i] * 0.5 + winfo->worldmin[i];
    winfo->gridsize = whdr->gridsize;
    winfo->invgridsize = whdr->gridsize != 0.0f ? 1.0 / whdr->gridsize : 0.0;
    winfo->gridnumx = whdr->gridnumx;
    winfo->gridnumz = whdr->gridnumz;
    winfo->checknum = 1;
    InitDynobjGrid();
    winfo->coltrichecked = AllocMem(whdr->nctris);
    for (i = 0; i < whdr->nctris; i++)
        winfo->coltrichecked[i] = 0;

    format = whdr->worldformat;
    if ((format & 0xF00BAB00) == 0xF00BAB00) {
        format &= 0xFF;
        if (format >= 1 && whdr->animheaderoffset) {
            if (!WorldInfo.inited)
                winfo->animheader = SetupAnimHeader((uintptr_t)whdr + whdr->animheaderoffset, 0);
#if GDL_PTR32
            winfo->worldanims = (struct worldanim *)((char *)whdr + whdr->worldanimoffset);
#else
            winfo->worldanims = world_hosts[winfo == &WorldInfo ? 0 : 1].worldanims;
#endif
            winfo->nworldanims = whdr->nworldanims;
            winfo->animdata = AllocMem(whdr->nworldanims * sizeof(struct animdata));
            for (i = 0; i < winfo->nworldanims; i++) {
                if (!(winfo->worldanims[i].flags & 0x8000)) {
                    winfo->worldanims[i].seqinfo =
                        (struct animseqinfo *)((char *)winfo->worldanims[i].seqinfo + (intptr_t)whdr);
                    winfo->worldanims[i].flags |= 0x8000;
                }
                InitAnimData(&winfo->animdata[i], winfo->worldanims[i].seqinfo);
                winfo->worldanims[i].state = 0x101;
                winfo->wobjs[winfo->worldanims[i].wobjidx].flags |= 0x2000000;
            }
            goto anims_done;
        }
    } else {
        format = 0;
    }
    winfo->animheader = 0;
    winfo->worldanims = 0;
    winfo->nworldanims = 0;
    winfo->animdata = 0;
anims_done:
    if (format >= 2 && whdr->worldpsysoffset) {
        winfo->worldpsys = (struct WORLDPSYS *)((char *)whdr + whdr->worldpsysoffset);
        winfo->nworldpsys = whdr->nworldpsys;
    } else {
        winfo->worldpsys = 0;
        winfo->nworldpsys = 0;
    }
    winfo->inited = 1;
    printf(lbl_0012C108, (lbl_00B891A0 - memstart) >> 10);
    return winfo->wobjs;
}
