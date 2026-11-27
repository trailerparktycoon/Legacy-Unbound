/* code\game\glue.c, first part: 0x4B5D0-0x4B790 (UpdateObjColOffset to
 * GetObjWorldMat). CheckMat4 is empty and was folded. LoadModel (not matching
 * yet) is glue_1b.c; AllocModel is in glue_2.c. */
#include "game/glue.h"

void UpdateObjColOffset(struct OBJGRP *obj, float *coll_offset)
{
    float offset[3];

    if (coll_offset && !(obj->flags & 1)) {
        if (obj->flags & 2) {
            obj->coll_pos[0] = obj->worldmat[3][0] + coll_offset[0];
            obj->coll_pos[1] = obj->worldmat[3][1] + coll_offset[1];
            obj->coll_pos[2] = obj->worldmat[3][2] + coll_offset[2];
        } else {
            WorldVector(coll_offset, offset, obj->worldmat);
            obj->coll_pos[0] = offset[0] + obj->worldmat[3][0];
            obj->coll_pos[1] = offset[1] + obj->worldmat[3][1];
            obj->coll_pos[2] = offset[2] + obj->worldmat[3][2];
        }
    } else {
        obj->coll_pos[0] = obj->worldmat[3][0];
        obj->coll_pos[1] = obj->worldmat[3][1];
        obj->coll_pos[2] = obj->worldmat[3][2];
    }
}

void UpdateObjAttnOffset(struct OBJGRP *obj, float *attn_offset)
{
    float offset[3];

    if (attn_offset && !(obj->flags & 1)) {
        if (obj->flags & 2) {
            obj->attn_pos[0] = obj->worldmat[3][0] + attn_offset[0];
            obj->attn_pos[1] = obj->worldmat[3][1] + attn_offset[1];
            obj->attn_pos[2] = obj->worldmat[3][2] + attn_offset[2];
        } else {
            WorldVector(attn_offset, offset, obj->worldmat);
            obj->attn_pos[0] = offset[0] + obj->worldmat[3][0];
            obj->attn_pos[1] = offset[1] + obj->worldmat[3][1];
            obj->attn_pos[2] = offset[2] + obj->worldmat[3][2];
        }
    } else {
        obj->attn_pos[0] = obj->worldmat[3][0];
        obj->attn_pos[1] = obj->worldmat[3][1];
        obj->attn_pos[2] = obj->worldmat[3][2];
    }
}

void UpdateObjOffsets(struct OBJGRP *obj, float *coll_offset, float *attn_offset)
{
    UpdateObjColOffset(obj, coll_offset);
    UpdateObjAttnOffset(obj, attn_offset);
}

void UpdateObjWorldMat(struct OBJGRP *obj)
{
    if (obj && obj->node) {
        CopyMat4(obj->worldmat, obj->node->mat);
        UnparentMatrix(obj->node->mat, obj->node->parent);
    }
}

void GetObjWorldMat(struct OBJGRP *obj, float *coll_offset, float *attn_offset)
{
    if (obj) {
        if (obj->node) {
            GetWorldMat(obj->node, obj->worldmat, 0);
            UpdateObjColOffset(obj, coll_offset);
            UpdateObjAttnOffset(obj, attn_offset);
        } else {
            CopyMat4(unitmat, obj->worldmat);
        }
    }
}
