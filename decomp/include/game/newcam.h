/* code\game\newcam.c: the game and debug cameras (struct newcam from
 * shell3D.pdb). */
#ifndef GAME_NEWCAM_H
#define GAME_NEWCAM_H

struct mbnode;
struct player;

struct newcam {
    float mat[3][4];                         /* 0x000 */
    float pos[4];                            /* 0x030 */
    float normal[4][4];                      /* 0x040 */
    float vel[3];                            /* 0x080 */
    float pyr[3];                            /* 0x08C */
    float pyr_vel[3];                        /* 0x098 */
    float attn[3];                           /* 0x0A4 */
    float attn_ref[3];                       /* 0x0B0 */
    float attn_vel_dir[3];                   /* 0x0BC */
    float attn_vel_dir_vel[3];               /* 0x0C8 */
    float attn_dist;                         /* 0x0D4 */
    float attn_dist_vel;                     /* 0x0D8 */
    float cur_max_dist;                      /* 0x0DC */
    float lookdir[3];                        /* 0x0E0 */
    float yaw;                               /* 0x0EC */
    float yaw_vel;                           /* 0x0F0 */
    float dist;                              /* 0x0F4 */
    float dist_vel;                          /* 0x0F8 */
    float dist_frac;                         /* 0x0FC */
    float viewdist;                          /* 0x100 */
    float pitch;                             /* 0x104 */
    float pitch_vel;                         /* 0x108 */
    float hang;                              /* 0x10C */
    float aspect;                            /* 0x110 */
    float histAttnPos[9][3];                 /* 0x114 */
    float histDist[9];                       /* 0x180 */
    int histIndex;                           /* 0x1A4 */
    int lastTransmitter;                     /* 0x1A8 */
    float frameCount;                        /* 0x1AC */
}; /* 0x1B0 */

/* PDB TRANSMITTER, 0x28 bytes. */
struct TRANSMITTER {
    unsigned char attract;                   /* 0x00 */
    unsigned char delay;                     /* 0x01 */
    short active;                            /* 0x02 */
    float pos[4];                            /* 0x04 */
    float pyr[4];                            /* 0x14 */
    struct mbnode *node;                     /* 0x24 */
}; /* 0x28 */

/* newcam.c file statics (src/bss/code/game/newcam.c while asm uses them). */
extern struct newcam *DebugCam;
extern struct newcam DebugCamera;
extern struct newcam *StdCam;
extern unsigned char curTransAlpha;
extern int newcam_inited;

/* Other files' data. */
extern struct TRANSMITTER Transmitters[256];
extern int Cur3DTransmitter;
extern int resetStdCam;

void CamReset(struct newcam *cam);
int CamUpdate(struct newcam *cam);
void DebugCamInit(void);
void DebugCamControlInputs(void);
void DebugCamUpdate(void);
void StdCamFreeze(void);
void StdCamReturn(void);
int NewCamLimitPlayerDpos(struct newcam *cam, struct player *pp, float *dpos, int slideok);
void StdCamLimitPlayerDpos(struct player *pp, float *dpos, int slideok);

void MBCameraUpdate(float *pos, float (*uvs)[4]);
void MBWindowSetHang(float hangle);
void MBWindowProjection(float view_angle_horiz, float aspect);
void MBTreeSetAlpha(struct mbnode *node, int alpha, int subtree);

#endif
