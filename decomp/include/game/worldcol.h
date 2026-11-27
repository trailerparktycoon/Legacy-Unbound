/* code\game\worldcol.c: line and sphere collision against the world's
 * collision triangles. */
#ifndef GAME_WORLDCOL_H
#define GAME_WORLDCOL_H

#include "shared/world.h"

/* The collision globals are communal .bss the PDB has at shifting deltas,
 * so they keep their lbl_ names; the names here are the PDB's for what each
 * one does. */
#define ColFirstP lbl_00BABF80      /* the test line's start */
#define ColLastP lbl_00BABFF0       /* its end */
#define ColDirVec lbl_00BAC0D0      /* its unit direction */
#define ColVecLen lbl_00BAC0E4      /* its length */
#define ColMinY lbl_00BAC0CC
#define ColMaxY lbl_00BAC000
#define ColMinNormY lbl_00BAC150
#define ColMaxNormY lbl_00BAC0C8
#define CheckNum lbl_00BAC14C       /* the pass stamp in coltrichecked */
#define TColFirstP lbl_00BEC080     /* the line in an object's own space */
#define TColLastP lbl_00BEC070
#define col_tri lbl_00BAC0E8
#define col_tri_idx lbl_00BAC148
#define obj_col_pos lbl_00BAC050    /* the nearest hit on a 0x200 object */
#define obj_col_dist lbl_00BAC060
#define obj_col_obj lbl_00BAC064
#define cam_col lbl_00BABFA0
#define wall_col lbl_00BAC080
#define floor_col lbl_00BAC100

extern float ColFirstP[3];
extern float ColLastP[3];
extern float ColDirVec[3];
extern float ColVecLen;
extern float ColMinY;
extern float ColMaxY;
extern float ColMinNormY;
extern float ColMaxNormY;
extern char CheckNum;
extern float TColFirstP[3];
extern float TColLastP[3];
extern struct coltri *col_tri;
extern int col_tri_idx;
extern float obj_col_pos[3];
extern float obj_col_dist;
extern struct worldobj *obj_col_obj;

extern int CheckFlags;
/* worldcol.c's file statics, defined there (static) */
#ifndef WORLDCOL_STATICS
extern struct worldobj *col_obj;
extern float col_dist;
extern float col_pos[4];
#endif

struct worldcol {
    float mat[4][4];            /* 0x00 */
    float sqdist;               /* 0x40 */
    struct worldobj *wobj;      /* 0x44 */
}; /* 0x48 */

extern struct worldcol cam_col;
extern struct worldcol wall_col;
extern struct worldcol floor_col;

struct coltri {
    short miny;                 /* 0x00 */
    short maxy;                 /* 0x02 */
    float scale;                /* 0x04 */
    float norm[3];              /* 0x08 */
    float V1[3];                /* 0x14 */
    short v2x;                  /* 0x20 */
    short v2z;                  /* 0x22 */
    short v3x;                  /* 0x24 */
    short v3z;                  /* 0x26 */
}; /* 0x28 */

float PointLineColl(float *pt, float *linea, float *lineb, float *colpt);
void CreateMat3Norm(float (*m)[4], float *n, float s);
float CTriListCollide(int ctriidx, int ntris, float rad, struct coltri **coltri,
                      short *trilist, float *colpos, int tcolminy, int tcolmaxy,
                      int ignorenorm);
void WorldObjCollide(struct worldobj *wobj, float rad, int ntris, short *trilist,
                     float (*tmat)[4]);
int ExitCollisionEarly(void);
int NextGrid(int *gridx, int *gridz, float dx, float dz, float slope, float rad);
struct worldobj *FloorCollide(float *pos, struct worldcol *floorcol, float rad,
                              float topdy, float botdy, int line, int nocol);
float FloorPos(float *pos, float defy, float rad, int nocol);
int FastWallCollide(float *startp, float *endp, float *collp, int nocol);
struct worldobj *PlayerWallCollide(float *startp, float *endp, float *collp,
                                   float rad);
struct worldobj *EnemyWallCollide(float *startp, float *endp, float *collp,
                                  float rad);
int SlideAlongWall(float *ppos, float *dpos, float *colp, float *wallnorm,
                   float rad);
struct worldobj *WeaponWallCollide(float *startp, float *endp, float *collp,
                                   float rad);
int CameraCollide(float *startp, float *endp);

#endif
