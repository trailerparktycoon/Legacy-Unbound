/* code\game\anim_play.c. Covers 0x14DC0-0x150A0
 * (InitAnimInvDeltaTable, GetPYR to PrevKey). */
#include "shared/gdl_static.h"
#include "game/anim.h"
#include "shared/rdata.h"

/* File static in the original; global while asm in this file uses it. */
float invdelta[256] = {0};

void InitAnimInvDeltaTable(void)
{
    int i;
    invdelta[0] = 0.0f;
    for (i = 1; i < sizeof(invdelta) / sizeof(invdelta[0]); i++)
        invdelta[i] = (float)(_real_3ff0000000000000 / i);
}

/* GetPYR to PrevKey take register arguments, so they compile as in the
 * original only beside their caller GetAnimAngXYZVal. That one is parked
 * (register allocation, see docs/matching.md): cc.py drops it, the asm copy
 * stays, and statics.txt exports the statics it calls. */
/* Compression tables set up by anim.c (communal globals). */
extern float *CompressUnit;
extern float *CompressAng;
extern float *CompressPos;

/* Channel masks for pitch/yaw/roll, x/y/z and the three scales
 * (initialised .data, still in an asm data unit). */
extern int TypeFlags[9];

GDL_STATIC int GetPYR(float *pyr, struct anim *anim, short type)
{
    int c = 0;
    int i;
    for (i = 0; i < 3; i++) {
        if (TypeFlags[i] & type)
            pyr[i] = ((float *)anim)[c++];
        else
            pyr[i] = 0.0f;
    }
    return c;
}

GDL_STATIC int GetPYRComp(float *pyr, unsigned char *tptr, short type)
{
    int c = 0;
    if (TypeFlags[0] & type)
        pyr[0] += CompressAng[tptr[c++]];
    if (TypeFlags[1] & type)
        pyr[1] += CompressAng[tptr[c++]];
    if (TypeFlags[2] & type)
        pyr[2] += CompressAng[tptr[c++]];
    return c;
}

GDL_STATIC int GetXYZ(float *xyz, struct anim *anim, short type, int c)
{
    int i;
    for (i = 0; i < 3; i++) {
        if (TypeFlags[3 + i] & type)
            xyz[i] = ((float *)anim)[c++];
        else
            xyz[i] = 0.0f;
    }
    return c;
}

GDL_STATIC int GetXYZComp(float *xyz, unsigned char *tptr, short type, int c)
{
    if (TypeFlags[3] & type)
        xyz[0] += CompressPos[tptr[c++]];
    if (TypeFlags[4] & type)
        xyz[1] += CompressPos[tptr[c++]];
    if (TypeFlags[5] & type)
        xyz[2] += CompressPos[tptr[c++]];
    return c;
}

GDL_STATIC void GetScale(float *sxyz, struct anim *anim, short type, int c)
{
    float *src = (float *)anim + c;
    int i;
    for (i = 0; i < 3; i++) {
        if (TypeFlags[6 + i] & type)
            sxyz[i] = *src++;
        else
            sxyz[i] = 1.0f;
    }
}

GDL_STATIC void GetScaleComp(float *sxyz, unsigned char *tptr, short type, int c)
{
    if (TypeFlags[6] & type)
        sxyz[0] += CompressUnit[tptr[c++]];
    if (TypeFlags[7] & type)
        sxyz[1] += CompressUnit[tptr[c++]];
    if (TypeFlags[8] & type)
        sxyz[2] += CompressUnit[tptr[c]];
}

GDL_STATIC int NextKey(unsigned int *keys, int first, int numframes)
{
    unsigned int bits;
    int key;
    first++;
    key = first;
    if (first >= numframes)
        return -1;
    if (first >= 32) {
        unsigned int w = (unsigned int)first >> 5;
        numframes -= w << 5;
        first -= w << 5;
        keys += w;
    }
    bits = *keys;
    while (!(bits & (1 << first))) {
        first++;
        if (first >= numframes)
            return -1;
        if (first >= 32) {
            bits = *++keys;
            first -= 32;
            numframes -= 32;
        }
        key++;
    }
    return key;
}

GDL_STATIC int PrevKey(unsigned int *keys, int last, int *keycount)
{
    unsigned int bits = *keys;
    int key = 0;
    int i = 0;
    int n = 0;
    int bit = 0;
    for (; i < last; i++) {
        if (bits & (1 << bit)) {
            key = i;
            n++;
        }
        bit++;
        if (bit >= 32) {
            bits = *++keys;
            bit = 0;
        }
    }
    *keycount = n;
    return key;
}

int GetAnimAngXYZVal(struct animdata *data, struct tanimdata *tdata,
                     struct anim *anim, int type, int count, float frame,
                     int numframes)
{
    float *tpos;
    int keycount;
    unsigned int *keys;
    int pidx;
    float *tscale;
    int nidx;
    float dang;
    int c;
    int comp;
    float frac;
    float *ppos;
    float a;
    unsigned char *tptr;
    struct anim *key;

    pidx = data->pidx;
    nidx = data->nidx;
    tpos = tdata->tpos;
    tscale = tdata->tscale;
    keycount = data->keycount;
    ppos = data->ppos;
    keys = (unsigned int *)anim;
    if (type & 0x4000) {
        GetScale(tscale, anim, type,
            GetXYZ(tpos, anim, type,
                GetPYR(tdata->tpyr, anim, type)));
        data->pidx = 0;
        return 1;
    }
    if (frame == 0.0) {
        if (pidx == 0 && nidx == 0)
            return 0;
        anim = (struct anim *)((unsigned int *)anim + ((numframes + 31) >> 5));
        c = GetPYR(data->ppyr, anim, type);
        tdata->tpyr[0] = data->ppyr[0];
        tdata->tpyr[1] = data->ppyr[1];
        tdata->tpyr[2] = data->ppyr[2];
        data->npyr[0] = data->ppyr[0];
        data->npyr[1] = data->ppyr[1];
        data->npyr[2] = data->ppyr[2];
        c = GetXYZ(ppos, anim, type, c);
        tpos[0] = ppos[0];
        tpos[1] = ppos[1];
        tpos[2] = ppos[2];
        data->npos[0] = ppos[0];
        data->npos[1] = ppos[1];
        data->npos[2] = ppos[2];
        GetScale(data->pscale, anim, type, c);
        tscale[0] = data->pscale[0];
        tscale[1] = data->pscale[1];
        tscale[2] = data->pscale[2];
        data->nscale[0] = data->pscale[0];
        data->nscale[1] = data->pscale[1];
        data->nscale[2] = data->pscale[2];
        data->keycount = (type & 0x2000) ? -1 : 0;
        data->pidx = 0;
        data->nidx = 0;
        return 1;
    }
    anim = (struct anim *)((unsigned int *)anim + ((numframes + 31) >> 5));
    if (pidx < 0) {
        c = GetPYR(data->ppyr, anim, type);
        data->npyr[0] = data->ppyr[0];
        data->npyr[1] = data->ppyr[1];
        data->npyr[2] = data->ppyr[2];
        c = GetXYZ(ppos, anim, type, c);
        data->npos[0] = ppos[0];
        data->npos[1] = ppos[1];
        data->npos[2] = ppos[2];
        GetScale(data->pscale, anim, type, c);
        data->nscale[0] = data->pscale[0];
        data->nscale[1] = data->pscale[1];
        data->nscale[2] = data->pscale[2];
        pidx = 0;
        nidx = 0;
        keycount = (type & 0x2000) ? -1 : 0;
    }
    comp = type & 0x2000;
    if (comp)
        anim = (struct anim *)((float *)anim + count);
    while (nidx < frame) {
        int k;
        if (nidx > pidx) {
            data->ppyr[0] = data->npyr[0];
            data->ppyr[1] = data->npyr[1];
            data->ppyr[2] = data->npyr[2];
            ppos[0] = data->npos[0];
            ppos[1] = data->npos[1];
            ppos[2] = data->npos[2];
            data->pscale[0] = data->nscale[0];
            data->pscale[1] = data->nscale[1];
            data->pscale[2] = data->nscale[2];
            pidx = nidx;
        }
        k = NextKey(keys, nidx, numframes);
        if (k >= 0) {
            nidx = k;
            keycount++;
            if (comp) {
                tptr = (unsigned char *)anim + keycount * count;
                GetScaleComp(data->nscale, tptr, type,
                    GetXYZComp(data->npos, tptr, type,
                        GetPYRComp(data->npyr, tptr, type)));
            } else {
                key = (struct anim *)((float *)anim + keycount * count);
                GetScale(data->nscale, key, type,
                    GetXYZ(data->npos, key, type,
                        GetPYR(data->npyr, key, type)));
            }
        } else
            frame = (float)nidx;
    }
    while (pidx > frame) {
        int k;
        if (pidx < nidx) {
            data->npyr[0] = data->ppyr[0];
            data->npyr[1] = data->ppyr[1];
            data->npyr[2] = data->ppyr[2];
            data->npos[0] = ppos[0];
            data->npos[1] = ppos[1];
            data->npos[2] = ppos[2];
            data->nscale[0] = data->pscale[0];
            data->nscale[1] = data->pscale[1];
            data->nscale[2] = data->pscale[2];
            nidx = pidx;
        }
        k = PrevKey(keys, pidx, &keycount);
        if (k >= 0) {
            pidx = k;
            if (comp) {
                tptr = (unsigned char *)anim + keycount * count;
                GetScaleComp(data->pscale, tptr, type,
                    GetXYZComp(ppos, tptr, type,
                        GetPYRComp(data->ppyr, tptr, type)));
            } else {
                key = (struct anim *)((float *)anim + keycount * count);
                GetScale(data->pscale, key, type,
                    GetXYZ(ppos, key, type,
                        GetPYR(data->ppyr, key, type)));
            }
        } else
            frame = (float)pidx;
    }
    if (pidx < nidx && nidx - frame > 0.125) {
        int d;
        frac = frame - pidx;
        d = nidx - pidx;
        if (d < 256)
            frac *= invdelta[d];
        else
            frac /= d;
        dang = data->npyr[0] - data->ppyr[0];
        if (dang > -1.570796327 && dang < _real_3ff921fb54524550)
            tdata->tpyr[0] = dang * frac + data->ppyr[0];
        else
            tdata->tpyr[0] = data->ppyr[0];
        dang = data->npyr[1] - data->ppyr[1];
        if (dang > -1.570796327 && dang < _real_3ff921fb54524550)
            tdata->tpyr[1] = dang * frac + data->ppyr[1];
        else
            tdata->tpyr[1] = data->ppyr[1];
        dang = data->npyr[2] - data->ppyr[2];
        if (dang > -1.570796327 && dang < _real_3ff921fb54524550)
            tdata->tpyr[2] = dang * frac + data->ppyr[2];
        else
            tdata->tpyr[2] = data->ppyr[2];
        tdata->tpos[0] = (data->npos[0] - ppos[0]) * frac + ppos[0];
        tdata->tpos[1] = (data->npos[1] - ppos[1]) * frac + ppos[1];
        tdata->tpos[2] = (data->npos[2] - ppos[2]) * frac + ppos[2];
        tdata->tscale[0] = (data->nscale[0] - data->pscale[0]) * frac + data->pscale[0];
        tdata->tscale[1] = (data->nscale[1] - data->pscale[1]) * frac + data->pscale[1];
        tdata->tscale[2] = (data->nscale[2] - data->pscale[2]) * frac + data->pscale[2];
    } else {
        tdata->tpyr[0] = data->npyr[0];
        tdata->tpyr[1] = data->npyr[1];
        tdata->tpyr[2] = data->npyr[2];
        tdata->tpos[0] = data->npos[0];
        tdata->tpos[1] = data->npos[1];
        tdata->tpos[2] = data->npos[2];
        tdata->tscale[0] = data->nscale[0];
        tdata->tscale[1] = data->nscale[1];
        tdata->tscale[2] = data->nscale[2];
    }
    a = tdata->tpyr[0];
    if (a > _real_400921fb54524550)
        a -= _real_401921fb54524550;
    else if (a <= _real_c00921fb54524550)
        a += _real_401921fb54524550;
    tdata->tpyr[0] = a;
    a = tdata->tpyr[1];
    if (a > _real_400921fb54524550)
        a -= _real_401921fb54524550;
    else if (a <= _real_c00921fb54524550)
        a += _real_401921fb54524550;
    tdata->tpyr[1] = a;
    a = tdata->tpyr[2];
    if (a > _real_400921fb54524550)
        a -= _real_401921fb54524550;
    else if (a <= _real_c00921fb54524550)
        a += _real_401921fb54524550;
    tdata->tpyr[2] = a;
    data->pidx = pidx;
    data->nidx = nidx;
    data->keycount = keycount;
    return 1;
}
