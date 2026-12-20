/* The game's model files in the host layout, on 64-bit builds.
 *
 * A model's geometry file is read whole into the game heap (MBOX_LoadModel*),
 * and SetupModel then turns the MODELHEADER's and ROMOBJECTs' 4-byte offsets
 * into pointers in place. On aarch64 those structs have 8-byte pointers, so
 * the file's layout doesn't match the C one at all, and later code stores
 * host pointers into them (ROMTEX.TexDef, MODELHEADER.texinfo).
 *
 * SetupModel has no C in the decomp yet (a parked draft in mb_model.2.c), so
 * the Switch defines it here. Instead of rebasing in place it builds host
 * copies of the three structs that hold pointers (MODELHEADER, the
 * ROMOBJECT array, the ROMTEX array) from generated field tables
 * (tools/scripts/gen_layouts.py, layouts.c), and points the model at them.
 * Everything without pointers (OBJDEF, TEXDEF, SUBOBJECT, the geometry and
 * texture data) stays in the loaded block, in the Xbox layout, and the host
 * pointers point into it. ROMTEX.TexBase keeps the file's offset:
 * pbSetupTexture adds tex_start to it, as on the Xbox.
 *
 * The copies live outside the game heap, one set per model slot, and are
 * freed when the slot is set up again.
 *
 * A model can be loaded again into the same slot (MBOX_LoadModelFixed with
 * a fixed slot, the player's models after a game over, or the background
 * loader). Both read the geometry file into info->header, which after the
 * first SetupModel is the host copy of the header, only
 * sizeof(MODELHEADER) bytes (0xD8 on aarch64): the read overran it and
 * corrupted the C heap (pc64's game-over reload). gdl_model_reload, called
 * from those loaders before the read (src/game/patches.txt), puts the
 * loaded block back in info->header, as it is on the Xbox, where
 * SetupModel rebases the block in place. */
#include <stdint.h>
#include <stdio.h>

#include "layouts.h"
#include "mb/mb_model.h"
#include "mb/mb_objects.h"

/* mb_model.h declares strncpy and bsearch with 32-bit sizes, which
 * <string.h> and <stdlib.h> would contradict, so neither is included. */
void *calloc(size_t n, size_t size);
void free(void *p);
/* The host copies are host targets (xdk_mem.c): game memory points at them,
 * and a live copy keeps each console's own (docs/livecopy.md). */
void *gdl_host_calloc(size_t count, size_t size);
void gdl_host_free(void *p);
static void *host_calloc(size_t n, size_t size)
{
    return gdl_host_calloc(n, size);
}
static void host_free(void *p)
{
    gdl_host_free(p);
}
void abort(void);
char *getenv(const char *name);
#ifdef _MSC_VER
void *memcpy(void *dst, const void *src, size_t n);
#pragma intrinsic(memcpy)
#else
#define memcpy __builtin_memcpy
#endif

extern const GdlLayout gdl_layout_MODELHEADER, gdl_layout_ROMTEX, gdl_layout_ROMOBJECT;

#define GDL_MODEL_SLOTS 256
#define GDL_MODEL_VERSION 0xF00B000Du

static struct {
    unsigned char *blob; /* the loaded block SetupModel last expanded */
    MODELHEADER *header;
    ROMOBJECT *romobjs;
    ROMTEX *romtexs;
} slots[GDL_MODEL_SLOTS];

void gdl_layout_expand(const GdlLayout *l, const void *src, void *dst)
{
    const unsigned char *s = src;
    unsigned char *d = dst;

    for (unsigned i = 0; i < l->nfields; i++) {
        const GdlField *f = &l->fields[i];
        if (f->kind == GDL_FIELD_PTR) {
            for (uint32_t k = 0; k < f->count; k++) {
                uint32_t w;
                uintptr_t v;
                memcpy(&w, s + f->xoff + 4 * k, 4);
                v = w;
                memcpy(d + f->hoff + sizeof(void *) * k, &v, sizeof v);
            }
        } else {
            memcpy(d + f->hoff, s + f->xoff, f->xsize);
        }
    }
}

/* Host copies of n structs laid out back to back in the file at off. */
static void *expand_array(const GdlLayout *l, const unsigned char *blob, uintptr_t off, uint32_t n)
{
    unsigned char *a = host_calloc(n ? n : 1, l->hsize);

    for (uint32_t i = 0; a && i < n; i++)
        gdl_layout_expand(l, blob + off + (uintptr_t)i * l->xsize, a + (size_t)i * l->hsize);
    return a;
}

/* An offset in the loaded block as a host pointer. The original SetupModel
 * (mb_model.8.c) adds the header's address to every offset, 0 included,
 * so an offset of 0 is the block's start, not NULL, and nothing in the
 * game tests these pointers for NULL afterwards. The one zero test,
 * "SubObjCnt <= 1 || SubObjPtr", reads the file's offset before it is
 * rebased, here as there. A model with one subobject has SubObjPtr 0, and
 * pbSendObjTexturesSub still reads sub->TexIdx once after its only
 * texture (the value goes unused): on the Xbox that read lands in the
 * header; as NULL it faulted at address 0x2 (hardware run 39, pc64's
 * crash at pb_objects.c:146). */
/* Before a load into model's slot: if info->header is still this slot's
 * host copy, point it back at the loaded block, so the file read lands
 * there and not in the copy. */
void gdl_model_reload(int model)
{
    MBV_MODELINFO *info;

    if (model < 0 || model >= GDL_MODEL_SLOTS)
        return;
    info = &MODELS(pbg)->info[model];
    if (slots[model].header && info->header == slots[model].header)
        info->header = (MODELHEADER *)slots[model].blob;
}

#define AT(blob, off) ((void *)((unsigned char *)(blob) + (uintptr_t)(off)))

/* Models set up so far: a rollback can't go back across one, since the
 * host copies here aren't in a snapshot (src/game/netstate.c). */
unsigned gdl_model_setups;

void SetupModel(int model, char *name)
{
    PBGLOBAL *pbg_p = pbg;
    MBV_MODELINFO *info = &MODELS(pbg_p)->info[model];
    unsigned char *blob = (unsigned char *)info->header;
    MODELHEADER *mh;
    ROMOBJECT *ro;
    unsigned int i;
    int j;

    {
        /* Rollback: a load can't be gone back across; first every pad
         * before it must be the real one (src/game/rollback.c). */
        void gdl_rollback_barrier(void);
        gdl_rollback_barrier();
    }
    gdl_model_setups++;
    if (model < 0 || model >= GDL_MODEL_SLOTS) {
        printf("gdl: SetupModel: model %d out of range\n", model);
        return;
    }
    if (slots[model].header && blob == (unsigned char *)slots[model].header) {
        /* The file was read into the host copy: the heap is already
         * overrun. A loader is missing its gdl_model_reload call. */
        printf("gdl: SetupModel: model %d=%.32s was loaded into its host header copy "
               "(a reload without gdl_model_reload)\n", model, name);
        fflush(stdout);
        abort();
    }
    host_free(slots[model].header);
    host_free(slots[model].romobjs);
    host_free(slots[model].romtexs);
    mh = host_calloc(1, gdl_layout_MODELHEADER.hsize);
    if (!mh) {
        printf("gdl: SetupModel: out of memory\n");
        return;
    }
    gdl_layout_expand(&gdl_layout_MODELHEADER, blob, mh);
    if ((uint32_t)(uintptr_t)mh->Version != GDL_MODEL_VERSION)
        printf("gdl: model[%d]=%.32s has version %08X, not %08X\n", model, mh->ModelName,
               (unsigned)(uintptr_t)mh->Version, GDL_MODEL_VERSION);
    strncpy(mh->ModelName, name, 0x20);
    mh->ModelName[0x1f] = 0;

    mh->romobjs = expand_array(&gdl_layout_ROMOBJECT, blob, (uintptr_t)mh->romobjs, mh->romobj_cnt);
    mh->romtexs = expand_array(&gdl_layout_ROMTEX, blob, (uintptr_t)mh->romtexs, mh->romtex_cnt);
    mh->texdefs = AT(blob, mh->texdefs);
    mh->objdefs = AT(blob, mh->objdefs);
    mh->geom = AT(blob, mh->geom);
    mh->subobjs = AT(blob, mh->subobjs);
    mh->obj_end = AT(blob, mh->obj_end);
    mh->texbits = AT(blob, mh->texbits);
    mh->tex_start = (unsigned int *)(blob + info->geo_size);
    mh->tex_end = (unsigned int *)(blob + info->geo_size + info->tex_size);
    for (j = (int)mh->texdef_cnt - 1; j >= 0; j--) {
        if (mh->texdefs[j].Name[0])
            break;
        mh->texdef_cnt--;
    }
    for (i = 0; i < mh->romobj_cnt; i++) {
        ro = &mh->romobjs[i];
        ro->ObjDef = 0;
        if (ro->SubObjCnt >= 1 && ro->SubObj0_QWC >= 1 && ro->DataPtr &&
            (ro->SubObjCnt <= 1 || ro->SubObjPtr)) {
            ro->SubObjPtr = AT(blob, ro->SubObjPtr);
            ro->DataPtr = AT(blob, ro->DataPtr);
        } else {
            ro->SubObjCnt = 0;
        }
    }
    for (i = 0; i < mh->objdef_cnt; i++)
        mh->romobjs[mh->objdefs[i].index].ObjDef = &mh->objdefs[i];

    slots[model].blob = blob;
    slots[model].header = mh;
    if (model < 0x15) {
        /* Rollback (src/game/netstate.c): the game writes these in play. */
        void gdl_netstate_host_block(int id, void *p, size_t n); /* netstate_mark.c */
        gdl_netstate_host_block(8 + 2 * model, mh, sizeof(*mh));
        gdl_netstate_host_block(9 + 2 * model, mh->romobjs,
                                (size_t)(mh->romobj_cnt ? mh->romobj_cnt : 1) * gdl_layout_ROMOBJECT.hsize);
        if (getenv("GDL_NETSTATE_ROMTEX")) /* an experiment */
            gdl_netstate_host_block(40 + model, mh->romtexs,
                                    (size_t)(mh->romtex_cnt ? mh->romtex_cnt : 1) * gdl_layout_ROMTEX.hsize);
    }
    slots[model].romobjs = mh->romobjs;
    slots[model].romtexs = mh->romtexs;
    info->header = mh;
}

/* Rollback (src/game/netstate.c): model i's texture bits (a byte per ROM
 * texture, which page it was loaded on), which the draw keeps in step with
 * the texture manager, so a restore leaves them as they are. 0 when slot i
 * holds no model this file set up. */
int gdl_model_texbits(int i, unsigned char **p, unsigned *n)
{
    MBV_MODELINFO *info;

    if (i < 0 || i >= 0x15 || !pbg)
        return 0;
    info = &MODELS(pbg)->info[i];
    if (!info->header || info->header != slots[i].header || !slots[i].header->texbits)
        return 0;
    *p = slots[i].header->texbits;
    *n = slots[i].header->romtex_cnt;
    return 1;
}

/* Rollback: where model i's header holds its texture table (texinfo, the
 * texture manager's video-space nodes, made again when the model's
 * textures are set up again), which a restore leaves as it is. 0 when slot
 * i holds no model this file set up. */
void *gdl_model_texinfo_at(int i)
{
    MBV_MODELINFO *info;

    if (i < 0 || i >= 0x15 || !pbg)
        return 0;
    info = &MODELS(pbg)->info[i];
    if (!info->header || info->header != slots[i].header)
        return 0;
    return &slots[i].header->texinfo;
}
