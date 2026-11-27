// code\mb\mb_particle.cpp, the whole object. Its register-argument statics
// (freePsysMem, allocPsysMem, setAngle, ...) only build as the original did
// with their callers in the same translation unit, so each mb_particle unit
// #includes this file; cc.py drops the functions outside the unit's range and
// statics.txt exports the statics the asm in the other ranges still calls.
// Functions still left as asm sit under #if 0 with a note, or are compiled
// drafts outside every unit's range (cc.py drops them; noted where defined).
extern "C" {
#include "shared/gdl_static.h"
#include "shared/mb_node.h"
#include "mb/ml_lane.h"
#include "mb/pb_modules.h"
}
#include "mb/mb_particle.h"
#include "mb/g3d_prims.h"
#include "mb/mb_window.h"

#undef Errorf
#define Errorf ((void (*)(...))AudioEndGame)

// The scale and limits MBPsysSetPParm applies to each particle parameter.
struct PPARMLIMIT {
    float scale;
    float min;
    float max;
    float def;                  // the parameter's default
};

extern "C" {
void FatalErrorf(char *fmt, ...);
void *AllocMem(int size);
void *memset(void *dst, int c, unsigned int n);
int rand(void);
float inv_sqrtf(float x);
float fqdist(float x, float y);
struct mbnode *MBNewNode(struct mbnode *parent, float (*mat)[4], int type);
struct mbnode *MBPsysFirework(float (*mtx)[4], struct mbnode *parent, float radius, float delay, int count,
                              unsigned int color0, unsigned int color1, unsigned int color2,
                              float width0, float width1, float width2);
struct mbnode *MBPsysFlame(float (*mtx)[4], struct mbnode *parent, float duration, float radius,
                           float length, float *direction);

extern unsigned int ticks_elapsed;
// The object's .bss, in the PDB's order. mb_particle.6.cpp owns it (it
// defines MB_PARTICLE_BSS); the other units see it as external. The psys_clip
// and psys_proj values were file statics (cl then keeps the blit fields in
// registers across MBDrawPsys's stores to them); statics.txt exports them for
// DrawPsysSub's asm and MBDrawPsys's unit.
#ifdef MB_PARTICLE_BSS
GDL_STATIC float psys_proj_left = 0;
GDL_STATIC float psys_projpix_y = 0;
GDL_STATIC float psys_projpix_x = 0;
GDL_STATIC float psys_proj_right = 0;
GDL_STATIC int psys_clip_right = 0;
GDL_STATIC int psys_clip_bot = 0;
GDL_STATIC float psys_proj16pix_x = 0;
GDL_STATIC int psys_clip_left = 0;
GDL_STATIC float psys_proj_bot = 0;
GDL_STATIC float psys_proj16pix_y = 0;
GDL_STATIC float psys_proj_top = 0;
GDL_STATIC int psys_clip_top = 0;
unsigned int psd[8] = {0};      // struct PSYSDEBUG
int psys_num_rendered = 0;
int MBdebugTask = 0;
unsigned int DiagMenuSaveThePsysNode[2] = {0};
int doacorn = 0;
struct mbnode *a_node = 0;
float k2PI_001482A0 = 0;
int done_001482A4 = 0;          // initPresetList's static local
struct mbnode *list_001482A8[100] = {0}; // MBPsysSetDebugNode's static locals
int cnt_00148438 = 0;
int slow_mode_0014843C = 0;     // MBPsysStartFrame's static local
#else
extern float psys_proj_left, psys_projpix_y, psys_projpix_x, psys_proj_right;
extern int psys_clip_right, psys_clip_bot;
extern float psys_proj16pix_x;
extern int psys_clip_left;
extern float psys_proj_bot, psys_proj16pix_y, psys_proj_top;
extern int psys_clip_top;
extern unsigned int psd[8];
extern int psys_num_rendered;
extern int MBdebugTask;
extern unsigned int DiagMenuSaveThePsysNode[2];
extern int doacorn;
extern struct mbnode *a_node;
extern int done_001482A4;
extern struct mbnode *list_001482A8[100];
extern int cnt_00148438;
extern int slow_mode_0014843C;
#endif
// doAcornFunc's firework and flame settings.
extern float lbl_0012DD04, lbl_0012DD08;
extern int lbl_0012DD0C;
extern unsigned int lbl_0012DD10, lbl_0012DD14, lbl_0012DD18;
extern float lbl_0012DD1C, lbl_0012DD20, lbl_0012DD24, lbl_0012DD28, lbl_0012DD2C;
extern char lbl_0012DD9C[];     // default texture names
extern char lbl_0012DDA8[];
int MBOX_FindTexture(char *name, struct TEXDEF **tex);
void MBRemoveNode(struct mbnode *node, int free);
struct mbnode *createPsysNode(float (*mtx)[4], struct mbnode *parent, int world, int dynamic);
void AddPsysObject(float (*mtx)[4], struct mbnode *node);
int MBWorldSphereVisible(float *center_w, float radius);

extern struct mbnode *MBFirstParentNode;
extern struct mbnode *MBObjectParentNode;

extern PSYSINFO lbl_0012D078;   // psi
extern PPARMLIMIT lbl_0012D118[5];
extern WORLDPSYS lbl_0012D1A8[9]; // preset_list
extern char lbl_0012DCA0[];     // freePsysMem: bad block
extern char lbl_0012DCC8[];     // MBRemovePsys: not a psys
extern char lbl_0012DD30[];     // "psys attribute set after start"
extern char lbl_0012DD5C[];     // MBPsysSetPParm: bad parm
extern char lbl_0012DD7C[];     // MBPsysScalePParm: bad parm
extern char lbl_0012DE44[];
extern char lbl_0012DDB8[];     // setWorldParms: old version
extern PSYSDESCRIP lbl_0012DEF0;
extern PSYSDESCRIP lbl_0012DFD8;
}

struct mbnode *MBNewPsysDescrip(float (*const mtx)[4], struct mbnode *parent, int flags, PSYSDESCRIP *descr);

#define psi lbl_0012D078
#define preset_list lbl_0012D1A8

#define CLAMP(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

#define done done_001482A4

// initPresetList (0x97A40, left as asm, Parked in docs/matching.md): it
// matches but for esi and edi, which hold the p_texname bound and the dword
// count the other way round. No unit covers it, so cc.py drops this copy and
// MBInitPsys reaches the asm one. done is its static local (src/bss).
static void initPresetList(void)
{
    int i, n;
    unsigned int sum, *p;

    if (done)
        return;
    i = 9;
    do {
        i--;
        if (preset_list[i].version < 0x101)
            preset_list[i].checksum = 0;
        else {
            sum = 0;
            p = (unsigned int *)&preset_list[i];
            n = 0x4D;
            do {
                if (p >= (unsigned int *)preset_list[i].p_texname && p <= (unsigned int *)(preset_list[i].p_texname + 0x20))
                    sum += ((unsigned char *)p)[0] + ((unsigned char *)p)[1] + ((unsigned char *)p)[2] + ((unsigned char *)p)[3];
                else
                    sum += *p;
                p++;
            } while (--n);
            preset_list[i].checksum = sum ^ 0xAAAA5555;
        }
    } while (i > 0);
    done = 1;
}

static void freePsysMem(void *ptr)
{
    PSYSMEMBLOCK *mb = (PSYSMEMBLOCK *)ptr - 1;
    PSYSMEMBLOCK *next = mb->next;
    PSYSMEMBLOCK *prev = mb->prev;
    int bytes = -mb->bytes;
    int nextbytes = 0;
    int prevbytes = 0;
    int err;
    PSYSMEMBLOCK *n;

    if (!next) {
        if (psi.mempool.last != mb) {
            err = 1;
            goto fail;
        }
        if ((char *)mb + bytes != (char *)psi.mempool.addr + psi.mempool.pool_bytes) {
            err = 0xb;
            goto fail;
        }
    } else {
        if (mb != next->prev) {
            err = 2;
            goto fail;
        }
        if (bytes != (char *)next - (char *)mb) {
            err = 3;
            goto fail;
        }
        nextbytes = next->bytes;
        if (nextbytes <= 0) {
            if (!nextbytes) {
                err = 0xa;
                goto fail;
            }
            next = 0;
        }
    }
    if (!prev) {
        if (psi.mempool.frst != mb) {
            err = 4;
            goto fail;
        }
    } else {
        if (prev->next != mb) {
            err = 5;
            goto fail;
        }
        prevbytes = prev->bytes;
        if (prevbytes <= 0) {
            if (!prevbytes) {
                err = 9;
                goto fail;
            }
            prevbytes = -prevbytes;
            prev = 0;
        } else if (prevbytes != (char *)mb - (char *)prev) {
            err = 6;
            goto fail;
        }
    }
    psi.mempool.free_bytes += bytes;
    psi.mempool.free_cnt++;
    psi.mempool.alloc_cnt--;
    if (next) {
        next = next->next;
        mb->next = next;
        psi.mempool.next = mb;
        if (next)
            next->prev = mb;
        else
            psi.mempool.last = mb;
        bytes += nextbytes;
        psi.mempool.free_cnt--;
    }
    if (prev) {
        n = mb->next;
        prev->next = n;
        psi.mempool.next = prev;
        if (n)
            n->prev = prev;
        else
            psi.mempool.last = prev;
        bytes += prevbytes;
        psi.mempool.free_cnt--;
        mb = prev;
    }
    mb->bytes = bytes;
    mb->id = -1;
    return;
fail:
    FatalErrorf(lbl_0012DCA0, err);
}

static void *allocPsysMem(int size, int id)
{
    PSYSMEMBLOCK *start, *mb, *nb, *n;
    int bytes;

    if (size <= 0 || size > (int)psi.mempool.free_bytes)
        return 0;
    start = psi.mempool.next;
    // The block header plus 15, rounded down to 16: 0x1f on the Xbox, where
    // the header is 0x10 bytes. It is 0x20 on 64-bit hosts, and a literal
    // 0x1f there let the caller's data run over the next block's header.
    size = (int)((size + sizeof(PSYSMEMBLOCK) + 0xf) & ~(size_t)0xf);
    mb = start;
    if (mb->bytes < size) {
        do {
            mb = mb->next;
            if (!mb)
                mb = psi.mempool.frst;
            if (mb == start)
                return 0;
        } while (mb->bytes < size);
    }
    mb->id = id;
    if ((unsigned int)(mb->bytes - size) > sizeof(PSYS)) {
        nb = (PSYSMEMBLOCK *)((char *)mb + size);
        n = mb->next;
        mb->next = nb;
        nb->prev = mb;
        nb->next = n;
        if (n)
            n->prev = nb;
        else
            psi.mempool.last = nb;
        psi.mempool.next = nb;
        nb->bytes = mb->bytes - size;
        mb->bytes = -size;
        psi.mempool.alloc_cnt++;
        psi.mempool.free_bytes -= size;
        return mb + 1;
    }
    n = mb->next;
    if (!n)
        n = psi.mempool.frst;
    psi.mempool.next = n;
    bytes = mb->bytes;
    mb->bytes = -bytes;
    psi.mempool.alloc_cnt++;
    psi.mempool.free_cnt--;
    psi.mempool.free_bytes -= bytes;
    return mb + 1;
}

static inline PSYS **listFindHandle(PSYS *psys, PSYSLIST *plist)
{
    PSYS **pp;

    for (pp = &plist->list; *pp; pp = &(*pp)->next)
        if (*pp == psys)
            break;
    return pp;
}

static inline void listAddPsys(PSYS *psys, PSYSLIST *plist)
{
    plist->cnt++;
    psys->next = plist->list;
    plist->list = psys;
}

static inline void listDelPsys(PSYS *psys, PSYSLIST *plist)
{
    PSYS **pp = listFindHandle(psys, plist);

    plist->cnt--;
    *pp = psys->next;
    psys->next = 0;
}

static void freePsys(PSYS *psys)
{
    listDelPsys(psys, &psi.active);
    listAddPsys(psys, &psi.removeq);
    psys->flags |= 0x8000;
}

extern "C" void MBRemovePsys(struct mbnode *node)
{
    PSYS *psys;

    if (!node)
        return;
    if (node->type != 0xe)
        node = node->child;
    if (node && node->type == 0xe) {
        psys = (PSYS *)node->data.p;
        if (psys->e_phase < 6)
            psys->e_phase = 6;
        return;
    }
    Errorf(lbl_0012DCC8);
}

GDL_STATIC void freeQueuedPsys(void)
{
    PSYS *psys, *next;

    for (psys = psi.removeq.list; psys; psys = next) {
        next = psys->next;
        if (psys->node) {
            psys->node->data.p = 0;
            MBRemoveNode(psys->node, 1);
            psys->node = 0;
        }
        if (!psys->worldname) {
            if (psys->p_lst) {
                freePsysMem(psys->p_lst);
                psys->p_lst = 0;
            }
            freePsysMem(psys);
        }
    }
    psi.removeq.list = 0;
    psi.removeq.cnt = 0;
}

static inline int psysAttribErr(PSYS *psys)
{
    if (psys->e_phase > 1) {
        Errorf(lbl_0012DD30);
        return 1;
    }
    return 0;
}

extern "C" void MBPsysSetETime(struct mbnode *node, float e_life, float e_fade)
{
    PSYS *psys = (PSYS *)node->data.p;

    if (psysAttribErr(psys))
        return;
    psys->e_life = CLAMP(e_life * 30.0, 1.0, 65535.0);
    psys->e_fade = CLAMP(e_fade * 30.0, 0.0, 65535.0);
    psys->flags &= ~1;
    if (e_life < 0.0f) {
        psys->e_life = 0xffff;
        psys->flags |= 2;
    } else if (e_fade < 0.0f) {
        psys->e_fade = 0xffff;
        psys->flags |= 2;
    }
}

extern "C" void MBPsysSetPTime(struct mbnode *node, float p_life, float p_fade)
{
    PSYS *psys = (PSYS *)node->data.p;

    if (psysAttribErr(psys))
        return;
    psys->p_life = CLAMP(p_life * 30.0, 1.0, 255.0);
    psys->p_fade = CLAMP(p_fade * 30.0, 0.0, 255.0);
}

extern "C" void MBPsysSetEOneshot(struct mbnode *node, int particle_count)
{
    PSYS *psys = (PSYS *)node->data.p;

    if (psysAttribErr(psys))
        return;
    psys->flags |= 1;
    psys->p_max = particle_count;
}

extern "C" void MBPsysSetERate4(struct mbnode *node, float a, float b, float c, float d)
{
    PSYS *psys = (PSYS *)node->data.p;

    if (psysAttribErr(psys))
        return;
    psys->e_rate.i.life_start = a / 30.0;
    psys->e_rate.i.life_end = b / 30.0;
    psys->e_rate.i.fade_start = c / 30.0;
    psys->e_rate.i.fade_end = d / 30.0;
}

extern "C" void MBPsysSetEVolume(struct mbnode *node, float width, float height, float depth)
{
    PSYS *psys = (PSYS *)node->data.p;

    if (psysAttribErr(psys))
        return;
    psys->e_vol[0] = width;
    psys->e_vol[1] = height;
    psys->e_vol[2] = depth;
}

extern "C" void MBPsysSetPSpeed(struct mbnode *node, float p_speed)
{
    PSYS *psys = (PSYS *)node->data.p;

    if (psysAttribErr(psys))
        return;
    psys->p_speed = p_speed / 30.0;
}

extern "C" void MBPsysSetEDirection(struct mbnode *node, float x, float y, float z)
{
    PSYS *psys = (PSYS *)node->data.p;

    if (psysAttribErr(psys))
        return;
    psys->e_dir[0] = x;
    psys->e_dir[1] = y;
    psys->e_dir[2] = z;
}

GDL_STATIC void setAngle(PSYS *psys, float a)
{
    if (a < 0.0f)
        psys->e_angle = -1.0f;
    else if (a < 1.0f)
        psys->e_angle = 0.0f;
    else if (a < 359.0f)
        psys->e_angle = a * (3.141592654 / 360.0);
    else
        psys->e_angle = -1.0f;
}

extern "C" void MBPsysSetEAngle(struct mbnode *node, float a)
{
    PSYS *psys = (PSYS *)node->data.p;

    if (psysAttribErr(psys))
        return;
    setAngle(psys, a);
}

extern "C" void MBPsysSetPParm(struct mbnode *node, PSYSPPARMS parm, float a, float b, float c, float d)
{
    PSYS *psys = (PSYS *)node->data.p;
    float scale, min, max;

    if (psysAttribErr(psys))
        return;
    if (parm >= MB_PSYSPPARM_END) {
        Errorf(lbl_0012DD5C, parm);
        return;
    }
    scale = lbl_0012D118[parm].scale;
    min = lbl_0012D118[parm].min;
    max = lbl_0012D118[parm].max;
    psys->p_parms[parm].i.life_start = CLAMP(a * scale, min, max);
    psys->p_parms[parm].i.life_end = CLAMP(b * scale, min, max);
    psys->p_parms[parm].i.fade_start = CLAMP(c * scale, min, max);
    psys->p_parms[parm].i.fade_end = CLAMP(d * scale, min, max);
}

extern "C" void MBPsysScalePParm(struct mbnode *node, PSYSPPARMS parm, float scale)
{
    PSYS *psys = (PSYS *)node->data.p;

    if (psysAttribErr(psys))
        return;
    if (parm >= MB_PSYSPPARM_END) {
        Errorf(lbl_0012DD7C, parm);
        return;
    }
    psys->p_parms[parm].i.life_start *= scale;
    psys->p_parms[parm].i.life_end *= scale;
    psys->p_parms[parm].i.fade_start *= scale;
    psys->p_parms[parm].i.fade_end *= scale;
}

extern "C" void MBPsysSetPTex(struct mbnode *node, unsigned int mbidx)
{
    PBGLOBAL *pbg_p = pbg;
    PSYS *psys = (PSYS *)node->data.p;

    psys->p_texidx = mbidx;
    psys->p_tex = &pbg_p->model_p->info[mbidx >> 16].header->romtexs[mbidx & 0xffff];
}

// The original calls it from setWorldParms rather than inlining it.
#pragma auto_inline(off)
extern "C" void MBPsysSetPTexName(struct mbnode *node, char *name)
{
    MBPsysSetPTex(node, MBOX_FindTexture(name, 0));
}
#pragma auto_inline(on)

#define SETPPARM(k) \
    psys->p_parms[k].i.life_start = lbl_0012D118[k].def; \
    psys->p_parms[k].i.life_end = lbl_0012D118[k].def; \
    psys->p_parms[k].i.fade_start = lbl_0012D118[k].def; \
    psys->p_parms[k].i.fade_end = lbl_0012D118[k].def

GDL_STATIC PSYS *allocPsys(int world)
{
    PBGLOBAL *pbg_p = pbg;
    PSYS *psys;
    int a, xp;

    psi.max_id++;
    if (world) {
        psys = (PSYS *)AllocMem(sizeof(PSYS));
        psi.mempool.world_bytes += sizeof(PSYS);
    } else
        psys = (PSYS *)allocPsysMem(sizeof(PSYS), psi.max_id);
    if (!psys)
        return 0;
    memset(psys, 0, sizeof(PSYS));
    listAddPsys(psys, &psi.active);
    psys->flags |= 0x4000;
    psys->id = psi.max_id;
    psys->e_dir[0] = 0.0f;
    psys->e_dir[2] = 0.0f;
    psys->e_angle = -1.0f;
    psys->e_vol[0] = 0.0f;
    psys->e_vol[1] = 0.0f;
    psys->e_vol[2] = 0.0f;
    psys->e_rate_rand = 0.0f;
    psys->p_life = 20;
    psys->p_fade = 10;
    psys->p_speed = 0.06f;
    psys->e_life = 300;
    psys->e_fade = 300;
    psys->e_dir[1] = 1.0f;
    psys->e_rate.i.life_start = 1.0f;
    psys->e_rate.i.life_end = 1.0f;
    psys->e_rate.i.fade_start = 1.0f;
    psys->e_rate.i.fade_end = 1.0f;
    SETPPARM(0);
    SETPPARM(1);
    SETPPARM(2);
    SETPPARM(3);
    SETPPARM(4);
    if (!psi.default_tex_xp || !psi.default_tex_a) {
        a = MBOX_FindTexture(lbl_0012DD9C, 0);
        xp = MBOX_FindTexture(lbl_0012DDA8, 0);
        if (a) {
            psi.default_tex_a = &pbg_p->model_p->info[a >> 16].header->romtexs[a & 0xffff];
            psi.default_tex_xp = &pbg_p->model_p->info[xp >> 16].header->romtexs[xp & 0xffff];
        } else {
            psi.default_tex_a = pbg_p->model_p->info[0].header->romtexs;
            psi.default_tex_xp = 0;
        }
    }
    psys->p_texidx = 0;
    psys->p_tex = 0;
    return psys;
}

extern "C" struct mbnode *createPsysNode(float (*mtx)[4], struct mbnode *parent, int world, int dynamic)
{
    struct mbnode *node;
    PSYS *psys;

    if (psi.debug == -1)
        return 0;
    node = MBNewNode(parent, mtx, 0xe);
    if (!node)
        return 0;
    psys = allocPsys(world);
    if (!psys) {
        node->data.p = 0;
        MBRemoveNode(node, 1);
        return 0;
    }
    node->data.p = psys;
    psys->node = node;
    if (dynamic) {
        if (dynamic == -1)
            psys->flags |= 0x80;
        else if (dynamic == -2)
            psys->flags |= 0x40;
        else
            psys->flags |= 0xc0;
    }
    psys->e_last_time = psi.current_time;
    psys->e_phase = 0;
    psys->max_dist = 10.0f;
    return node;
}

extern "C" struct mbnode *MBNewPsysDefault(float (*mtx)[4], struct mbnode *parent, int flags, int dynamic)
{
    struct mbnode *node;

    if (!parent)
        parent = (flags & 0x2000) ? MBFirstParentNode : MBObjectParentNode;
    node = createPsysNode(mtx, parent, 0, dynamic);
    if (!node)
        return 0;
    node->flags = flags;
    return node;
}

static inline void MBPsysSetEForever(struct mbnode *node)
{
    PSYS *psys = (PSYS *)node->data.p;

    if (psysAttribErr(psys))
        return;
    psys->flags |= 2;
}

#define RGBA_FR(c) (((unsigned char *)&(c))[2] * (1.0f / 255.0f))
#define RGBA_FG(c) (((unsigned char *)&(c))[1] * (1.0f / 255.0f))
#define RGBA_FB(c) ((float)(c & 0xff) * (1.0f / 255.0f))
#define RGBA_FA(c) (((unsigned char *)&(c))[3] * (1.0f / 255.0f))

struct mbnode *MBNewPsysDescrip(float (*const mtx)[4], struct mbnode *parent, int flags, PSYSDESCRIP *descr)
{
    struct mbnode *node;
    PSYS *psys;

    if (descr->fields_used & 8)
        parent = descr->parent;
    if (!parent)
        return 0;
    node = createPsysNode(mtx, parent, 0, 1);
    if (!node)
        return 0;
    psys = (PSYS *)node->data.p;
    if (descr->fields_used & 1)
        psys->p_max = descr->max_particles;
    if (descr->fields_used & 2)
        psys->dir_max = descr->max_directions;
    if (descr->fields_used & 4)
        psys->pos_max = descr->max_positions;
    if (descr->fields_used & 0x20)
        MBPsysSetETime(node, descr->e_lifefade[0], descr->e_lifefade[1]);
    if (descr->fields_used & 0x40)
        MBPsysSetPTime(node, descr->p_lifefade[0], descr->p_lifefade[1]);
    if (descr->fields_used & 0x100)
        MBPsysSetEDirection(node, descr->e_dir[0], descr->e_dir[1], descr->e_dir[2]);
    if (descr->fields_used & 0x200)
        MBPsysSetEAngle(node, descr->e_angle);
    if (descr->fields_used & 0x400)
        MBPsysSetEVolume(node, descr->e_vol[0], descr->e_vol[1], descr->e_vol[2]);
    if (descr->fields_used & 0x800)
        MBPsysSetERate4(node, descr->e_rate[0], descr->e_rate[1], descr->e_rate[2], descr->e_rate[3]);
    if (descr->fields_used & 0x1000)
        psys->p_gravity = descr->p_gravity * (-32.0 / 900.0);
    if (descr->fields_used & 0x2000)
        psys->p_drag = descr->p_drag * -1.0;
    if (descr->fields_used & 0x4000)
        MBPsysSetPSpeed(node, descr->p_speed);
    if (descr->fields_used & 0x8000)
        MBPsysSetPTexName(node, descr->p_texname1);
    if (descr->fields_used & 0x10000)
        MBPsysSetPTexName(node, descr->p_texname2);
    if (descr->fields_used & 0x20000)
        MBPsysSetPTex(node, descr->p_texidx);
    if (descr->fields_used & 0x40000) {
        ((PSYS *)node->data.p)->p_texidx = descr->p_texidx;
        ((PSYS *)node->data.p)->p_tex = descr->p_romtex;
    }
    if (descr->fields_used & 0x80000) {
        MBPsysSetPParm(node, MB_PSYSPPARM_intensity, RGBA_FA(descr->p_rgba[0]), RGBA_FA(descr->p_rgba[1]),
                       RGBA_FA(descr->p_rgba[2]), RGBA_FA(descr->p_rgba[3]));
        MBPsysSetPParm(node, MB_PSYSPPARM_red, RGBA_FR(descr->p_rgba[0]), RGBA_FR(descr->p_rgba[1]),
                       RGBA_FR(descr->p_rgba[2]), RGBA_FR(descr->p_rgba[3]));
        MBPsysSetPParm(node, MB_PSYSPPARM_green, RGBA_FG(descr->p_rgba[0]), RGBA_FG(descr->p_rgba[1]),
                       RGBA_FG(descr->p_rgba[2]), RGBA_FG(descr->p_rgba[3]));
        MBPsysSetPParm(node, MB_PSYSPPARM_blue, RGBA_FB(descr->p_rgba[0]), RGBA_FB(descr->p_rgba[1]),
                       RGBA_FB(descr->p_rgba[2]), RGBA_FB(descr->p_rgba[3]));
    }
    if (descr->fields_used & 0x100000)
        MBPsysSetPParm(node, MB_PSYSPPARM_width, descr->p_width[0], descr->p_width[1], descr->p_width[2],
                       descr->p_width[3]);
    if (descr->dynamic) {
        switch (descr->dynamic) {
        case -1:
            psys->flags &= ~0xc0;
            break;
        case 2:
            psys->flags |= 0x80;
            break;
        case 3:
            psys->flags |= 0x40;
            break;
        default:
            psys->flags |= 0xc0;
            break;
        }
    }
    if (descr->oneshot > 0)
        MBPsysSetEOneshot(node, psys->p_max);
    if (descr->forever > 0)
        MBPsysSetEForever(node);
    if (descr->notex_rgb > 0)
        psys->flags |= 0x10;
    if (descr->notex_a > 0)
        psys->flags |= 0x20;
    if (descr->fbadd > 0)
        node->flags |= 0x800000;
    if (descr->fbmul > 0)
        node->flags |= 0x40000000;
    if (descr->sort > 0)
        node->flags |= 0x800;
    if (descr->nozcompare > 0)
        node->flags |= 0x40;
    if (descr->nozwrite > 0)
        node->flags |= 0x80;
    return node;
}

// MBPsysFirework's and MBPsysFlame's static local descr (initialised .data,
// still in the asm data).
#define firework_descr lbl_0012DEF0
#define flame_descr lbl_0012DFD8

extern "C" struct mbnode *MBPsysFirework(float (*mtx)[4], struct mbnode *parent, float radius, float delay,
                                         int count, unsigned int color0, unsigned int color1,
                                         unsigned int color2, float width0, float width1, float width2)
{
    struct mbnode *node;

    firework_descr.p_width[0] = width0;
    firework_descr.p_width[1] = width1;
    firework_descr.p_width[2] = width1;
    firework_descr.p_width[3] = width2;
    firework_descr.p_speed = radius * 0.8;
    firework_descr.p_rgba[0] = color0;
    firework_descr.p_rgba[1] = color1;
    firework_descr.p_rgba[2] = color1;
    firework_descr.p_rgba[3] = color2;
    firework_descr.notex_rgb = 0;
    firework_descr.notex_a = 0;
    firework_descr.max_particles = 100;
    if (count)
        firework_descr.max_particles = count;
    node = MBNewPsysDescrip(mtx, parent, 0, &firework_descr);
    if (node)
        ((PSYS *)node->data.p)->e_delay = delay * 30.0;
    return node;
}

extern "C" struct mbnode *MBPsysFlame(float (*mtx)[4], struct mbnode *parent, float duration, float radius,
                                      float length, float *direction)
{
    float m, x, y, z;

    if (length <= 0.0f) {
        flame_descr.p_lifefade[0] = 0.3f;
        flame_descr.p_lifefade[1] = 0.15f;
    } else {
        flame_descr.p_lifefade[0] = length * 0.2;
        flame_descr.p_lifefade[1] = length * 0.1;
    }
    radius = radius * 0.5;
    if (radius <= 0.0f) {
        flame_descr.e_vol[0] = 0.13f;
        flame_descr.e_vol[1] = 0.13f;
        flame_descr.e_vol[2] = 0.13f;
    } else {
        flame_descr.e_vol[0] = radius;
        flame_descr.e_vol[1] = radius;
        flame_descr.e_vol[2] = radius;
    }
    if (duration <= 0.0f) {
        flame_descr.e_lifefade[0] = 10.0f;
        flame_descr.e_lifefade[1] = 1.0f;
    } else {
        flame_descr.e_lifefade[0] = duration;
        flame_descr.e_lifefade[1] = duration * 0.1;
    }
    if (direction) {
        x = direction[0];
        y = direction[1];
        z = direction[2];
        m = z * z + y * y + x * x;
        if (m == 0.0f) {
            x = 0.0f;
            y = -1.0f;
            z = 0.0f;
        } else if (m < 0.94 || m > 1.06) {
            m = inv_sqrtf(m);
            x = x * m;
            y = y * m;
            z = m * z;
        }
        flame_descr.e_dir[0] = x;
        flame_descr.e_dir[1] = y;
        flame_descr.e_dir[2] = z;
    } else {
        flame_descr.e_dir[0] = 0.0f;
        flame_descr.e_dir[1] = -1.0f;
        flame_descr.e_dir[2] = 0.0f;
    }
    return MBNewPsysDescrip(mtx, parent, 0, &flame_descr);
}

#define MAX(a, b) ((a) > (b) ? (a) : (b))

// Copies the enabled fields of a world (or preset) psys description.
// Draft (0x98F90, left as asm, Parked in docs/matching.md): all but the
// scheduling of the blue MBPsysSetPParm arguments matches. MBNewWorldPsys
// calls it with stack arguments, so it reaches the asm copy.
#define RGBA_R(c) (((unsigned char *)&(c))[2])
#define RGBA_G(c) (((unsigned char *)&(c))[1])
#define RGBA_B(c) (float)(c & 0xff)
#define RGBA_A(c) (((unsigned char *)&(c))[3])
#define COPYBITS(d, s, m) ((d) = ((d) & ~(m)) | ((s) & (m)))

static void setWorldParms(struct mbnode *node, PSYS *psys, WORLDPSYS *wpsys, float *e_dir)
{
    int i;
    unsigned int fl;

    if (wpsys->version >= 0x100) {
        if (wpsys->enables & 1) {
            for (i = 0; preset_list[i].preset != -1; i++) {
                if (preset_list[i].preset == wpsys->preset) {
                    setWorldParms(node, psys, &preset_list[i], 0);
                    break;
                }
            }
        }
        if (wpsys->enables & 2)
            psys->p_max = wpsys->maxp;
        if (wpsys->enables & 8)
            psys->pos_max = wpsys->maxpos;
        if (wpsys->enables & 4)
            psys->dir_max = wpsys->maxdir;
        if (wpsys->enables & 0x10) {
            psys->e_life = CLAMP(wpsys->e_lifefade[0] * 30.0, 1.0, 65535.0);
            psys->e_fade = CLAMP(wpsys->e_lifefade[1] * 30.0, 0.0, 65535.0);
            if (wpsys->e_lifefade[0] < 0.0f) {
                psys->e_life = 0xffff;
                psys->flags |= 2;
            } else if (wpsys->e_lifefade[1] < 0.0f) {
                psys->e_fade = 0xffff;
                psys->flags |= 2;
            }
        }
        if (wpsys->enables & 0x20) {
            psys->p_life = CLAMP(wpsys->p_lifefade[0] * 30.0, 1.0, 255.0);
            psys->p_fade = CLAMP(wpsys->p_lifefade[1] * 30.0, 0.0, 255.0);
        }
        if (wpsys->enables & 0x40)
            setAngle(psys, wpsys->e_angle);
        if (wpsys->enables & 0x80000)
            psys->e_delay = MAX(wpsys->e_delay * 30.0, 0.0);
        if (wpsys->enables & 0x80) {
            psys->e_dir[0] = wpsys->e_dir[0];
            psys->e_dir[1] = wpsys->e_dir[1];
            psys->e_dir[2] = wpsys->e_dir[2];
        } else if (e_dir && (e_dir[0] != 0.0f || e_dir[1] != 0.0f || e_dir[2] != 0.0f)) {
            psys->e_dir[0] = e_dir[0];
            psys->e_dir[1] = e_dir[1];
            psys->e_dir[2] = e_dir[2];
        } else {
            psys->e_dir[0] = 0.0f;
            psys->e_dir[1] = 1.0f;
            psys->e_dir[2] = 0.0f;
        }
        if (wpsys->enables & 0x100) {
            psys->e_vol[0] = wpsys->e_vol[0];
            psys->e_vol[1] = wpsys->e_vol[1];
            psys->e_vol[2] = wpsys->e_vol[2];
        }
        if (wpsys->enables & 0x200) {
            psys->e_rate.i.life_start = wpsys->e_rate[0] * (1.0 / 30.0);
            psys->e_rate.i.life_end = wpsys->e_rate[1] * (1.0 / 30.0);
            psys->e_rate.i.fade_start = wpsys->e_rate[2] * (1.0 / 30.0);
            psys->e_rate.i.fade_end = wpsys->e_rate[3] * (1.0 / 30.0);
        }
        if (wpsys->enables & 0x400)
            psys->e_rate_rand = wpsys->e_rate_rand * 0.01;
        if (wpsys->enables & 0x800)
            psys->p_gravity = wpsys->p_gravity * (-32.0 / 900.0);
        if (wpsys->enables & 0x1000)
            psys->p_drag = wpsys->p_drag * -1.0;
        if (wpsys->enables & 0x2000)
            psys->p_speed = wpsys->p_speed * (1.0 / 30.0);
        if (wpsys->enables & 0x10000) {
            MBPsysSetPParm(node, MB_PSYSPPARM_red, RGBA_R(wpsys->p_rgba[0]) * (1.0 / 255.0),
                           RGBA_R(wpsys->p_rgba[1]) * (1.0 / 255.0), RGBA_R(wpsys->p_rgba[2]) * (1.0 / 255.0),
                           RGBA_R(wpsys->p_rgba[3]) * (1.0 / 255.0));
            MBPsysSetPParm(node, MB_PSYSPPARM_green, RGBA_G(wpsys->p_rgba[0]) * (1.0 / 255.0),
                           RGBA_G(wpsys->p_rgba[1]) * (1.0 / 255.0), RGBA_G(wpsys->p_rgba[2]) * (1.0 / 255.0),
                           RGBA_G(wpsys->p_rgba[3]) * (1.0 / 255.0));
            MBPsysSetPParm(node, MB_PSYSPPARM_blue, RGBA_B(wpsys->p_rgba[0]) * (1.0 / 255.0),
                           RGBA_B(wpsys->p_rgba[1]) * (1.0 / 255.0), RGBA_B(wpsys->p_rgba[2]) * (1.0 / 255.0),
                           RGBA_B(wpsys->p_rgba[3]) * (1.0 / 255.0));
        }
        if (wpsys->enables & 0x20000)
            MBPsysSetPParm(node, MB_PSYSPPARM_intensity, RGBA_A(wpsys->p_rgba[0]) * (1.0 / 255.0),
                           RGBA_A(wpsys->p_rgba[1]) * (1.0 / 255.0), RGBA_A(wpsys->p_rgba[2]) * (1.0 / 255.0),
                           RGBA_A(wpsys->p_rgba[3]) * (1.0 / 255.0));
        if (wpsys->enables & 0x40000)
            MBPsysSetPParm(node, MB_PSYSPPARM_width, wpsys->p_width[0], wpsys->p_width[1], wpsys->p_width[2],
                           wpsys->p_width[3]);
        if (wpsys->enables & 0x4000)
            MBPsysSetPTexName(node, wpsys->p_texname);
        if (wpsys->enables & 0x8000)
            psys->texcnt = wpsys->p_texcnt;
        if ((wpsys->flags & 8) && psys->p_gravity == 0.0)
            psys->p_gravity = -32.0 / 900.0;
        if ((wpsys->flags & 0x10) && psys->p_drag == 0.0)
            psys->p_drag = -1.0f;
        fl = psys->flags;
        if (wpsys->flag_enables & 1)
            fl = (fl & ~0xc0) | ((wpsys->flags & 1) ? 0xc0 : 0);
        if (wpsys->flag_enables & 2)
            COPYBITS(fl, (unsigned int)wpsys->flags >> 1, 1);
        if (wpsys->flag_enables & 4)
            COPYBITS(fl, (unsigned int)wpsys->flags >> 1, 2);
        if (wpsys->flag_enables & 0x40)
            COPYBITS(fl, (unsigned int)wpsys->flags >> 1, 0x20);
        if (wpsys->flag_enables & 0x20)
            COPYBITS(fl, (unsigned int)wpsys->flags >> 1, 0x10);
        psys->flags = fl;
        fl = node->flags;
        if (wpsys->flag_enables & 0x80)
            COPYBITS(fl, (unsigned int)wpsys->flags << 16, 0x800000);
        if (wpsys->flag_enables & 0x100)
            COPYBITS(fl, (unsigned int)wpsys->flags << 22, 0x40000000);
        if (wpsys->flag_enables & 0x200)
            COPYBITS(fl, (unsigned int)wpsys->flags << 2, 0x800);
        if (wpsys->flag_enables & 0x400)
            COPYBITS(fl, (unsigned int)wpsys->flags >> 4, 0x40);
        if (wpsys->flag_enables & 0x800)
            COPYBITS(fl, (unsigned int)wpsys->flags >> 4, 0x80);
        node->flags = fl;
    } else
        Errorf(lbl_0012DDB8);
}

extern "C" struct mbnode *MBNewWorldPsys(float (*mtx)[4], struct mbnode *parent, WORLDPSYS *wpsys, int dynamic,
                                         char *name, float *e_dir)
{
    struct mbnode *node;
    PSYS *psys;

    node = createPsysNode(mtx, parent, name != 0, dynamic);
    if (!node)
        return 0;
    psys = (PSYS *)node->data.p;
    if (name && *name)
        psys->worldname = name;
    else
        psys->worldname = 0;
    if (wpsys)
        setWorldParms(node, psys, wpsys, e_dir);
    if (name)
        psys->flags |= 2;
    return node;
}

// list and cnt are MBPsysSetDebugNode's static locals.
#define dbg_list list_001482A8
#define dbg_cnt cnt_00148438

extern "C" struct mbnode *MBPsysSetDebugNode(struct mbnode *node, int clear)
{
    int i, j;

    if (node) {
        if (clear) {
            for (i = 0, j = 0; i < dbg_cnt; i++, j++) {
                dbg_list[j] = dbg_list[i];
                if (dbg_list[i] == node)
                    j--;
            }
            dbg_cnt = j;
        } else {
            if (dbg_cnt > 99)
                dbg_list[0] = node;
            else
                dbg_list[dbg_cnt++] = node;
            DiagMenuSaveThePsysNode[0] = 1;
        }
    }
    return dbg_cnt > 0 ? dbg_list[dbg_cnt - 1] : 0;
}

// Turns the life/fade parameters into start and slope form (PSYSOPARM).
// Draft (0x99790, left as asm, Parked in docs/matching.md): only setupPsys
// calls it, so cl drops this copy.
static void setupParms(PSYS *psys)
{
    PBGLOBAL *pbg_p = pbg;
    float invfade, invlife, lfratio, life_start, life_end, fade_start, fade_end, m;
    PSYSPARM *p;

    if (!psys->e_life)
        psys->e_life = 1;
    if (!psys->e_fade)
        invfade = 0.0f;
    else
        invfade = 1.0 / psys->e_fade;
    life_start = psys->e_rate.i.life_start;
    life_end = psys->e_rate.i.life_end;
    fade_start = psys->e_rate.i.fade_start;
    fade_end = psys->e_rate.i.fade_end;
    psys->e_rate.o.life_slope = (life_end - life_start) * (1.0 / psys->e_life);
    if (invfade == 0.0)
        psys->e_rate.o.fade_slope = 0.0f;
    else {
        lfratio = psys->e_life * invfade;
        psys->e_rate.o.fade_start = (fade_start - fade_end) * lfratio + fade_start;
        psys->e_rate.o.fade_slope = (fade_end - fade_start) * invfade;
    }
    m = psys->p_parms[MB_PSYSPPARM_width].i.life_start;
    if (m < psys->p_parms[MB_PSYSPPARM_width].i.life_end)
        m = psys->p_parms[MB_PSYSPPARM_width].i.life_end;
    if (m < psys->p_parms[MB_PSYSPPARM_width].i.fade_start)
        m = psys->p_parms[MB_PSYSPPARM_width].i.fade_start;
    if (m < psys->p_parms[MB_PSYSPPARM_width].i.fade_end)
        m = psys->p_parms[MB_PSYSPPARM_width].i.fade_end;
    psys->max_width = m * 0.5;
    if (!psys->p_life)
        psys->p_life = 1;
    if (!psys->p_fade)
        invfade = 0.0f;
    else
        invfade = 1.0 / psys->p_fade;
    invlife = 1.0 / psys->p_life;
    lfratio = psys->p_life * invfade;
    p = &psys->p_parms[MB_PSYSPPARM_END];
    while (p != psys->p_parms) {
        p--;
        life_start = p->i.life_start;
        life_end = p->i.life_end;
        fade_start = p->i.fade_start;
        fade_end = p->i.fade_end;
        if (invlife != 0.0 && life_start != life_end)
            p->o.life_slope = (life_end - life_start) * invlife;
        else
            p->o.life_slope = 0.0f;
        if (invfade != 0.0 && fade_start != fade_end) {
            p->o.fade_start = (fade_start - fade_end) * lfratio + fade_start;
            p->o.fade_slope = (fade_end - fade_start) * invfade;
        } else
            p->o.fade_slope = 0.0f;
    }
    if (!psys->p_tex) {
        psys->p_tex = psi.default_tex_a;
        if ((psys->node->flags & 0x800000) && psi.default_tex_xp)
            psys->p_tex = psi.default_tex_xp;
        if (!psys->p_tex) {
            psys->flags |= 0x30;
            psys->p_tex = pbg_p->model_p->info[0].header->romtexs;
        }
    }
}

extern "C" int MBTraversePsys(struct mbnode *node, float (*mtx)[4])
{
    PSYS *psys = (PSYS *)node->data.p;

    if (psys) {
        if (!psi.debug || psi.debug == psys->id)
            AddPsysObject(mtx, node);
        return 0;
    }
    Errorf(lbl_0012DE44);
    return 1;
}

// MBDrawPsysTest (0x99A40): visibility test for a psys node, stored in e_isvis.
// Non-matching (unit mb_particle.8.cpp): same instructions, but cl 9466 lays
// the two returns out the other way round (tried if/else, ternary, nested if,
// `return vis || ...`, a 0/1 result variable, two separate ifs). 9466 returns
// the known-zero eax; the original has an explicit xor after the return-1 block.
extern "C" int MBDrawPsysTest(struct mbnode *node, float (*mat)[4])
{
    PSYS *psys = (PSYS *)node->data.p;
    int vis;

    if (psys->e_phase >= 6)
        vis = 1;
    else
        vis = MBWorldSphereVisible(mat[3], psys->max_dist);
    psys->e_isvis = vis;
    if (vis || psys->p_nactive)
        return 1;
    return 0;
}

// The particle direction and position helpers. setupNewPMode (asm) stores
// the getNew* functions as psys callbacks, so they are only reached through
// pointers: they are statics in the PDB but defined global here (same code;
// cl would drop an unreferenced static) under the same decorated names.

// A random float in [0, x] from the 15 bits rand() returns.
#define RAND(x) ((float)(unsigned int)(rand() & 0x7fff) * ((x) * (1.0 / 32767.0)))

GDL_STATIC float getSinCos(float *cos_ptr, float as)
{
    float zs = 1.570796327 - as;
    float a2, z2;

    if (as > 1.570796327)
        as = 3.141592654 - as;
    z2 = zs * zs;
    a2 = as * as;
    *cos_ptr = ((((float)(-0.0001984127f * z2) + 0.008333334f) * z2 - 0.16666667f) * z2 + 1.0f) * zs;
    return ((((float)(a2 * -0.0001984127f) + 0.008333334f) * a2 - 0.16666667f) * a2 + 1.0f) * as;
}

GDL_STATIC void getCurrentDir(PSYS *psys, float (*mmtx)[4], float *newdir)
{
    float x = psys->e_dir[0], y = psys->e_dir[1], z = psys->e_dir[2];
    float x2, y2, z2, m, s;

    x2 = z * mmtx[2][0] + y * mmtx[1][0] + x * mmtx[0][0];
    y2 = z * mmtx[2][1] + y * mmtx[1][1] + x * mmtx[0][1];
    z2 = z * mmtx[2][2] + y * mmtx[1][2] + x * mmtx[0][2];
    m = z2 * z2 + y2 * y2 + x2 * x2;
    if (m < 0.7 || m > 1.3)
        s = inv_sqrtf(m) * psys->p_speed;
    else
        s = psys->p_speed;
    newdir[0] = x2 * s;
    newdir[1] = y2 * s;
    newdir[2] = s * z2;
}

GDL_STATIC void getOrthoVecs(float *o1, float *o2, float *dir)
{
    float x = dir[0], y = dir[1], z = dir[2];

    if (x < 0.1 && y < 0.1 && z != 0.0) {
        o1[0] = -z;
        o1[1] = 0.0f;
        o1[2] = x;
        o2[0] = y * x;
        o2[1] = -(z * z) - x * x;
        o2[2] = z * y;
    } else {
        o1[0] = y;
        o1[1] = -x;
        o1[2] = 0.0f;
        o2[0] = z * x;
        o2[1] = z * y;
        o2[2] = -(x * x) - y * y;
    }
}

GDL_STATIC int getRandomIdx(int max, unsigned char *use_list)
{
    int idx, start, n;

    idx = (int)RAND(max);
    if (idx >= max)
        idx = max - 1;
    n = use_list[idx];
    if (n == 0xff) {
        start = idx;
        do {
            if (idx-- == 0)
                idx = max - 1;
            if (idx == start)
                return 0;
            n = use_list[idx];
        } while (n == 0xff);
    }
    use_list[idx] = n + 1;
    return idx;
}

static inline int getUniqueIdx(int max, unsigned short *nextp, int last)
{
    int idx = *nextp;

    if (idx == last)
        return -1;
    if (idx)
        *nextp = idx - 1;
    else
        *nextp = max - 1;
    return idx;
}

static inline int getUniqueIdx2(PSYS *psys)
{
    int idx = psys->dir_next;

    if (idx == psys->dir_last)
        return -1;
    if (idx == 0)
        psys->dir_next = psys->dir_max - 1;
    else
        psys->dir_next = idx - 1;
    return idx;
}

int getNewDirFrame(PSYS *psys, float (*mmtx)[4], int p_idx)
{
    int idx;

    idx = psi.dir_idx;
    if (idx >= 0)
        return idx;
    idx = getUniqueIdx2(psys);
    if (idx < 0)
        return idx;
    getCurrentDir(psys, mmtx, psys->init_dir_lst[idx]);
    psi.dir_idx = idx;
    return idx;
}

int getNewDirSphere(PSYS *psys, float (*mmtx)[4], int p_idx)
{
    int idx;
    float *d;
    float x, y, z, m1;

    idx = getRandomIdx(psys->dir_max, psys->dir_use_lst);
    if (idx >= 0 && psys->dir_use_lst[idx] <= 1) {
        d = psys->init_dir_lst[idx];
        x = RAND(0.2) - 0.1;
        y = RAND(0.2) - 0.1;
        z = RAND(0.2) - 0.1;
        m1 = fqdist(x, z);
        m1 = fqdist(m1, y);
        if (m1 > 0.0) {
            m1 = 1.0 / m1;
            d[2] = z * m1;
            d[1] = y * m1;
            d[0] = m1 * x;
        } else {
            d[2] = z;
            d[1] = y;
            d[0] = x;
        }
    }
    return idx;
}

GDL_STATIC void getConeDir(float *newvec, float (*mmtx)[4], float a, float *dir, float *o1, float *o2)
{
    float pitch_cos, pitch_sin, yaw_cos, yaw_sin, c, s;

    pitch_sin = getSinCos(&pitch_cos, RAND(a));
    yaw_sin = RAND(3.141592654);
    yaw_sin = getSinCos(&yaw_cos, yaw_sin);
    if (rand() & 4)
        yaw_sin = -yaw_sin;
    s = yaw_sin * pitch_sin;
    c = yaw_cos * pitch_sin;
    newvec[0] = pitch_cos * dir[0] + c * o1[0] + s * o2[0];
    newvec[1] = c * o1[1] + s * o2[1] + pitch_cos * dir[1];
    newvec[2] = c * o1[2] + s * o2[2] + pitch_cos * dir[2];
}

int getNewDirConeUnique(PSYS *psys, float (*mmtx)[4], int p_idx)
{
    int idx;
    float o2[3], dir[3], o1[3];

    idx = getUniqueIdx2(psys);
    if (idx < 0)
        return idx;
    getCurrentDir(psys, mmtx, dir);
    getOrthoVecs(o1, o2, dir);
    getConeDir(psys->init_dir_lst[idx], mmtx, psys->e_angle, dir, o1, o2);
    return idx;
}

static inline int getUniquePosIdx(PSYS *psys)
{
    int idx = psys->pos_next;

    if (idx == psys->pos_last)
        return -1;
    if (idx == 0)
        psys->pos_next = psys->pos_max - 1;
    else
        psys->pos_next = idx - 1;
    return idx;
}

int getNewPosFrame(PSYS *psys, float (*mmtx)[4], int p_idx)
{
    int idx;
    float *p;

    idx = psi.pos_idx;
    if (idx >= 0)
        return idx;
    idx = getUniquePosIdx(psys);
    if (idx < 0)
        return idx;
    p = psys->init_pos_lst[idx];
    p[0] = mmtx[3][0];
    p[1] = mmtx[3][1];
    p[2] = mmtx[3][2];
    psi.pos_idx = idx;
    return idx;
}

GDL_STATIC void getPosRect(float *newpos, float (*mmtx)[4], float *vol)
{
    float x, y, z;

    x = (RAND(1.0) - 0.5) * vol[0];
    y = (RAND(1.0) - 0.5) * vol[1];
    z = (RAND(1.0) - 0.5) * vol[2];
    newpos[0] = z * mmtx[2][0] + y * mmtx[1][0] + x * mmtx[0][0] + mmtx[3][0];
    newpos[1] = z * mmtx[2][1] + y * mmtx[1][1] + x * mmtx[0][1] + mmtx[3][1];
    newpos[2] = z * mmtx[2][2] + y * mmtx[1][2] + x * mmtx[0][2] + mmtx[3][2];
}

int getNewPosRectUnique(PSYS *psys, float (*mmtx)[4], int p_idx)
{
    int idx;

    idx = getUniquePosIdx(psys);
    if (idx < 0)
        return idx;
    getPosRect(psys->init_pos_lst[idx], mmtx, psys->e_vol);
    return idx;
}

void getPPosLinear(PSYS *psys, float *newvec, float *idir, float *ipos, float age)
{
    newvec[0] = age * idir[0] + ipos[0];
    newvec[1] = age * idir[1] + ipos[1];
    newvec[2] = age * idir[2] + ipos[2];
}

void getPPosGrav(PSYS *psys, float *newvec, float *idir, float *ipos, float age)
{
    newvec[0] = age * idir[0] + ipos[0];
    newvec[1] = (age * psys->p_gravity + idir[1]) * age + ipos[1];
    newvec[2] = (double)idir[2] * age + ipos[2];
}

void getPPosSpeed(PSYS *psys, float *newvec, float *idir, float *ipos, float age)
{
    newvec[0] = age * idir[0] * psys->p_speed + ipos[0];
    newvec[1] = age * idir[1] * psys->p_speed + ipos[1];
    newvec[2] = age * idir[2] * psys->p_speed + ipos[2];
}

void getPPosSpeedGrav(PSYS *psys, float *newvec, float *idir, float *ipos, float age)
{
    newvec[0] = age * (idir[0] * psys->p_speed) + ipos[0];
    newvec[1] = (age * psys->p_gravity + idir[1] * psys->p_speed) * age + ipos[1];
    newvec[2] = age * (idir[2] * psys->p_speed) + ipos[2];
}

static inline void initMemPool(PSYSMEMPOOL *mp, int bytes)
{
    PSYSMEMBLOCK *mb;

    mp->world_bytes = 0;
    mp->pool_bytes = bytes;
    mp->free_bytes = bytes;
    mp->free_cnt = 1;
    mp->alloc_cnt = 0;
    mb = (PSYSMEMBLOCK *)AllocMem(bytes);
    mp->addr = mb;
    mp->next = mb;
    mp->frst = mb;
    mp->last = mb;
    mb->bytes = mp->free_bytes;
    mb->next = 0;
    mb->prev = 0;
    mb->id = 0;
}

extern "C" void MBInitPsys(void)
{
    int max;

    psi.active.list = 0;
    psi.active.cnt = 0;
    psi.removeq.list = 0;
    psi.removeq.cnt = 0;
    psi.max_id = 0;
    psi.default_tex_a = 0;
    psi.default_tex_xp = 0;
    psi.current_time = 0;
    psi.time_frac = 0.0f;
    psd[5] = 0;
    // 0x1d4c0 on the Xbox. A PSYS and its block header take 0x190 bytes on
    // 64-bit hosts against 0x140, so the pool grows by a quarter there.
    initMemPool(&psi.mempool, sizeof(void *) > 4 ? 0x1d4c0 + 0x1d4c0 / 4 : 0x1d4c0);
    if (!psi.global_dir_max)
        psi.global_dir_max = 0x3ff;
    max = psi.global_dir_max;
    psi.global_dir_lst = (float (*)[3])AllocMem(psi.global_dir_max * sizeof(float[3]));
    psi.global_dir_use_lst = (unsigned char *)AllocMem(max);
    memset(psi.global_dir_use_lst, 0, max);
    initPresetList();
}

static void doAcornFunc(void)
{
    if (doacorn == 1) {
        a_node = MBPsysFirework(0, MBPsysSetDebugNode(0, 0), lbl_0012DD04, lbl_0012DD08, lbl_0012DD0C,
                                lbl_0012DD10, lbl_0012DD14, lbl_0012DD18, lbl_0012DD1C, lbl_0012DD20,
                                lbl_0012DD24);
    } else if (doacorn == 2) {
        a_node = MBPsysFlame(0, MBPsysSetDebugNode(0, 0), 10.0f, lbl_0012DD28, lbl_0012DD2C, 0);
    }
    doacorn = 0;
}

static inline void doDebugTask(void)
{
    MBdebugTask = 0;
}

#define slow_mode slow_mode_0014843C

extern "C" void MBPsysStartFrame(void)
{
    unsigned int t;
    float f;
    int n;

    psys_num_rendered = 0;
    t = ticks_elapsed + 5000000;
    if (t > 150000000) {
        psi.current_time++;
        psi.time_frac = 0.0f;
        if (slow_mode <= 15)
            slow_mode = 15;
    } else if (slow_mode) {
        psi.current_time++;
        psi.time_frac = 0.0f;
        if (slow_mode <= 15)
            slow_mode--;
    } else {
        f = t * 1e-7f;
        n = (int)f;
        psi.current_time += n;
        psi.time_frac = f - n;
    }
    freeQueuedPsys();
    if (psi.ddebug) {
        psi.debug_node = MBNewPsysDescrip(0, psi.ndebug ? psi.ndebug : MBPsysSetDebugNode(0, 0), 0, psi.ddebug);
        psi.ddebug = 0;
    }
    if (doacorn)
        doAcornFunc();
    if (MBdebugTask)
        doDebugTask();
}

// getNewDirSingle2 and getNewPosSingle2 (return 0) are folded with the other
// 3-byte `return 0` functions at 0x8F040; symbols_manual names them there and
// they are only declared here: fakelib.c is compiled now, so the second names
// exist only as references that objfix renames to the primary. Other
// compilers have no such fold, so they get the bodies here.
#ifdef _MSC_VER
int getNewDirSingle2(PSYS *psys, float (*mmtx)[4], int p_idx);
int getNewPosSingle2(PSYS *psys, float (*mmtx)[4], int p_idx);
#else
static int getNewDirSingle2(PSYS *psys, float (*mmtx)[4], int p_idx)
{
    return 0;
}

static int getNewPosSingle2(PSYS *psys, float (*mmtx)[4], int p_idx)
{
    return 0;
}
#endif

int getNewDirSingle1(PSYS *psys, float (*mmtx)[4], int p_idx)
{
    psys->flags &= ~8;
    psys->dir_func = (void (*)())getNewDirSingle2;
    getCurrentDir(psys, mmtx, psys->init_dir_lst[0]);
    return 0;
}

int getNewDirConeShare(PSYS *psys, float (*mmtx)[4], int p_idx)
{
    int idx;
    float o2[3], dir[3], o1[3];

    idx = getRandomIdx(psys->dir_max, psys->dir_use_lst);
    if (idx >= 0 && psys->dir_use_lst[idx] <= 1) {
        getCurrentDir(psys, mmtx, dir);
        getOrthoVecs(o1, o2, dir);
        getConeDir(psys->init_dir_lst[idx], mmtx, psys->e_angle, dir, o1, o2);
    }
    return idx;
}

int getNewPosSingle1(PSYS *psys, float (*mmtx)[4], int p_idx)
{
    float *p;

    psys->flags &= ~8;
    psys->pos_func = (void (*)())getNewPosSingle2;
    p = psys->init_pos_lst[0];
    p[0] = mmtx[3][0];
    p[1] = mmtx[3][1];
    p[2] = mmtx[3][2];
    return 0;
}

int getNewPosRectShare(PSYS *psys, float (*mmtx)[4], int p_idx)
{
    int idx;

    idx = getRandomIdx(psys->pos_max, psys->pos_use_lst);
    if (idx >= 0 && psys->pos_use_lst[idx] <= 1)
        getPosRect(psys->init_pos_lst[idx], mmtx, psys->e_vol);
    return idx;
}

extern "C" {
extern char lbl_0012DDE0[];     // setupNewPMode: world psys alloc failed
extern char lbl_0012DDFC[];     // setupNewPMode: psys alloc failed
extern char lbl_0012DE14[];     // setupNewPMode: too many bits
}

// DrawPsysSub's g3d types: shell3d's vec2 and vec3 (out-of-line constructors)
// and the inline that writes a vertex colour.
class vec2 : public vec2_s {
public:
    vec2(float, float);
};
class vec3 : public vec3_s {
public:
    vec3(float, float, float);
};
union psyscolor_t {
    unsigned char rgba[4];
    unsigned int raw;
};
static __forceinline void psysSetVertexRGBA(unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{
    psyscolor_t c;

    c.rgba[0] = b;
    c.rgba[1] = g;
    c.rgba[2] = r;
    c.rgba[3] = a;
    *(unsigned int *)((char *)g_3dhal.m_pCurrentWriteStreamVert + g_3dhal.m_iVertRGBAOffset) = c.raw;
}

extern "C" {
extern g3d lbl_00130498;        // g_3d
extern float CameraMatrix[4][4];
extern window *lbl_00B891C4;    // the current window
void sceVu0CopyVectorXYZ(float *dst, float *src);
void OptMathApplyTransMatrix3By4XYZ(float *dst, float (*mat)[4], float *src);
void pbGetCurrentTextureDim(int *width, int *height);
}

#define PSYS_ABS(x) ((x) < 0.0f ? -(x) : (x))

// Draws one particle as a camera-facing quad of half-width width / 2.
// Draft (0x9A740, left as asm, Parked in docs/matching.md): no unit covers
// it, so cl's copy is dropped and MBDrawPsys calls the asm one. color's address is taken (the
// blue byte) so that it stays in its stack slot and cl passes it on the stack,
// with pos alone in ecx, as the original.
static void DrawPsysSub(float *pos, unsigned int color, float width, int texidx, int texw, int texh)
{
    float xpos[4], xpos_save[4], xpos_cam1[4], xpos_cam2[4];
    float ProjX1, ProjY1, ProjX2, ProjY2, LeftU, RightU, TopV, BottomV, inv;
    int TexWidth, TexHeight;
    unsigned int g, a, r;
    float (*cam)[4];
    PBGLOBAL *pbg_p = pbg;

    cam = lbl_00B891C4->worldcammat;
    if (psys_num_rendered > 0x800)
        return;
    r = color & 0xff;
    g = (color >> 8) & 0xff;
    a = (color >> 24) & 0xfe;
    if (a > 0xff)
        a = 0xff;
    width = width * 0.5;
    inv = -width;
    xpos[0] = inv * cam[0][0] + pos[0];
    xpos[1] = inv * cam[0][1] + pos[1];
    xpos[2] = inv * cam[0][2] + pos[2];
    xpos[0] += inv * cam[1][0];
    xpos[1] += inv * cam[1][1];
    xpos[2] += inv * cam[1][2];
    sceVu0CopyVectorXYZ(xpos_save, xpos);
    OptMathApplyTransMatrix3By4XYZ(xpos_cam1, CameraMatrix, xpos_save);
    if (xpos_cam1[2] <= ((MBV_WINDOW *)pbg_p->cwin_p)->near_z || xpos_cam1[2] >= ((MBV_WINDOW *)pbg_p->cwin_p)->far_z)
        return;
    inv = 1.0f / xpos_cam1[2];
    ProjX1 = xpos_cam1[0] * ((MBV_WINDOW *)pbg_p->cwin_p)->projection[0][0] * inv;
    ProjY1 = xpos_cam1[1] * ((MBV_WINDOW *)pbg_p->cwin_p)->projection[1][1] * inv;
    if (ProjX1 < psys_proj_left || ProjX1 >= psys_proj_right || ProjY1 < psys_proj_top || ProjY1 >= psys_proj_bot)
        return;
    xpos[0] = width * cam[0][0] + pos[0];
    xpos[1] = width * cam[0][1] + pos[1];
    xpos[2] = width * cam[0][2] + pos[2];
    xpos[0] += width * cam[1][0];
    xpos[1] += width * cam[1][1];
    xpos[2] += width * cam[1][2];
    sceVu0CopyVectorXYZ(xpos_save, xpos);
    OptMathApplyTransMatrix3By4XYZ(xpos_cam2, CameraMatrix, xpos_save);
    inv = 1.0f / xpos_cam2[2];
    ProjX2 = xpos_cam2[0] * ((MBV_WINDOW *)pbg_p->cwin_p)->projection[0][0] * inv;
    ProjY2 = xpos_cam2[1] * ((MBV_WINDOW *)pbg_p->cwin_p)->projection[1][1] * inv;
    if (ProjX2 < psys_proj_left || ProjX2 >= psys_proj_right || ProjY2 < psys_proj_top || ProjY2 >= psys_proj_bot)
        return;
    if (PSYS_ABS(ProjX2 - ProjX1) < psys_projpix_x)
        return;
    if (PSYS_ABS(ProjY2 - ProjY1) < psys_projpix_y)
        return;
    xpos_cam1[2] = xpos_cam1[2] * -1.0f;
    pbGetCurrentTextureDim(&TexWidth, &TexHeight);
    LeftU = (short)(0.5 * 16.0 + 0.5) / (float)TexWidth * (1.0f / 16.0f);
    RightU = (short)(texw * 16.0 + 0.5) / (float)TexWidth * (1.0f / 16.0f);
    TopV = (short)(0.5 * 16.0 + 0.5) / (float)TexHeight * (1.0f / 16.0f);
    BottomV = (short)(texh * 16.0 + 0.5) / (float)TexHeight * (1.0f / 16.0f);
    lbl_00130498.BeginPrimitive(G3D_TRIANGLESTRIP, 4);
    psysSetVertexRGBA(((unsigned char *)&color)[2], g, r, a);
    lbl_00130498.SetVertexUV(vec2(LeftU, TopV));
    lbl_00130498.SetVertexXYZ(vec3(xpos_cam1[0], xpos_cam1[1], xpos_cam1[2]));
    psysSetVertexRGBA(((unsigned char *)&color)[2], g, r, a);
    lbl_00130498.SetVertexUV(vec2(LeftU, BottomV));
    lbl_00130498.SetVertexXYZ(vec3(xpos_cam1[0], xpos_cam2[1], xpos_cam1[2]));
    psysSetVertexRGBA(((unsigned char *)&color)[2], g, r, a);
    lbl_00130498.SetVertexUV(vec2(RightU, TopV));
    lbl_00130498.SetVertexXYZ(vec3(xpos_cam2[0], xpos_cam1[1], xpos_cam1[2]));
    psysSetVertexRGBA(((unsigned char *)&color)[2], g, r, a);
    lbl_00130498.SetVertexUV(vec2(RightU, BottomV));
    lbl_00130498.SetVertexXYZ(vec3(xpos_cam2[0], xpos_cam2[1], xpos_cam1[2]));
    lbl_00130498.EndPrimitive();
    psys_num_rendered++;
}

// The average of a rate line over calctime, from its start (section 0) or
// back from its end at totaltime (section 1). Inlined everywhere (the PDB has
// an out-of-line copy the linker dropped).
static float calcLineAvg(float start, float slope, float totaltime, float calctime, int section)
{
    if (section == 0)
        return slope * calctime * 0.5 + start;
    return slope * totaltime + start + -slope * calctime * 0.5;
}

// Picks the direction and position modes and callbacks, sizes the particle,
// direction and position lists and allocates them. Draft (0x9ACF0, left as
// asm, Parked in docs/matching.md): only setupPsys calls it, so cl drops
// this copy and setupPsys's.
static void setupNewPMode(PSYS *psys)
{
    float time_l, e_life, mintime, rate_l_m, rate_l_i, e_time, rate_a, rate_f_m, rate_f_i, e_fade;
    int max, dir_max, p_max, pos_max, dir_alloc_use, dir_mode, dir_alloc_list, pos_alloc_use, pos_mode, vol;
    int (*pos_func)(PSYS *, float (*)[4], int);
    int (*dir_func)(PSYS *, float (*)[4], int);
    int p_alloc, bits;
    float p_fade, p_life;
    char *mem;

    rate_a = 0.0f;
    mintime = 0.0f;
    if (!(psys->flags & 1) && !psys->p_max) {
        e_life = psys->e_life;
        e_fade = psys->e_fade;
        rate_l_i = psys->e_rate.o.life_start;
        rate_l_m = psys->e_rate.o.life_slope;
        rate_f_i = psys->e_rate.o.fade_start;
        rate_f_m = psys->e_rate.o.fade_slope;
        p_fade = psys->p_fade;
        p_life = psys->p_life;
        mintime = p_fade + p_life;
        e_time = e_fade + e_life;
        if (e_time > mintime) {
            if (rate_l_m <= 0.0f && rate_f_m < 0.0f) {
                if (mintime > e_life)
                    rate_a = (calcLineAvg(rate_l_i, rate_l_m, e_life, e_life, 0) * e_life
                              + calcLineAvg(rate_f_i, rate_f_m, e_fade, mintime - e_life, 0) * (mintime - e_life))
                             / mintime;
                else
                    rate_a = calcLineAvg(rate_l_i, rate_l_m, e_life, mintime, 0);
            } else if (rate_l_m <= 0.0f) {
                if (mintime > e_life)
                    e_time = (calcLineAvg(rate_l_i, rate_l_m, e_life, e_life, 0) * e_life
                              + calcLineAvg(rate_f_i, rate_f_m, e_fade, mintime - e_life, 0) * (mintime - e_life))
                             / mintime;
                else
                    e_time = calcLineAvg(rate_l_i, rate_l_m, e_life, mintime, 0);
                if (mintime > e_fade)
                    rate_a = (calcLineAvg(rate_l_i, rate_l_m, e_life, mintime - e_fade, 1) * (mintime - e_fade)
                              + calcLineAvg(rate_f_i, rate_f_m, e_fade, e_fade, 0) * e_fade)
                             / mintime;
                else
                    rate_a = calcLineAvg(rate_f_i, rate_f_m, e_fade, mintime, 1);
                if (e_time > rate_a)
                    rate_a = e_time;
            } else if (rate_f_m < 0.0f) {
                time_l = -(rate_f_m / rate_f_i) * mintime;
                e_time = mintime - time_l;
                if (time_l > e_life) {
                    time_l = e_life;
                    e_time = mintime - e_life;
                } else if (e_time > e_fade) {
                    e_time = e_fade;
                    time_l = mintime - e_fade;
                }
                rate_a = (calcLineAvg(rate_l_i, rate_l_m, e_life, time_l, 1) * time_l
                          + calcLineAvg(rate_f_i, rate_f_m, e_fade, e_time, 0) * e_time)
                         / mintime;
            } else {
                if (mintime > e_fade)
                    rate_a = (calcLineAvg(rate_l_i, rate_l_m, e_life, mintime - e_fade, 1) * (mintime - e_fade)
                              + calcLineAvg(rate_f_i, rate_f_m, e_fade, e_fade, 0) * e_fade)
                             / mintime;
                else
                    rate_a = calcLineAvg(rate_f_i, rate_f_m, e_fade, mintime, 1);
            }
        } else {
            mintime = e_time;
            rate_a = (calcLineAvg(rate_l_i, rate_l_m, e_life, e_life, 0) * e_life
                      + calcLineAvg(rate_f_i, rate_f_m, e_fade, e_fade, 0) * e_fade)
                     / e_time;
        }
        p_max = (int)(mintime * rate_a);
        if (p_max >= 300)
            p_max = 300;
    } else if (psys->p_max)
        p_max = psys->p_max;
    else
        p_max = (int)(psys->e_rate.o.life_start * 30.0);
    if (p_max < 1)
        p_max = 1;

    dir_mode = ((psys->flags >> 7) & 1) | (psys->e_angle == 0.0 ? 0 : psys->e_angle == -1.0 ? 2 : 4);
    vol = psys->e_vol[0] != 0.0 || psys->e_vol[1] != 0.0 || psys->e_vol[2] != 0.0;
    pos_mode = ((psys->flags >> 6) & 1) | (vol ? 2 : 0);
    if (psys->flags & 1) {
        dir_mode = psys->e_angle == 0.0 ? 0 : psys->e_angle == -1.0 ? 3 : 5;
        pos_mode = vol ? 3 : 0;
    }

    pos_alloc_use = 0;
    max = psys->pos_max ? psys->pos_max : 100;
    if (max > p_max)
        max = p_max;
    switch (pos_mode) {
    case 0:
        pos_func = getNewPosSingle1;
        pos_max = 1;
        break;
    case 1:
        pos_func = getNewPosFrame;
        pos_max = (int)mintime;
        break;
    case 2:
    case 4:
        if (mintime < 10.0f)
            pos_max = p_max;
        else
            pos_max = (int)(10.0f * rate_a);
        if (pos_max < 8)
            pos_max = 8;
        if (pos_max < 1)
            pos_max = 1;
        else if (pos_max > p_max)
            pos_max = p_max;
        if (psys->pos_max)
            pos_max = psys->pos_max;
        pos_func = getNewPosRectShare;
        pos_alloc_use = 1;
        break;
    default:
        pos_func = getNewPosRectUnique;
        pos_max = p_max;
        break;
    }
    psys->flags |= 4;
    if (pos_max > max)
        pos_max = max;

    dir_alloc_list = 1;
    dir_alloc_use = 0;
    max = psys->dir_max ? psys->dir_max : 31;
    if (max > p_max)
        max = p_max;
    switch (dir_mode) {
    case 0:
        dir_func = getNewDirSingle1;
        dir_max = 1;
        psys->flags |= 8;
        break;
    case 1:
        psys->flags |= 8;
        dir_func = getNewDirFrame;
        dir_max = (int)mintime;
        break;
    case 2:
    case 3:
        psys->init_dir_lst = psi.global_dir_lst;
        dir_func = getNewDirSphere;
        max = dir_max = psi.global_dir_max;
        psys->dir_use_lst = psi.global_dir_use_lst;
        dir_alloc_list = 0;
        break;
    case 4:
        if (mintime < 10.0f)
            dir_max = p_max;
        else
            dir_max = (int)(rate_a * 10.0f);
        if (dir_max < 8)
            dir_max = 8;
        if (dir_max < 1)
            dir_max = 1;
        else if (dir_max > p_max)
            dir_max = p_max;
        if (psys->dir_max)
            dir_max = psys->dir_max;
        psys->flags |= 8;
        dir_func = getNewDirConeShare;
        dir_alloc_use = 1;
        break;
    default:
        dir_func = getNewDirConeUnique;
        dir_max = p_max;
        psys->flags |= 8;
        break;
    }
    if (dir_max > max)
        dir_max = max;
    if (dir_max < 1)
        dir_max = 1;
    else if (dir_max > 31)
        dir_max = 31;

    if (!psys->pos_max && pos_max > 100)
        pos_max = 100;
    if (!psys->pos_max && pos_max > 100)
        pos_max = 100;
    max = psys->pos_max ? psys->pos_max : 100;
    if (!(pos_max < max))
        pos_max = max;

    switch ((psys->init_dir_lst == psi.global_dir_lst) | (psys->p_drag != 0.0 ? 2 : 0)
            | (psys->p_gravity != 0.0 ? 4 : 0)) {
    case 0:
    case 2:
        psys->ppos_func = (void (*)())getPPosLinear;
        break;
    case 1:
    case 3:
        psys->ppos_func = (void (*)())getPPosSpeed;
        break;
    case 4:
    case 6:
        psys->ppos_func = (void (*)())getPPosGrav;
        break;
    case 5:
    case 7:
        psys->ppos_func = (void (*)())getPPosSpeedGrav;
        break;
    }

    psys->dir_func = (void (*)())dir_func;
    p_alloc = (p_max + 1) & ~1;
    psys->p_max = p_max;
    psys->pos_max = pos_max;
    psys->dir_max = dir_max;
    psys->pos_func = (void (*)())pos_func;
    if (dir_alloc_list)
        dir_alloc_list = dir_max;
    if (pos_alloc_use)
        pos_alloc_use = pos_max;
    if (dir_alloc_use)
        dir_alloc_use = dir_max;
    max = p_alloc * 2 + (dir_alloc_list + pos_max) * 12 + dir_alloc_use + pos_alloc_use;
    if (psys->worldname) {
        mem = (char *)AllocMem(max);
        psi.mempool.world_bytes += max;
    } else
        mem = (char *)allocPsysMem(max, psys->id);
    if (!mem) {
        if (psys->worldname)
            Errorf(lbl_0012DDE0, psys->worldname);
        else
            Errorf(lbl_0012DDFC, psys->id);
        psys->p_lst = 0;
        return;
    }
    memset(mem, 0, max);
    psys->p_lst = (unsigned short *)mem;
    mem += p_alloc * 2;
    if (dir_alloc_list) {
        psys->init_dir_lst = (float (*)[3])mem;
        mem += dir_alloc_list * 12;
    }
    if (pos_max) {
        psys->init_pos_lst = (float (*)[3])mem;
        mem += pos_max * 12;
    }
    if (dir_alloc_use) {
        psys->dir_use_lst = (unsigned char *)mem;
        mem += dir_alloc_use;
    }
    if (pos_alloc_use)
        psys->pos_use_lst = (unsigned char *)mem;
    for (bits = 0; (1 << bits) < dir_max + 1; bits++)
        ;
    psys->dir_bits = bits;
    for (bits = 0; (1 << bits) < pos_max + 1; bits++)
        ;
    psys->pos_bits = bits;
    if ((psys->age_bits = 16 - psys->dir_bits - bits) < 1) {
        Errorf(lbl_0012DE14, bits, psys->dir_bits, psys->dir_bits + bits + 1, 16);
        if (((PSYS *)psys->node->data.p)->e_phase < 7)
            ((PSYS *)psys->node->data.p)->e_phase = 7;
        return;
    }
    psys->dir_next = dir_max - 1;
    psys->pos_next = pos_max - 1;
    psys->dir_last = 0xffff;
    psys->pos_last = 0xffff;
}

GDL_STATIC void setupPsys(PSYS *psys)
{
    setupParms(psys);
    setupNewPMode(psys);
    psys->p_oldest_ptr = 0;
    psys->p_oldest_age = 0;
    psys->p_newest_age = 0;
    psys->p_newest_ptr = &psys->p_lst[psys->p_max - 1];
    psys->p_save_cnt = 0.0f;
    psys->nearest_z = 30.0f;
}


// One particle parameter of the particle being drawn: its value, and the
// line it follows over the particle's age when it is animated.
struct PSYSPPARM {
    float value;
    float start;
    float slope;
    PSYSPPARM *next;
};

extern "C" {
extern float ScreenHeightScale;
void pbBlitSetTexture(unsigned int texidx);
void pbBlitSetDrawRegs(unsigned int flags, unsigned int zflags, unsigned int k);
void SetMultiPassTextureParams(int Style);
void SetVertexFormat(int Style);
void SetCullMode(int Style);
void SetPerspectiveMode(int Style);
void SetViewportHeight(float PercentageOfFull);
}

typedef int (*PSYSIDXFUNC)(PSYS *, float (*)[4], int);
typedef void (*PSYSPPOSFUNC)(PSYS *, float *, float *, float *, float);

// Runs the emitter phases, ages out the oldest particles, emits the new ones
// for this frame and draws every live particle. mb_particle.9.cpp, non-matching:
// the logic and size are the original's, but its register and stack-slot
// choices differ through the aging and emit loops. That unit sees the
// psys_clip/psys_proj variables as external, so the blit fields are read
// into locals and the stores are written in the order the original
// scheduled them (with the variables static it could reorder them freely).
extern "C" int MBDrawPsys(struct mbnode *node, float (*mtx)[4])
{
    float e_age_f;
    float e_rate = 1000.0f;
    PSYSPPARM *p_first_anim_parm = 0;
    PSYS *psys;
    float pos[4];
    PSYSPPARM p_parms[5];
    PSYSPPARM *pp;
    PSYSPARM *sp;
    unsigned short *c_ptr, *o_ptr, *n_ptr, *f_ptr, *p_lst, *p_lst_max, *p_ptr, *l_ptr, *ptr, *limit, *end;
    float rate_rand, p_age_max, p_age_f, p_new_cnt, p_save_cnt, width, t;
    unsigned short age_mask, dir_mask, p;
    unsigned int delta_time, e_age, colormask, color, nflags, bflags;
    int pos_idx, dir_idx, pos_shift, age_bits, texw, texh, age, maxage, count, cnt;
    PSYSPPOSFUNC ppos_func;
    PBGLOBAL_BLIT *blit;
    int sleft, stop, swidth, sheight;

    psys = (PSYS *)node->data.p;
    psi.dir_idx = -1;
    psi.pos_idx = -1;
    delta_time = psi.current_time - psys->e_last_time;
    if (delta_time > 15)
        delta_time = 1;
    e_age = psys->e_age + delta_time;
    e_age_f = (float)e_age;
    psys->e_last_time = psi.current_time;
    switch (psys->e_phase) {
    case 0:
        if (psys->e_delay) {
            if (e_age <= psys->e_delay) {
                psys->e_age = e_age;
                return 0;
            }
            e_age -= psys->e_delay;
            delta_time = e_age;
        }
        psys->e_phase = 1;
    case 1:
        setupPsys(psys);
        if (!psys->p_lst) {
            freePsys(psys);
            psys->e_phase = 8;
            return 0;
        }
        if (!delta_time) {
            e_age_f += 1.0f;
            delta_time = 1;
            e_age++;
        }
        psys->e_phase = 2;
        if (psys->flags & 1) {
            e_rate = 100000.0f;
            delta_time = 1;
            e_age = 1;
            psys->e_phase = 6;
            break;
        }
        if ((psys->flags & 2) && psys->e_life == 0xffff) {
            psys->e_phase = 4;
    case 4:
            e_rate = psys->e_rate.o.life_start;
            break;
        }
    case 2:
        if (e_age <= psys->e_life) {
            e_rate = e_age_f * psys->e_rate.o.life_slope + psys->e_rate.o.life_start;
            break;
        }
        if ((psys->flags & 2) && psys->e_fade == 0xffff) {
            psys->e_phase = 5;
    case 5:
            e_rate = psys->e_rate.o.fade_start;
            break;
        }
        psys->e_phase = 3;
    case 3:
        if (e_age <= (unsigned int)(psys->e_fade + psys->e_life)) {
            e_rate = e_age_f * psys->e_rate.o.fade_slope + psys->e_rate.o.fade_start;
            break;
        }
        if (psys->flags & 2) {
            e_age = 0;
            psys->e_phase = 2;
            e_rate = psys->e_rate.o.life_start;
            break;
        }
        psys->e_phase = 6;
    case 6:
        e_rate = 0.0f;
        psys->p_save_cnt = 0.0f;
        if (psys->p_oldest_ptr)
            break;
    case 7:
        freePsys(psys);
        psys->e_phase = 8;
        return 0;
    case 8:
        return 0;
    }
    if (!psys->e_isvis || (node->flags & 0x200000))
        e_rate = 0.0f;
    p_lst = psys->p_lst;
    p_lst_max = p_lst + psys->p_max;
    psys->e_age = e_age;
    if (e_rate > 0.0f) {
        rate_rand = psys->e_rate_rand;
        if (rate_rand > 0.0f)
            e_rate *= (RAND(2.0) - 1.0) * rate_rand + 1.0;
    }
    nflags = node->flags;
    if (psys->p_tex) {
        pbBlitSetTexture(psys->p_texidx);
        texw = psys->p_tex->Width;
        texh = psys->p_tex->Height;
    } else {
        texw = 16;
        texh = 16;
    }
    bflags = 0;
    if (psys->flags & 0x20)
        bflags = 0x100000;
    else if (psys->flags & 0x10)
        bflags = 0x200000;
    pbBlitSetDrawRegs(bflags, nflags, 0);

    // Age out the oldest particles.
    age_bits = psys->age_bits;
    age_mask = (1 << age_bits) - 1;
    dir_mask = (1 << psys->dir_bits) - 1;
    pos_shift = psys->dir_bits + age_bits;
    maxage = psys->p_life + psys->p_fade;
    o_ptr = psys->p_oldest_ptr;
    n_ptr = psys->p_newest_ptr;
    age = psys->p_oldest_age - maxage + delta_time;
    if (age >= 0 && o_ptr) {
        p = *o_ptr;
        c_ptr = n_ptr >= o_ptr ? n_ptr : p_lst_max - 1;
        for (;;) {
            if (psys->pos_use_lst)
                psys->pos_use_lst[p >> pos_shift]--;
            if (psys->dir_use_lst)
                psys->dir_use_lst[(p >> age_bits) & dir_mask]--;
            if (o_ptr == c_ptr) {
                if (o_ptr == n_ptr) {
                    n_ptr = p_lst_max - 1;
                    o_ptr = 0;
                    break;
                }
                o_ptr = p_lst - 1;
                c_ptr = n_ptr;
            }
            p = *++o_ptr;
            age -= p & age_mask;
            if (age < 0)
                break;
        }
        if (o_ptr) {
            psys->pos_last = p >> pos_shift;
            p >>= age_bits;
            p &= dir_mask;
        } else {
            p = 0xffff;
            psys->pos_last = p;
        }
        psys->dir_last = p;
    }

    // Emit the new particles.
    p_new_cnt = (float)delta_time * e_rate + psys->p_save_cnt;
    psys->p_oldest_age = maxage + age;
    limit = o_ptr > n_ptr ? o_ptr : p_lst_max;
    f_ptr = n_ptr == p_lst_max - 1 ? p_lst : n_ptr + 1;
    ptr = f_ptr;
    if (ptr == o_ptr) {
        psys->p_newest_age += delta_time;
        psys->p_save_cnt = 0.0f;
    } else {
        p_save_cnt = p_new_cnt;
        while (p_new_cnt > 0.0f) {
            pos_idx = ((PSYSIDXFUNC)psys->pos_func)(psys, mtx, 0);
            if (pos_idx < 0)
                break;
            dir_idx = ((PSYSIDXFUNC)psys->dir_func)(psys, mtx, 0);
            if (dir_idx < 0) {
                if (psys->pos_use_lst)
                    psys->pos_use_lst[dir_idx]--;
                break;
            }
            p_new_cnt -= 1.0;
            *ptr++ = (pos_idx << pos_shift) | (dir_idx << age_bits);
            if (ptr == limit) {
                if (ptr != p_lst_max)
                    break;
                if (!o_ptr)
                    o_ptr = f_ptr;
                limit = o_ptr;
                if (limit == p_lst)
                    break;
                ptr = p_lst;
            }
        }
        psys->p_save_cnt = p_new_cnt > 0.0f ? 0.0f : p_new_cnt;
        if (p_new_cnt == p_save_cnt) {
            psys->p_newest_age += delta_time;
        } else {
            // Spread the ages of the new particles over the frame.
            if (!o_ptr)
                o_ptr = f_ptr;
            psys->p_newest_ptr = ptr == p_lst ? p_lst_max - 1 : ptr - 1;
            t = e_rate;
            count = 0;
            l_ptr = ptr;
            limit = f_ptr < ptr ? f_ptr : p_lst - 1;
            for (;;) {
                t -= 1.0f;
                ptr--;
                if (ptr == limit) {
                    if (ptr == f_ptr)
                        break;
                    ptr = p_lst_max - 1;
                    limit = f_ptr;
                    if (ptr == limit)
                        break;
                }
                if (t <= 0.0f) {
                    cnt = 0;
                    do {
                        t += e_rate;
                        cnt++;
                        count++;
                    } while (t <= 0.0f && cnt != age_mask);
                    *ptr |= cnt;
                }
            }
            if (o_ptr == f_ptr) {
                psys->p_oldest_age = count;
                psys->p_newest_age = 0;
            } else {
                age = psys->p_newest_age - count + delta_time;
                psys->p_newest_age = 0;
                p = *ptr;
                end = l_ptr > ptr ? l_ptr : p_lst_max;
                if (age > age_mask) {
                    do {
                        *ptr = p | age_mask;
                        ptr++;
                        if (ptr == end) {
                            end = l_ptr;
                            if (ptr == end) {
                                age = *ptr & age_mask;
                                p = 0;
                                psys->p_newest_age = age;
                                break;
                            }
                            ptr = p_lst;
                        }
                        p = *ptr;
                        age += (p & age_mask) - age_mask;
                    } while (age > age_mask);
                    p &= ~age_mask;
                }
                *ptr = p | age;
            }
        }
    }

    // Draw the particles, newest first.
    p_age_max = psys->p_life;
    p_age_f = psys->p_newest_age;
    p_ptr = psys->p_newest_ptr;
    colormask = 0;
    color = 0xffffffff;
    psys->p_oldest_ptr = o_ptr;
    l_ptr = o_ptr - 1;
    c_ptr = o_ptr > p_ptr ? p_lst - 1 : l_ptr;
    p = *p_ptr;
    if (p_age_f < p_age_max) {
        p_first_anim_parm = 0;
        pp = &p_parms[MB_PSYSPPARM_END - 1];
        sp = &psys->p_parms[MB_PSYSPPARM_END - 1];
        do {
            if (!sp->k.life_anim) {
                pp->value = sp->k.life_value;
            } else {
                pp->start = sp->o.life_start;
                pp->slope = sp->o.life_slope;
                pp->next = p_first_anim_parm;
                p_first_anim_parm = pp;
                if (pp <= &p_parms[MB_PSYSPPARM_intensity])
                    colormask |= 0xff << ((sp - psys->p_parms) * 8);
            }
            sp--;
        } while (pp-- != p_parms);
        color = (((((int)psys->p_parms[3].k.life_value << 8) | (int)psys->p_parms[2].k.life_value) << 8 |
                  (int)psys->p_parms[1].k.life_value) << 8) | (int)psys->p_parms[0].k.life_value;
    }
    ppos_func = (PSYSPPOSFUNC)psys->ppos_func;
    blit = pbg->blit_p;
    sleft = blit->screen_left;
    psys_clip_left = sleft - 256;
    swidth = blit->screen_width;
    psys_clip_right = sleft + swidth + 256;
    stop = blit->screen_top;
    sheight = blit->screen_height;
    psys_clip_bot = stop + sheight - 256;
    psys_clip_top = stop - 256;
    psys->p_nactive = 0;
    psys_proj16pix_x = 16.0f / ((float)(swidth / 16.0f) * 0.5f);
    psys_projpix_x = psys_proj16pix_x / 16.0f;
    psys_proj_left = -1.0f - psys_proj16pix_x;
    psys_proj_right = psys_proj16pix_x + 1.0f;
    psys_proj16pix_y = 16.0f / ((float)(sheight / 16.0f) * 0.5f);
    psys_projpix_y = psys_proj16pix_y / 16.0f;
    psys_proj_top = -1.0f - psys_proj16pix_y;
    psys_proj_bot = psys_proj16pix_y + 1.0f;
    if (o_ptr) for (;;) {
        dir_idx = (p >> age_bits) & dir_mask;
        pos_idx = p >> pos_shift;
        if (p_age_f >= p_age_max) {
            p_age_max = 65536.0f;
            colormask = 0;
            p_first_anim_parm = 0;
            pp = &p_parms[MB_PSYSPPARM_END - 1];
            sp = &psys->p_parms[MB_PSYSPPARM_END - 1];
            do {
                if (sp->k.fade_anim) {
                    pp->start = sp->o.fade_start;
                    pp->slope = sp->o.fade_slope;
                    pp->next = p_first_anim_parm;
                    p_first_anim_parm = pp;
                    if (pp <= &p_parms[MB_PSYSPPARM_intensity])
                        colormask |= 0xff << ((sp - psys->p_parms) * 8);
                } else {
                    pp->value = sp->k.fade_value;
                }
                sp--;
            } while (pp-- != p_parms);
            color = (((((int)psys->p_parms[3].k.fade_value << 8) | (int)psys->p_parms[2].k.fade_value) << 8 |
                      (int)psys->p_parms[1].k.fade_value) << 8) | (int)psys->p_parms[0].k.fade_value;
        }
        ppos_func(psys, pos, psys->init_dir_lst[dir_idx], psys->init_pos_lst[pos_idx], p_age_f);
        pos[3] = 1.0f;
        SetMultiPassTextureParams(0);
        SetVertexFormat(2);
        SetCullMode(0);
        SetPerspectiveMode(1);
        SetViewportHeight(ScreenHeightScale);
        pp = p_first_anim_parm;
        if (colormask) {
            color &= ~colormask;
            for (; pp; pp = pp->next) {
                if (pp > &p_parms[MB_PSYSPPARM_intensity])
                    break;
                color |= (int)(p_age_f * pp->slope + pp->start) << ((pp - p_parms) * 8);
            }
        }
        for (; pp; pp = pp->next)
            pp->value = p_age_f * pp->slope + pp->start;
        width = p_parms[MB_PSYSPPARM_width].value / lbl_0012D118[MB_PSYSPPARM_width].scale;
        width *= node->scale[1];
        psys->p_nactive++;
        DrawPsysSub(pos, color, width, psys->p_texidx, texw, texh);
        p_ptr--;
        if (p_ptr == c_ptr) {
            if (p_ptr == l_ptr)
                break;
            p_ptr = p_lst_max - 1;
            c_ptr = l_ptr;
        }
        p_age_f += (unsigned short)(p & age_mask);
        p = *p_ptr;
    }
    return 0;
}
