/* GDL_ALPHA_DUMP=<file>: each gameplay frame's scene-tree fade state, to
 * check that the game never depends on how (or whether) a frame is drawn.
 *
 * Game logic reads a node's alpha (MBTreeGetAlpha: enemy fades, the tower
 * crystals' fade), and the draw's MBSetupObject writes the alpha of every
 * distance-faded node (flags 0x100400) it draws. One line a frame:
 *
 *   <frame> tree=<hash> n=<faded nodes> enemies=<hash> items=<hash>
 *
 * tree hashes each distance-faded node's id, type, flags and alpha in walk
 * order; enemies and items hash the alpha MBTreeGetAlpha gives for each
 * live enemy's and item's root node. GDL_ALPHA_DUMP_NODES=1 also lists
 * every distance-faded node (id type flags alpha), one line each. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "shared/enemy.h"
#include "shared/item.h"
#include "shared/mb_node.h"

extern struct mbnode *MBNodeHead;
extern int lbl_00BCDF8C; /* main.c's main_state: 9 in play */

static FILE *out;
static int on = -1, nodes;

static uint64_t mix(uint64_t h, uint64_t v)
{
    h ^= v + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2);
    return h;
}

static void walk(struct mbnode *n, uint64_t *h, unsigned *count, int depth)
{
    for (; n; n = n->next) {
        if (n->flags & 0x100400) {
            *h = mix(*h, ((uint64_t)n->id << 40) | ((uint64_t)(unsigned char)n->type << 32) | n->flags);
            *h = mix(*h, n->alpha);
            (*count)++;
            if (nodes)
                fprintf(out, "  %u %d %08X %u\n", n->id, n->type, n->flags, n->alpha);
        }
        if (n->child && depth < 64)
            walk(n->child, h, count, depth + 1);
    }
}

void gdl_alpha_dump_frame(uint64_t frame)
{
    uint64_t th = 0, eh = 0, ih = 0;
    unsigned count = 0;

    if (on < 0) {
        const char *p = getenv("GDL_ALPHA_DUMP");
        const char *v = getenv("GDL_ALPHA_DUMP_NODES");
        on = p && *p && (out = fopen(p, "w")) != NULL;
        nodes = v && *v == '1';
    }
    if (!on || lbl_00BCDF8C != 9)
        return;
    walk(MBNodeHead, &th, &count, 0);
    for (int i = 0; i < NumEnemies; i++)
        if (enemies[i].state && enemies[i].objgrp.node)
            eh = mix(eh, ((uint64_t)i << 8) | enemies[i].objgrp.node->alpha);
    for (int i = 0; i < NumItems; i++)
        if (Items[i].active != -1 && Items[i].objgrp.node)
            ih = mix(ih, ((uint64_t)i << 8) | Items[i].objgrp.node->alpha);
    fprintf(out, "%llu tree=%016llX n=%u enemies=%016llX items=%016llX\n", (unsigned long long)frame,
            (unsigned long long)th, count, (unsigned long long)eh, (unsigned long long)ih);
    fflush(out);
}
