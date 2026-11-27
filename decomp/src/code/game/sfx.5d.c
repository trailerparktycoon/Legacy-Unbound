/* code\game\sfx.c, eighth part: 0x7AC60-0x7AD50 (_ChangeEffect). */
struct atreeheader;

/* Effect node, flags and ambient only. */
struct mbnode {
    char pad00[0x60];
    unsigned int flags;         /* 0x60 */
    char pad64[6];
    short ambient;              /* 0x6a */
};

struct anode {
    struct mbnode *node;        /* 0x00 */
};

/* Effect headers: 12 bytes each. */
struct fxhdr {
    struct atreeheader *hdr;
    int zmod;
    int alpha;
};

#include "shared/objgrp.h"

/* Effects[] entry, 0xF0 bytes. */
struct effect {
    char pad00[0x14];
    struct mbnode *node;        /* 0x14 */
    union {
        struct anode *atree;    /* 0x18: atree.root */
        struct atree atree_;
    };
    char pad60[0x74];
    void *streak;               /* 0xd4 */
    char padD8[8];
    void *dmgdebug;             /* 0xe0 */
    void *targetnode;           /* 0xe4 */
    short parent;               /* 0xe8 */
    char padea[2];
    void *additem;              /* 0xec */
};
#if !defined(__LP64__) && !defined(_WIN64)
typedef char effect_size_check[sizeof(struct effect) == 0xF0 ? 1 : -1];
#endif

extern struct fxhdr EffectHeaders[0xda];
extern struct effect Effects[];

void DeleteEffect(int idx, int arg);
void AtreeDelete(struct anode **atree);
struct anode *AtreeInit(struct atreeheader *hdr, struct anode **atree,
                        char *prefix, int flags);
void MBNodeSetParent(struct mbnode *node, struct mbnode *parent);
void MBTreeSetZMod(struct mbnode *node, int zmod, int subtree);
void MBTreeSetAlpha(struct mbnode *node, int alpha, int subtree);
void MBTreeSetAmbientAdd(struct mbnode *node, int ambient, int subtree);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);

void ChangeEffect(int idx, int type, unsigned int flags)
{
    struct effect *e = &Effects[idx];
    struct fxhdr *h = &EffectHeaders[type];
    int ambient;

    if (h && h->hdr) {
        if (e->parent >= 0) {
            DeleteEffect(e->parent, 1);
            e->parent = -1;
        }
        flags |= e->atree->node->flags & 0x890;
        ambient = e->atree->node->ambient;
        AtreeDelete(&e->atree);
        e->atree = AtreeInit(h->hdr, &e->atree, 0, 0);
        MBNodeSetParent(e->atree->node, e->node);
        MBTreeSetZMod(e->node, h->zmod, 1);
        MBTreeSetAlpha(e->node, h->alpha, 1);
        if (ambient)
            MBTreeSetAmbientAdd(e->node, ambient, 1);
        MBTreeSetFlags(e->node, flags, 1);
    }
}
