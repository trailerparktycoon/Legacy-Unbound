/* code\game\anim.c, the whole file (0x14570-0x14DC0). anim.c, anim.2.c and
 * anim_2.c include it; cc.py drops the functions outside each unit's range.
 * CalcAnimInfo takes its argument in esi; anim.2.c holds it as a
 * non-matching unit and exports it (statics.txt), and AnimateTree calls it
 * as _CalcAnimInfo. */
#include "game/anim.h"
#include "game/atree.h"
#include "shared/rdata.h"
#include "shared/gdl_int.h"

/* File static in the original; global while asm in this file uses it.
 * anim.c owns the .bss. */
#ifndef ANIM_NO_BSS
float AnimTimeScale = 0;
#else
extern float AnimTimeScale;
#endif

/* Communal globals: the compression tables of the current animation. */
extern float *CompressUnit;
extern float *CompressAng;
extern float *CompressPos;

extern float ATime;
extern float unitmat[4][4];
extern char lbl_0011707C[];
extern char lbl_001170A0[];

int GetAnimAngXYZVal(struct animdata *data, struct tanimdata *tdata,
                     struct anim *anim, int type, int count, float frame,
                     int numframes);
void InterpPYR(float frac, float *pyr0, float *pyr1, float *res);
void InterpXYZ(float frac, float *xyz0, float *xyz1, float *res);
void ZeroAnimData(struct animdata *data);
void CopyMat3(float (*src)[4], float (*dst)[4]);
void CreatePYRMatrix(float (*mat)[4], const float *pyr);
void CreateRYPMatrix(float (*mat)[4], const float *pyr);
void AudioEndGame(char *fmt, ...);
void FatalErrorf(char *fmt, ...);
double floor(double x);
double fabs(double x);
#pragma intrinsic(fabs)

int CalcAnimation(struct animdata *data, struct tanimdata *tdata, struct anim *anim,
                  struct animinfo *info, int type, int count)
{
    float transfrac;
    int res;
    float *tpos;
    float *tscale;

    transfrac = info->transfrac;
    tpos = tdata->tpos;
    tscale = tdata->tscale;
    res = GetAnimAngXYZVal(data, tdata, anim, type, count, info->frame, info->numframes);
    if (res) {
        if (transfrac != 0.0) {
            InterpPYR(transfrac, data->xpyr, tdata->tpyr, tdata->tpyr);
            InterpXYZ(transfrac, data->xpos, tpos, tpos);
            InterpXYZ(transfrac, data->xscale, tscale, tscale);
        }
        if (info->flags & 1) {
            tdata->tpyr[1] = -tdata->tpyr[1];
            tdata->tpyr[2] = -tdata->tpyr[2];
            tpos[0] = -tpos[0];
            tscale[0] = -tscale[0];
        }
    }
    return res;
}

int DoAnimation(struct animdata *animdata, struct animinfo *info, float (*mat)[4],
                float *scale, float *initpos)
{
    struct tanimdata tdata;
    struct animseqinfo *seq;
    struct anim *anim;
    int type;
    int size;

    seq = animdata->seq;
    if (!seq)
        return 0;
    seq += info->animseq;
    anim = (struct anim *)((char *)ANIMHDR_BLOCKS(info->animheader) + seq->animidx);
    type = seq->type;
    size = seq->size;
    if (info->setpanim) {
        animdata->pidx = -1;
        animdata->nidx = 0;
        info->setpanim = 2;
    }
    if (!(type & 0xFFF)) {
        if (mat) {
            CopyMat3(unitmat, mat);
            if (initpos) {
                mat[3][0] = initpos[0];
                mat[3][1] = initpos[1];
                mat[3][2] = initpos[2];
            } else {
                mat[3][0] = 0;
                mat[3][1] = 0;
                mat[3][2] = 0;
            }
        }
        ZeroAnimData(animdata);
        return type;
    }
    if (CalcAnimation(animdata, &tdata, anim, info, type, size)) {
        if (mat) {
            if (type & 0x8000)
                CreatePYRMatrix(mat, tdata.tpyr);
            else
                CreateRYPMatrix(mat, tdata.tpyr);
            if (initpos) {
                mat[3][0] = tdata.tpos[0] + initpos[0];
                mat[3][1] = tdata.tpos[1] + initpos[1];
                mat[3][2] = tdata.tpos[2] + initpos[2];
            } else {
                mat[3][0] = tdata.tpos[0];
                mat[3][1] = tdata.tpos[1];
                mat[3][2] = tdata.tpos[2];
            }
            if (scale) {
                scale[0] = tdata.tscale[0];
                scale[1] = tdata.tscale[1];
                scale[2] = tdata.tscale[2];
            }
        }
        if (info->transfrac == 0.0f) {
            animdata->xpyr[0] = tdata.tpyr[0];
            animdata->xpyr[1] = tdata.tpyr[1];
            animdata->xpyr[2] = tdata.tpyr[2];
            animdata->xpos[0] = tdata.tpos[0];
            animdata->xpos[1] = tdata.tpos[1];
            animdata->xpos[2] = tdata.tpos[2];
            animdata->xscale[0] = tdata.tscale[0];
            animdata->xscale[1] = tdata.tscale[1];
            animdata->xscale[2] = tdata.tscale[2];
        }
    }
    return type;
}

int AnimateTreeFrameInterp(struct animinfo *info, int seq, int frame0, int frame1, float frac)
{
    if (seq >= info->numseqs)
        return 0;
    if (seq != info->animseq) {
        info->starttime = info->atime;
        info->animseq = seq;
    }
    info->numframes = info->seqheader[info->animseq].numframes;
    info->transfrac = 0;
    if (frame1 > frame0)
        info->frame = (frame1 - frame0) * frac + frame0;
    else
        info->frame = frame0;
    if (info->frame > info->numframes - 1)
        info->frame = info->numframes - 1;
    if (info->frame < 0.0f)
        info->frame = 0;
    info->transtime = 0;
    info->setpanim = 1;
    CompressAng = ANIMHDR_COMPRESSANG(info->animheader);
    CompressPos = ANIMHDR_COMPRESSPOS(info->animheader);
    CompressUnit = ANIMHDR_COMPRESSUNIT(info->animheader);
    return 1;
}

static int CalcAnimInfo(struct animinfo *info)
{
    float timescale;
    float frame;
    float invscale;
    double r;
    int numframes;

    if (!info)
        return 0;
    info->atime = ATime;
    if (info->setpanim == 2)
        info->setpanim = 0;
    if ((info->stage & 0xFF) == 0xFF) {
        if (!(info->stage & 0x100))
            return 0;
        info->stage &= 0xFF00;
    }
    if (!info->active)
        return 0;
    numframes = info->seqheader[info->animseq].numframes;
    if (!numframes) {
        info->stage |= 0xFF;
        info->active = 0;
        info->starttime = info->atime;
        return 0;
    }
    timescale = AnimTimeScale * info->seqscale;
    invscale = 1.0 / timescale;
    if (info->transtime > info->atime) {
        info->transfrac = (info->atime - info->starttime) / (info->transtime - info->starttime);
        return 1;
    }
    if (info->animseq0 != info->animseq) {
        info->transtime = 0;
        info->transfrac = 0;
        info->animseq0 = info->animseq;
        info->setpanim = 1;
        info->starttime = info->atime - timescale * info->frame;
    }
    frame = (info->atime - info->starttime) * invscale;
    r = floor(frame + 0.5);
    if (!(info->flags & 2) || fabs(frame - r) < 0.125 || timescale < AnimTimeScale)
        frame = r;
    if (frame >= (float)(numframes - 1) + 0.5) {
        info->stage |= 0xFF;
        info->frame = numframes - 1;
        if (info->repeat) {
            info->stage |= 0x100;
            info->starttime = info->atime;
            info->setpanim = 1;
            return 15;
        }
        info->stage &= ~0x100;
        info->transfrac = 0;
        return 0;
    }
    if (frame < 0.0f)
        frame = 0;
    info->frame = frame;
    return 1;
}

int InitAnim(struct animinfo *info, int seq, int transframe, float transtime, int active)
{
    struct atreeseq *sh;
    short numframes;
    short framerate;
    short repeat;
    float timescale;

    if (seq >= info->numseqs) {
        AudioEndGame(lbl_0011707C, seq, info->numseqs - 1);
        if (info->numseqs < 1)
            return 0;
        seq = 0;
    }
    info->atime = ATime;
    info->active = active;
    sh = &info->seqheader[seq];
    numframes = sh->numframes;
    repeat = sh->repeat;
    framerate = sh->framerate;
    if (framerate > 0)
        info->seqscale = info->animscale * (double)framerate * _real_3fa1111110c7c411;
    else
        info->seqscale = info->animscale;
    if (transframe > numframes)
        transframe = 0;
    timescale = AnimTimeScale * info->seqscale;
    info->frame = transframe;
    if (transtime != 0.0f) {
        info->starttime = info->atime - info->frame * timescale - _real_3fa1111110c7c411;
        info->transtime = transtime + info->atime - _real_3fa1111110c7c411;
    } else {
        info->starttime = info->atime - info->frame * timescale;
        info->transtime = 0;
    }
    info->stage &= 0xF000;
    info->repeat = repeat;
    info->animseq0 = info->animseq;
    info->setpanim = 1;
    info->transfrac = 0;
    info->animseq = seq;
    info->numframes = numframes;
    return 1;
}

int AnimateTree(struct animinfo *info, int nextseq, int frame, float time, int interrupt)
{
    int repeat;
    int animres;
    int res;
    int done;
    short animseq;
    int ok;

    res = 0;
    CompressAng = ANIMHDR_COMPRESSANG(info->animheader);
    CompressPos = ANIMHDR_COMPRESSPOS(info->animheader);
    CompressUnit = ANIMHDR_COMPRESSUNIT(info->animheader);
    animres = CalcAnimInfo(info);
    done = (unsigned char)info->stage == 0xFF;
    repeat = info->repeat;
    animseq = info->animseq;
    switch (interrupt) {
    case 0:
        if (!done || nextseq == animseq)
            goto check;
        break;
    case 1:
        if (!done)
            goto check;
        break;
    case 2:
        if (!done && nextseq == animseq)
            goto check;
        break;
    }
    if (!done || info->starttime < info->atime - _real_3fa1111110c7c411)
        info->starttime = info->atime - _real_3fa1111110c7c411;
    if ((ok = InitAnim(info, nextseq, frame, time, 1)) <= 0)
        FatalErrorf(lbl_001170A0, ok, nextseq, info->numseqs);
    if (info->seqheader[animseq].fixpos & 1)
        res = 8;
    res |= 1;
check:
    if ((res & 1) || animres == 15) {
        if (CalcAnimInfo(info) == 15)
            CalcAnimInfo(info);
    }
    if (res && (done || (unsigned char)info->stage == 0xFF))
        res |= 2;
    if ((repeat || nextseq == animseq) && done)
        res |= 4;
    return res;
}

int AnimDone(struct animinfo *info)
{
    return (unsigned char)info->stage != 0;
}

struct animheader *SetupAnimHeader(uintptr_t addr, struct animheader *newheader)
{
    struct animheader *h = (struct animheader *)addr;
#if GDL_PTR32
    if (newheader == 0)
        newheader = h;
    newheader->CompressAng = (float *)((uintptr_t)h->CompressAng + addr);
    newheader->CompressPos = (float *)((uintptr_t)h->CompressPos + addr);
    newheader->CompressUnit = (float *)((uintptr_t)h->CompressUnit + addr);
    newheader->blocks = (struct anim *)((uintptr_t)h->blocks + addr);
    newheader->seqs = (struct animseqinfo *)((uintptr_t)h->seqs + addr);
#else
    /* The offsets don't fit the pointer-sized fields they stand for, so
     * they stay offsets from the header (anim.h's ANIMHDR_* add it). A copy
     * elsewhere gets them rebased to its own address. */
    uint32_t d;
    if (newheader == 0 || newheader == h)
        return h;
    d = (uint32_t)((char *)h - (char *)newheader);
    newheader->CompressAng = h->CompressAng + d;
    newheader->CompressPos = h->CompressPos + d;
    newheader->CompressUnit = h->CompressUnit + d;
    newheader->blocks = h->blocks + d;
    newheader->seqs = h->seqs + d;
#endif
    newheader->numseqs = h->numseqs;
    newheader->numobjs = h->numobjs;
    return newheader;
}
void InitAnimInfo(struct animinfo *info, int flags)
{
    info->animseq = 0;
    info->numframes = 0;
    info->setpanim = 1;
    info->flags = flags;
    info->transfrac = 0.0f;
    info->frame = 0.0f;
    info->animseq0 = 0;
    info->active = 0;
    info->starttime = 0.0f;
    info->transtime = 0.0f;
    info->animscale = 1.0f;
    info->seqscale = 1.0f;
    info->atime = 0.0f;
    info->repeat = 0;
    info->stage = 0;
    if (info->animheader)
        InitAnim(info, 0, 0, 0.0f, 1);
}

void AnimInit(void)
{
    AnimTimeScale = 0.033333335f;
    InitAnimInvDeltaTable();
}
