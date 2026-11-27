/* struct mbnode, the code\mb scene-tree node (layout from the PDB). */
#ifndef SHARED_MB_NODE_H
#define SHARED_MB_NODE_H

struct mbnode {
    float mat[4][4];
    float scale[4];
    unsigned short id;
    char type;
    unsigned char alpha;
    float zsort_add;
    unsigned int texaltidx;
    short texchangeidx;
    unsigned char tex_shift_idx;
    unsigned char extra_byte;
    unsigned int flags;
    unsigned int color;
    short zmod;
    short ambient_add;
    unsigned int index;
    union {
        void *p; /* per-type data (containerdata, triggerdata, ...); not typed yet */
    } data;
    struct mbnode *parent;
    struct mbnode *child;
    struct mbnode *next;
};

#endif
