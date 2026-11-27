/* code\game\world.c, second unit: FindWORLDOBJ to InitWorlds
 * (0x8CC70-0x8D420) and the file's .bss. InitWorldInfo before them and
 * FindWorldAnimNode after them are world.1b.c and world_3.c, non-matching. */
#include <string.h>
#include "shared/world.h"
#include "game/anim.h"

struct fileinfo {
    void *complete;
    char *destbuf;
    int destbufsize;
    int bytes_read;
    int done;
};

void AudioEndGame(void);
#define printf ((void (*)())AudioEndGame)

int FileExists(char *dir, char *name);
int FileSize(const char *dir, const char *name);
int BytesFree(void);
struct fileinfo *StartFileRead(const char *dir, const char *name, int start, int destbufsize,
                               char *destbuf, void (*complete)(struct fileinfo *));
int MBOX_AllocModel(char *dir);
int MBOX_FindTexture_Sub(char *name, struct TEXDEF **tex, int mbidx_min, int mbidx_max, int err);
void MBOX_BGLoadModelStart(char *dir, int model);
void MBOX_BGLoadModelDone(void);
void *AllocMem(int amount);
void SetupAtreeList(struct atreelist *list, int model, int index);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);
void MBTreeSetAltTex(struct mbnode *node, int texchangeidx, int texaltidx, int subtree);
struct mbnode *MBNewNode(struct mbnode *parent, float (*mat)[4], int type);
struct worldobj *InitWorldInfo(struct WORLDINFO *winfo, struct WORLDHEADER *whdr);
void NewWorldObject(struct worldobj *root, struct worldobj *wobj, struct worldobj *parent);

extern struct worldobj *WorldBase;
extern struct mbnode *MBObjectParentNode;
extern float unitmat[4][4];
extern struct fileinfo *world_finfo;
extern int world_mem_size;
extern int worldanim_mem_size;
extern int worldobj_mem_size;
extern char WorldDir[];

static int WorldDisplay = 0;
static int world_load_state = 0;
static struct fileinfo *atree_finfo_001382D8 = 0;
struct worldobj **WorldMBFlags = 0;  /* each object's MB flags, saved */
float (*WorldInitPos)[3] = 0;       /* each object's pos, saved */

extern int lbl_00B891A0;            /* memory in use, in bytes */
extern char lbl_0012C130[];         /* "worlds" */
extern char lbl_0012C138[];         /* "----- WORLD %s, MEM: %d -> " */
extern char lbl_0012C154[];         /* "worlds" */
extern char lbl_0012C15C[];         /* "anim" */
extern char lbl_0012C164[];         /* "anim" */
extern char lbl_0012C16C[];         /* "%d  [WORLD=%dK]\n" */
extern char lbl_0012C180[];         /* "worlds" */
extern char lbl_0012C188[];         /* "worlds" */
extern char lbl_0012C190[];         /* "colworlds" */
extern char lbl_0012C19C[];         /* "colworlds" */
extern char lbl_0012C1A8[];         /* "AAAWHITE" */
extern char lbl_0012C1B4[];         /* "anim" */
extern char lbl_0012C1BC[];         /* "anim" */
extern char lbl_0012C1C4[];         /* "---- ALLOC World Save State [%dK]\n" */
struct worldobj *FindWORLDOBJ(struct worldobj *wobj, char *desc)
{
    struct worldobj *found;

    while (wobj) {
        if (strcmp(desc, wobj->desc) == 0)
            return wobj;
        if (wobj->childidx >= 0) {
            found = FindWORLDOBJ(&WorldBase[wobj->childidx], desc);
            if (found)
                return found;
        }
        if (wobj->nextidx < 0)
            break;
        wobj = &WorldBase[wobj->nextidx];
    }
    return 0;
}

struct worldobj *FindWorldObject(char *desc)
{
    return FindWORLDOBJ(WorldBase, desc);
}

int StartWorldLoad(char *dir)
{
    int before;
    int mem;
    int size;

    world_mem_size = 0;
    worldanim_mem_size = 0;
    worldobj_mem_size = 0;
    if (!dir || !FileExists(dir, lbl_0012C130)) {
        world_load_state = -1;
        return -1;
    }
    before = BytesFree();
    WorldInfo.model = MBOX_AllocModel(dir);
    worldobj_mem_size += before - BytesFree();
    mem = lbl_00B891A0;
    printf(lbl_0012C138, dir, mem);
    size = FileSize(dir, lbl_0012C154);
    WorldHeader = AllocMem(size);
    world_mem_size += size;
    world_load_state = 0;
    WorldInfo.whitetex = 0;
    ColWorldHeader = 0;
    strcpy(WorldDir, dir);
    if (FileExists(dir, lbl_0012C15C)) {
        size = FileSize(dir, lbl_0012C164);
        WorldInfo.atreelist = AllocMem(size);
        worldanim_mem_size += size;
    } else {
        WorldInfo.atreelist = 0;
    }
    printf(lbl_0012C16C, lbl_00B891A0, (lbl_00B891A0 - mem) >> 10);
    return WorldInfo.model;
}

/* world.c's static BGLoadWorldFile is identical to critter.c's
 * CritterBGLoadFile, and /OPT:ICF folded the two into that one copy. */
void CritterBGLoadFile(struct fileinfo *finfo);
#define BGLoadWorldFile CritterBGLoadFile

int LoadWorldDone(int abort)
{
    int size;

    if (world_load_state < 0)
        return 1;
    switch (world_load_state) {
    case 0:
        if (WorldHeader) {
            size = FileSize(WorldDir, lbl_0012C180);
            world_finfo = StartFileRead(WorldDir, lbl_0012C188, 0, size, (char *)WorldHeader,
                                        BGLoadWorldFile);
            world_load_state = 1;
        } else {
            world_load_state = 2;
        }
        return 0;
    case 1:
        if (!world_finfo->done)
            return 0;
        world_finfo->done = -1;
        world_load_state = abort ? 100 : 2;
        return 0;
    case 2:
        if (ColWorldHeader) {
            size = FileSize(WorldDir, lbl_0012C190);
            world_finfo = StartFileRead(WorldDir, lbl_0012C19C, 0, size, (char *)ColWorldHeader,
                                        BGLoadWorldFile);
            world_load_state = 3;
        } else {
            world_load_state = 4;
        }
        return 0;
    case 3:
        if (world_finfo->done) {
            world_finfo->done = -1;
            world_load_state = abort ? 100 : 4;
        }
        return 0;
    case 4:
        WorldInfo.whitetex = MBOX_FindTexture_Sub(lbl_0012C1A8, 0, WorldInfo.model, WorldInfo.model, 1);
        world_load_state = 5;
        break;
    }
    return 1;
}

void WorldLoadModelStart(char *dir)
{
    MBOX_BGLoadModelStart(dir, WorldInfo.model);
}

void WorldLoadModelDone(void)
{
    MBOX_BGLoadModelDone();
}

int StartLoadWorldAnim(char *dir)
{
    int size;

    if (WorldInfo.atreelist) {
        size = FileSize(dir, lbl_0012C1B4);
        atree_finfo_001382D8 = StartFileRead(dir, lbl_0012C1BC, 0, size, (char *)WorldInfo.atreelist,
                                             BGLoadWorldFile);
        return 1;
    }
    return 0;
}

int FinishLoadWorldAnim(void)
{
    if (atree_finfo_001382D8->done) {
        atree_finfo_001382D8->done = -1;
        SetupAtreeList(WorldInfo.atreelist, WorldInfo.model, -1);
        return 1;
    }
    return 0;
}

void ToggleWorldDisplay(void)
{
    if (ColWorldHeader) {
        switch (WorldDisplay) {
        case 1:
            WorldDisplay = 2;
            break;
        case 2:
            WorldDisplay = 3;
            break;
        default:
            WorldDisplay = 1;
            break;
        }
    } else {
        WorldDisplay = 1;
    }
    if (WorldRoot) {
        if (WorldDisplay & 1)
            MBTreeClearFlags(WorldRoot, 2, 0);
        else
            MBTreeSetFlags(WorldRoot, 2, 0);
    }
    if (ColWorldRoot) {
        if (WorldDisplay & 2)
            MBTreeClearFlags(ColWorldRoot, 2, 0);
        else
            MBTreeSetFlags(ColWorldRoot, 2, 0);
    }
}

void WorldSaveInitState(void)
{
    int mem = lbl_00B891A0;
    int i;

    /* Each object's parent slot (its MB flags, a pointer wide). */
    WorldMBFlags = AllocMem(WorldHeader->nwobjs * sizeof(*WorldMBFlags));
    WorldInitPos = AllocMem(WorldHeader->nwobjs * 12);
    for (i = 0; i < WorldInfo.nwobjs; i++) {
        WorldMBFlags[i] = WorldInfo.wobjs[i].parent;
        WorldInitPos[i][0] = WorldInfo.wobjs[i].pos[0];
        WorldInitPos[i][1] = WorldInfo.wobjs[i].pos[1];
        WorldInitPos[i][2] = WorldInfo.wobjs[i].pos[2];
    }
    printf(lbl_0012C1C4, (lbl_00B891A0 - mem) >> 10);
}

void WorldRestoreInitState(void)
{
    int i;

    if (WorldMBFlags && WorldInitPos) {
        for (i = 0; i < WorldInfo.nwobjs; i++) {
            WorldInfo.wobjs[i].flags &= 0xC31FFFFF;
            WorldInfo.wobjs[i].parent = WorldMBFlags[i];
            WorldInfo.wobjs[i].pos[0] = WorldInitPos[i][0];
            WorldInfo.wobjs[i].pos[1] = WorldInitPos[i][1];
            WorldInfo.wobjs[i].pos[2] = WorldInitPos[i][2];
        }
        for (i = 0; i < WorldInfo.nworldanims; i++) {
            if (WorldInfo.animdata[i].seq)
                WorldInfo.worldanims[i].frame = 0;
        }
    }
}

void NewWorld(void)
{
    WorldDisplay = 0;
    if (WorldHeader) {
        WorldBase = InitWorldInfo(&WorldInfo, WorldHeader);
        WorldSaveInitState();
        CurWorldRoot = WorldRoot;
        NewWorldObject(WorldBase, WorldBase, 0);
        MBTreeSetFlags(WorldRoot, 0x1000, 1);
        WorldDisplay = 1;
    } else {
        WorldBase = 0;
    }
    if (ColWorldHeader) {
        ColWorldBase = InitWorldInfo(&ColWorldInfo, ColWorldHeader);
        CurWorldRoot = ColWorldRoot;
        NewWorldObject(ColWorldBase, ColWorldBase, 0);
        MBTreeSetAltTex(ColWorldRoot, -2, WorldInfo.whitetex, 1);
        WorldDisplay = 2;
    } else {
        ColWorldBase = 0;
    }
    WorldDisplay--;
    ToggleWorldDisplay();
}

void ResetWorlds(struct mbnode *parent)
{
    if (!parent)
        parent = MBObjectParentNode;
    WorldRoot = MBNewNode(parent, unitmat, 1);
    ColWorldRoot = MBNewNode(parent, unitmat, 1);
}

void InitWorlds(void)
{
    WorldRoot = 0;
    ColWorldRoot = 0;
    WorldHeader = 0;
    ColWorldHeader = 0;
    WorldInfo.model = -1;
    ColWorldInfo.model = -1;
    WorldInfo.inited = 0;
    ColWorldInfo.inited = 0;
    WorldMBFlags = 0;
    WorldInitPos = 0;
}

/* FindWorldAnimNode (0x8D420) follows in world_3.c. */
