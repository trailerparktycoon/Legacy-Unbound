/* code\game\sfx.c, eighth part: 0x7A7F0-0x7AA90 (_DmgFxCircleUpdate to
 * _SetSkinFX, 8 functions). _DmgFxNodeUpdate before it is parked (the
 * scale locals do not line up); _DeleteEffect after it calls ZeroEffect, a
 * register-argument static, and stays asm. */
struct mbnode;

/* Effect node as far as these functions use it. */
struct fxnode {
    float mat[4][4];
    float scale[3];             /* 0x40 */
    char pad4c[0x14];
    unsigned int flags;         /* 0x60 */
    char pad64[0x10];
    struct fxnode *owner;       /* 0x74 */
    struct fxnode *child;       /* 0x78 */
};

#define skinfx objgrp_skinfx /* this file keeps its own skinfx names */
#include "shared/objgrp.h"
#undef skinfx

/* Effects[] entry, 0xF0 bytes. */
struct effect {
    char pad00[0x10];
    int light;                  /* 0x10 */
    struct fxnode *node;        /* 0x14 */
    struct atree atree;         /* 0x18 */
    int type;                   /* 0x60 */
    int flags;                  /* 0x64 */
    int life;                   /* 0x68, a float read as int when cleared */
    int f6c;                    /* 0x6c */
    float expire;               /* 0x70 */
    int f74;                    /* 0x74 */
    int f78;                    /* 0x78 */
    char pad7c[0x1c];
    float size;                 /* 0x98 */
    float f9c;                   /* 0x9c */
    char pada0[0x0c];
    int damage;                 /* 0xac */
    float fb0;                  /* 0xb0 */
    unsigned int dmgflags;      /* 0xb4 */
    int dmgval;                 /* 0xb8 */
    short owner;                /* 0xbc */
    char padbe[6];
    short morph;                /* 0xc4 */
    char padc6[2];
    int fc8;                    /* 0xc8 */
    char padcc[8];
    void *streak;               /* 0xd4 */
    char padd8[8];
    struct fxnode *dmgnode;     /* 0xe0 */
    union {
        int hittarget;          /* 0xe4: the PDB's targetnode */
        void *targetnode;
    };
    short parent;               /* 0xe8 */
    short id;                   /* 0xea */
    union {
        int fec;                /* 0xec: the PDB's additem */
        void *additem;
    };
};
#if !defined(__LP64__) && !defined(_WIN64)
typedef char effect_size_check[sizeof(struct effect) == 0xF0 ? 1 : -1];
#endif

struct skinfx {
    float time;                 /* 0x00 */
    float pos;                  /* 0x04 */
    float rate;                 /* 0x08 */
    int tex;                    /* 0x0c */
    int count;                  /* 0x10 */
    float ambient;              /* 0x14 */
};

extern unsigned int vb_elapsed;
extern int lbl_00BAF334;
extern int lbl_00BAF338;
extern char lbl_0012783C[];
extern char lbl_00127844[];

void DmgFxNodeUpdate(struct fxnode *node, float x, float y, float pitch,
                     float yaw, int cone);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBTreeSetAlpha(struct mbnode *node, int alpha, int subtree);
void MBTreeSetAltTex(struct mbnode *node, int a, int b, int c);
void MBTreeSetAmbientAdd(struct mbnode *node, int a, int b);
struct mbnode *MBOX_NewObject(char *name, float (*mat)[4], struct mbnode *parent,
                              unsigned int flags);

void DmgFxCircleUpdate(struct fxnode *node, float size, int cone)
{
    DmgFxNodeUpdate(node, size, size, 0, 0, cone);
}

void DmgFxConeUpdate(struct fxnode *node, float x, float y, float pitch,
                     float yaw, int cone)
{
    DmgFxNodeUpdate(node, x, y, pitch, yaw, cone);
}

struct fxnode *DmgFxNodeAdd(float x, float y, float pitch, float yaw,
                            struct mbnode *parent, float *pos, int alpha,
                            int cone)
{
    struct fxnode *node;
    unsigned int flags = 0x401808;

    if (x == 0.0) {
        y = x = 0.01f;
        flags = 0x401809;
    }
    node = (struct fxnode *)MBOX_NewObject(cone ? lbl_0012783C : lbl_00127844, 0,
                                           parent, flags);
    node->mat[3][0] = pos[0];
    node->mat[3][1] = pos[1];
    node->mat[3][2] = pos[2];
    DmgFxNodeUpdate(node, x, y, pitch, yaw, 1);
    if (flags & 1)
        MBTreeSetFlags((struct mbnode *)node, 1, 0);
    if (alpha > 0)
        MBTreeSetAlpha((struct mbnode *)node, alpha, 0);
    return node;
}

struct fxnode *DmgFxCircleAdd(float size, float a2, float a3,
                              struct mbnode *parent, float *pos, int alpha)
{
    return DmgFxNodeAdd(size, size, a2, a3, parent, pos, alpha, 0);
}

struct fxnode *DmgFxConeAdd(float x, float y, float pitch, float yaw,
                            struct mbnode *parent, float *pos, int alpha)
{
    return DmgFxNodeAdd(x, y, pitch, yaw, parent, pos, alpha, 1);
}

void DoProcessSkinFX(struct skinfx *fx, struct mbnode *mb, struct fxnode *n)
{
    int saved = 0;
    int tex, alt;

    if (n) {
        saved = n->flags;
        n->flags |= 0x10;
    }
    if (fx->time > 0) {
        tex = fx->tex;
        alt = (tex == lbl_00BAF334 || tex == lbl_00BAF338) ? -3 : -4;
        MBTreeSetAltTex(mb, alt, (int)fx->pos + tex, 1);
        MBTreeSetAmbientAdd(mb, (int)fx->ambient, 1);
    } else {
        MBTreeSetAltTex(mb, -1, 0, 1);
        MBTreeSetAmbientAdd(mb, 0, 1);
    }
    if (n)
        n->flags = saved;
}

int ProcessSkinFX(struct skinfx *fx, struct mbnode *mb, struct fxnode *n)
{
    if (fx->time > 0) {
        fx->pos += (float)(vb_elapsed >> 1) * fx->rate;
        if (fx->pos >= fx->time) {
            if (fx->count) {
                int c = fx->count - 1;
                fx->pos = 0;
                fx->count = c;
            } else {
                fx->time = 0;
            }
        }
        DoProcessSkinFX(fx, mb, n);
        return 1;
    }
    return 0;
}

void SetSkinFX(struct skinfx *fx, int tex, int time, float rate, int count)
{
    fx->time = time;
    fx->rate = rate;
    fx->tex = tex;
    fx->pos = -rate;
    fx->count = count;
    fx->ambient = 999.0f;
}
