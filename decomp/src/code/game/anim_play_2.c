/* code\game\anim_play.c, second run: InterpPYR to ZeroAnimData
 * (0x15750-0x15930). */
#include "game/anim.h"
#include "shared/rdata.h"

/* Shared constant vectors (code\mb): unitvector is {1, 1, 1}. */
extern float unitvector[3];

void GetAnimAngXYZVal(struct animdata *data, struct tanimdata *tdata,
                      struct anim *anim, int type, int count, float frame,
                      int numframes);

void InterpPYR(float frac, float *pyr0, float *pyr1, float *res)
{
    int i;
    for (i = 0; i < 3; i++) {
        float a = pyr0[i];
        float b = pyr1[i];
        if (a != b) {
            b -= a;
            if (b > _real_400921fb54524550)
                b -= _real_401921fb54524550;
            if (b <= _real_c00921fb54524550)
                b += _real_401921fb54524550;
            res[i] = b * frac + a;
        } else
            res[i] = a;
    }
}

void InterpXYZ(float frac, float *xyz0, float *xyz1, float *res)
{
    int i;
    for (i = 0; i < 3; i++) {
        float a = xyz0[i];
        float b = xyz1[i];
        if (a != b)
            res[i] = (b - a) * frac + a;
        else
            res[i] = a;
    }
}

void CalcAnimData(struct animdata *data, struct tanimdata *tdata,
                  struct anim *anim, int type, int count, float frame,
                  int numframes)
{
    GetAnimAngXYZVal(data, tdata, anim, type, count, frame, numframes);
}

void InitAnimData(struct animdata *data, struct animseqinfo *animseq)
{
    data->seq = animseq;
    data->pidx = -1;
    data->nidx = 0;
    data->keycount = -1;
    data->xpyr[0] = 0.0f;
    data->xpyr[1] = 0.0f;
    data->xpyr[2] = 0.0f;
    data->npyr[0] = 0.0f;
    data->npyr[1] = 0.0f;
    data->npyr[2] = 0.0f;
    data->ppyr[0] = 0.0f;
    data->ppyr[1] = 0.0f;
    data->ppyr[2] = 0.0f;
    data->xpos[0] = 0.0f;
    data->xpos[1] = 0.0f;
    data->xpos[2] = 0.0f;
    data->npos[0] = 0.0f;
    data->npos[1] = 0.0f;
    data->npos[2] = 0.0f;
    data->ppos[0] = 0.0f;
    data->ppos[1] = 0.0f;
    data->ppos[2] = 0.0f;
    data->xscale[0] = unitvector[0];
    data->xscale[1] = unitvector[1];
    data->xscale[2] = unitvector[2];
    data->nscale[0] = unitvector[0];
    data->nscale[1] = unitvector[1];
    data->nscale[2] = unitvector[2];
    data->pscale[0] = unitvector[0];
    data->pscale[1] = unitvector[1];
    data->pscale[2] = unitvector[2];
}

void ZeroAnimData(struct animdata *data)
{
    data->xpyr[0] = 0.0f;
    data->xpyr[1] = 0.0f;
    data->xpyr[2] = 0.0f;
    data->xpos[0] = 0.0f;
    data->xpos[1] = 0.0f;
    data->xpos[2] = 0.0f;
    data->xscale[0] = unitvector[0];
    data->xscale[1] = unitvector[1];
    data->xscale[2] = unitvector[2];
    data->pidx = -1;
    data->nidx = 0;
}
