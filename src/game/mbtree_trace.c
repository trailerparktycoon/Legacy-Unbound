/* A trace of the engine's node tree, for the Switch MBTreeInit crash
 * (hardware runs 11 to 13: MBNodeOrder couldn't find a root node in
 * MBNodeHead's sibling chain). With GDL_TRACE_MBTREE=1 (env.txt) it logs
 * every MBNewNode(parent) result, which is where nodes join the tree, and
 * the root chain before and after each MBNodeOrder call.
 *
 * The decomp is untouched: the gdl NRO links with --wrap=MBNodeOrder and
 * --wrap=MBNewNode, so calls from other objects come here first and go on
 * to the game's own functions (__real_*). Calls inside the same object
 * aren't wrapped; MBNewNode's own MBNodeInsert is the insert this logs. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "shared/mb_node.h"

extern struct mbnode *MBNodeHead;

struct mbnode *__real_MBNewNode(struct mbnode *parent, float (*mat)[4], int type);
void __real_MBNodeOrder(struct mbnode *first, struct mbnode *second);

static int tracing = -1;

static int on(void)
{
    if (tracing < 0) {
        const char *e = getenv("GDL_TRACE_MBTREE");
        tracing = e && strcmp(e, "0") != 0;
    }
    return tracing;
}

static void dump_roots(const char *when)
{
    const struct mbnode *n = MBNodeHead;
    int k = 0;

    printf("gdl: mbtree: %s: MBNodeHead %p\n", when, (const void *)n);
    for (; n && k < 64; n = n->next, k++)
        printf("gdl: mbtree:   root[%d] %p type %d parent %p child %p next %p\n", k, (const void *)n,
               (int)n->type, (const void *)n->parent, (const void *)n->child, (const void *)n->next);
    if (n)
        printf("gdl: mbtree:   ... (more than 64 roots; stopped)\n");
    fflush(stdout);
}

struct mbnode *__wrap_MBNewNode(struct mbnode *parent, float (*mat)[4], int type)
{
    struct mbnode *node = __real_MBNewNode(parent, mat, type);

    if (on()) {
        printf("gdl: mbtree: MBNewNode(parent %p, type %d) = %p; MBNodeHead %p\n",
               (const void *)parent, type, (const void *)node, (const void *)MBNodeHead);
        fflush(stdout);
    }
    return node;
}

void __wrap_MBNodeOrder(struct mbnode *first, struct mbnode *second)
{
    if (on()) {
        printf("gdl: mbtree: MBNodeOrder(first %p parent %p, second %p parent %p)\n",
               (const void *)first, first ? (const void *)first->parent : NULL,
               (const void *)second, second ? (const void *)second->parent : NULL);
        dump_roots("before");
    }
    __real_MBNodeOrder(first, second);
    if (on())
        dump_roots("after");
}
