/* code\game\glue.c: object matrices and model loading. Types from
 * shell3D.pdb. */
#ifndef GAME_GLUE_H
#define GAME_GLUE_H

#include "shared/player.h"   /* struct OBJGRP */

struct atreelist;


void UpdateObjColOffset(struct OBJGRP *obj, float *coll_offset);
void UpdateObjAttnOffset(struct OBJGRP *obj, float *attn_offset);
void UpdateObjOffsets(struct OBJGRP *obj, float *coll_offset, float *attn_offset);
void UpdateObjWorldMat(struct OBJGRP *obj);
void GetObjWorldMat(struct OBJGRP *obj, float *coll_offset, float *attn_offset);
int LoadModel(char *dir, struct atreelist **atreelist, int dotexmodinit, int preload_model);
int AllocModel(char *dir, struct atreelist **atreelist);

/* Callees in other files. */
void WorldVector(float *bodvec, float *uvec, float (*uvs)[4]);
void CopyMat4(float (*a)[4], float (*b)[4]);
void GetWorldMat(struct mbnode *node, float (*mat)[4], float *offset);
void UnparentMatrix(float (*mat)[4], struct mbnode *pnode);
int MBOX_LoadModel(char *dir);
int MBOX_AllocModel(char *dir);
int FileExists(char *dir, char *name);
void *AllocFile(const char *dir, const char *name);
int FileSize(const char *dir, const char *name);
void *AllocMem(int amount);
void SetupAtreeList(struct atreelist *list, int model, int index);
void InitTexMods(struct atreelist *list, int model);

extern float unitmat[4][4];

#endif
