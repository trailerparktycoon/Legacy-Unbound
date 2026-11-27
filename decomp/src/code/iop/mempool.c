/* code\iop\mempool.c: the sound memory pools (free and claimed block lists).
 * The whole retail file in one unit: the list helpers take their arguments
 * in registers (the PDB's "enregistered"), which cl only does for callers
 * in the same object. pool_available_total, disposer, pool_dispose and the
 * other pool_alloc variants are not in the image (/OPT:REF).
 * The unit owns the file's .bss (0x1A5C98-0x1A7CAC). */
#include "iop/iop.h"

int printf(const char *fmt, ...);
void *memset(void *dst, int c, unsigned int n);
void qsort(void *base, unsigned int num, unsigned int width,
           int (*compare)(const void *, const void *));

/* code\iop\err.c: empty, folded into AudioEndGame. */
#define ErrorDie ((void (*)())AudioEndGame)

/* The file's .bss (PDB .data 0x8FA80 and 0x91A88, at +0x116218). */
static struct _memblk *gBlk = 0;
static int gBlk_z = 0;
static struct _memblk *gcSort[0x800] = {0};
static volatile int sPoolSem = 0;
static volatile int gLockThid = 0;
static int gnLock = 0;

extern char lbl_00131150[]; /* "DCSERROR: " */
extern char lbl_0013115C[]; /* "No more free MemBlk's\n" */
extern char lbl_00131174[]; /* "DCS: " */
extern char lbl_0013117C[]; /* "MEMLOCK is saving your skin!\n" */
extern char lbl_0013119C[]; /* "DCSFATAL: " */
extern char lbl_001311A8[]; /* "LIST Null link\n" */
extern char lbl_001311B8[]; /* "DCSFATAL: " */
extern char lbl_001311C4[]; /* "LIST Bad node 0x%08x <- 0x%08x\n" */
extern char lbl_001311E4[]; /* "DCSFATAL: " */
extern char lbl_001311F0[]; /* "LIST Bad node 0x%08x -> 0x%08x\n" */
extern char lbl_00131238[]; /* "DCS: " */
extern char lbl_00131240[]; /* "WARNING: pool_new rounding block up to next power of 2: 0x%08x\n" */
extern char lbl_00131280[]; /* "DCSERROR: " */
extern char lbl_0013128C[]; /* "pool_alloc IGNORING already-allocated block 0x%08x\n" */
extern char lbl_001312C0[]; /* "DCSERROR: " */
extern char lbl_001312CC[]; /* "pool_alloc IGNORING 0-byte request\n" */
extern char lbl_001312F0[]; /* "DCSERROR: " */
extern char lbl_001312FC[]; /* "pool_alloc failed %d bytes (%d biggest, %d total)\n" */
extern char lbl_00131330[]; /* "DCSERROR: " */
extern char lbl_0013133C[]; /* "pool_alloc IGNORING already-allocated block 0x%08x\n" */
extern char lbl_00131370[]; /* "DCSERROR: " */
extern char lbl_0013137C[]; /* "pool_alloc IGNORING 0-byte request\n" */
extern char lbl_001313A0[]; /* "DCSERROR: " */
extern char lbl_001313AC[]; /* "pool_alloc failed %d bytes (%d biggest, %d total)\n" */
extern char lbl_00131430[]; /* "DCSERROR: " */
extern char lbl_0013143C[]; /* "pool_free ran out of FREE blocks! increase pool_init() value\n" */

static void memblk_discard(struct _memblk *p)
{
    p->next = NULL;
    p->prev = NULL;
    p->addr = NULL;
}

static struct _memblk *memblk_obtain(void)
{
    struct _memblk *ret = NULL;
    struct _memblk *p;
    int i;

    for (i = 0; i < gBlk_z; i++) {
        p = &gBlk[i];
        if (p->addr == NULL) {
            ret = p;
            goto done;
        }
    }
    printf(lbl_00131150);
    printf(lbl_0013115C);
done:
    return ret;
}

static int memblk_cmpaddr(const struct _memblk **a, const struct _memblk **b)
{
    return (*a)->addr - (*b)->addr;
}

static void LOCK(void)
{
    int thid = GetThreadId();

    if (thid != gLockThid) {
        if (gLockThid != 0) {
            printf(lbl_00131174);
            printf(lbl_0013117C);
        }
        WaitSema(sPoolSem);
        gLockThid = thid;
    }
    gnLock++;
}

static void UNLOCK(void)
{
    if (--gnLock <= 0) {
        SignalSema(sPoolSem);
        gLockThid = 0;
        gnLock = 0;
    }
}

static void list_verify(struct _list *list)
{
    struct _memblk *p = list->head;

    if (p == NULL)
        return;
    do {
        if (p->next == NULL || p->prev == NULL) {
            printf(lbl_0013119C);
            printf(lbl_001311A8);
            ErrorDie();
        }
        if (p != p->prev->next) {
            printf(lbl_001311B8);
            printf(lbl_001311C4, p, p->prev);
            ErrorDie();
        }
        if (p != p->next->prev) {
            printf(lbl_001311E4);
            printf(lbl_001311F0, p, p->next);
            ErrorDie();
        }
        p = p->next;
    } while (p != list->head);
}

static void list_remove(struct _list *list, struct _memblk *node)
{
    list_verify(list);
    if (node == node->next) {
        list->head = NULL;
    } else {
        if (list->head == node)
            list->head = node->next;
        node->next->prev = node->prev;
        node->prev->next = node->next;
    }
    list_verify(list);
}

static void list_insert_tail(struct _list *list, struct _memblk *node)
{
    list_verify(list);
    if (list->head != NULL) {
        node->next = list->head;
        node->prev = list->head->prev;
        node->next->prev = node;
        node->prev->next = node;
    } else {
        node->prev = node;
        node->next = node;
        list->head = node;
    }
    list_verify(list);
}

static void list_insert_head(struct _list *list, struct _memblk *node)
{
    list_insert_tail(list, node);
    list->head = node;
}

static void list_insert_size(struct _list *list, struct _memblk *node)
{
    struct _memblk **pp = &list->head;

    list_verify(list);
    if (list->head == NULL) {
        node->prev = node;
        node->next = node;
        list->head = node;
        list_verify(list);
        return;
    }
    while (node->size > (*pp)->size) {
        pp = &(*pp)->next;
        if (*pp == list->head)
            break;
    }
    node->next = *pp;
    node->prev = (*pp)->prev;
    node->next->prev = node;
    node->prev->next = node;
    *pp = node;
    list_verify(list);
}

static void bite_free(struct _pool *pool, struct _memblk *free, struct _memblk *claim, int size)
{
    claim->size = size;
    claim->addr = free->addr;
    list_remove(&pool->free, free);
    if (free->size > (unsigned int)size) {
        free->addr += size;
        free->size -= size;
        list_insert_size(&pool->free, free);
    } else {
        free->addr = NULL;
    }
    list_insert_head(&pool->claim, claim);
}

static int collapse(struct _pool *pool, struct _memblk *free, struct _memblk *super)
{
    int ret = 0;

    if (free->addr + free->size == super->addr) {
        super->addr = free->addr;
        super->size += free->size;
        list_remove(&pool->free, free);
        ret = 1;
    } else if (super->addr + super->size == free->addr) {
        super->size += free->size;
        list_remove(&pool->free, free);
        ret = 1;
    }
    return ret;
}

int pool_init(int overhead)
{
    overhead -= overhead & (sizeof(struct _memblk) - 1);
    gBlk = AllocMem(overhead);
    memset(gBlk, 0, overhead);
    gBlk_z = overhead / sizeof(struct _memblk);
    sPoolSem = 0;
    return overhead;
}

int pool_new(struct _pool *pool, unsigned char *addr, int size, int block)
{
    struct _memblk *p, *next;
    int ret = 0;

    LOCK();
    p = pool->claim.head;
    if (p != NULL) {
        do {
            next = p->next;
            memblk_discard(p);
            p = next;
        } while (p != NULL && p != pool->claim.head);
    }
    pool->claim.head = NULL;
    p = pool->free.head;
    if (p != NULL) {
        for (next = p->next; next != NULL && next != pool->free.head; next = next->next) {
            p->addr = NULL;
            p = next;
        }
    } else {
        p = memblk_obtain();
    }
    if (p == NULL) {
        pool->free.head = NULL;
    } else {
        p->addr = addr;
        p->size = size;
        p->next = p;
        p->prev = p;
        pool->free.head = p;
        ret = 1;
        pool->blockbit = 1;
        while ((1 << pool->blockbit) < block)
            pool->blockbit++;
        if ((1 << pool->blockbit) > block) {
            printf(lbl_00131238);
            printf(lbl_00131240, 1 << pool->blockbit);
        }
    }
    UNLOCK();
    return ret;
}

int pool_alloc(struct _pool *pool, struct _memblk *claim, int sizeReq)
{
    int ret = 0;
    int nTotal = 0;
    int nBiggest = 0;
    int size;
    struct _memblk *p;

    if (claim->addr != NULL) {
        printf(lbl_00131280);
        printf(lbl_0013128C, claim->addr);
        return 0;
    }
    if (sizeReq == 0) {
        printf(lbl_001312C0);
        printf(lbl_001312CC);
        return 0;
    }
    LOCK();
    size = (sizeReq + (1 << pool->blockbit) - 1) & ~((1 << pool->blockbit) - 1);
    p = pool->free.head;
    if (p != NULL) {
        do {
            if (p->size >= (unsigned int)size) {
                bite_free(pool, p, claim, size);
                ret = size;
                break;
            }
            nBiggest = p->size;
            nTotal += nBiggest;
            p = p->next;
        } while (p != pool->free.head);
    }
    if (ret == 0) {
        printf(lbl_001312F0);
        printf(lbl_001312FC, size, nBiggest, nTotal);
    }
    UNLOCK();
    return ret;
}

int pool_alloc_at(struct _pool *pool, struct _memblk *claim, int sizeReq, unsigned char *addr)
{
    int ret = 0;
    int size, size2;
    int nTotal = 0;
    int nBiggest = 0;
    struct _memblk *p, *nb;

    if (claim->addr != NULL) {
        printf(lbl_00131330);
        printf(lbl_0013133C, claim->addr);
        return 0;
    }
    if (sizeReq == 0) {
        printf(lbl_00131370);
        printf(lbl_0013137C);
        return 0;
    }
    LOCK();
    size = (sizeReq + (1 << pool->blockbit) - 1) & ~((1 << pool->blockbit) - 1);
    p = pool->free.head;
    if (p != NULL) {
        do {
            if (p->addr <= addr && p->addr + p->size > addr + size) {
                claim->size = size;
                claim->addr = addr;
                list_insert_head(&pool->claim, claim);
                list_remove(&pool->free, p);
                if (p->size == (unsigned int)size) {
                    p->addr = NULL;
                } else if (p->addr == addr) {
                    p->addr += size;
                    p->size -= size;
                    list_insert_size(&pool->free, p);
                } else {
                    size2 = p->size - size;
                    p->size = addr - p->addr;
                    size2 -= p->size;
                    list_insert_size(&pool->free, p);
                    if (size2 != 0) {
                        nb = memblk_obtain();
                        if (nb == NULL)
                            break;
                        nb->addr = addr + size;
                        nb->size = size2;
                    }
                }
                ret = size;
                break;
            }
            nBiggest = p->size;
            nTotal += p->size;
            p = p->next;
        } while (p != pool->free.head);
    }
    if (ret == 0) {
        printf(lbl_001313A0);
        printf(lbl_001313AC, size, nBiggest, nTotal);
    }
    UNLOCK();
    return ret;
}

struct _memblk *pool_free(struct _pool *pool, struct _memblk *claim)
{
    struct _memblk *p, *q;
    struct _memblk *nb = NULL;
    int borders;

    if (claim->addr == NULL)
        return NULL;
    LOCK();
    p = pool->free.head != NULL ? pool->free.head->prev : NULL;
    borders = 2;
    if (p != NULL) {
        do {
            q = p;
            if (p != pool->free.head)
                p = p->prev;
            if (collapse(pool, q, claim)) {
                if (nb == NULL)
                    nb = q;
                else
                    q->addr = NULL;
                borders--;
            }
        } while (borders != 0 && q != p);
    }
    if (nb == NULL)
        nb = memblk_obtain();
    if (nb != NULL) {
        nb->addr = claim->addr;
        nb->size = claim->size;
        list_insert_size(&pool->free, nb);
        claim->addr = NULL;
        claim->size = 0;
        list_remove(&pool->claim, claim);
    } else {
        printf(lbl_00131430);
        printf(lbl_0013143C);
    }
    UNLOCK();
    return nb;
}

void pool_touch(struct _pool *pool, struct _memblk *claim)
{
    LOCK();
    list_remove(&pool->claim, claim);
    list_insert_head(&pool->claim, claim);
    UNLOCK();
}

int pool_garbage_collect(struct _pool *pool, int (*cb_move)(struct _memblk *, unsigned char *))
{
    int n = 0;
    int i;
    struct _memblk *p;
    unsigned char *addr;

    p = pool->claim.head;
    if (p != NULL) {
        do {
            gcSort[n++] = p;
            p = p->next;
        } while (p != pool->claim.head);
    }
    qsort(gcSort, n, sizeof(gcSort[0]), (int (*)(const void *, const void *))memblk_cmpaddr);
    addr = gcSort[0]->addr;
    p = pool->free.head;
    if (p != NULL) {
        do {
            if (addr > p->addr)
                addr = p->addr;
            p = p->next;
        } while (p != pool->free.head);
    }
    for (i = 0; i < n; i++) {
        if (gcSort[i]->addr > addr) {
            if (cb_move(gcSort[i], addr))
                return 0;
        }
        addr += gcSort[i]->size;
    }
    return 1;
}

int pool_available_largest(struct _pool *pool)
{
    int size = 0;

    LOCK();
    if (pool->free.head != NULL && pool->free.head->prev != NULL)
        size = pool->free.head->prev->size;
    UNLOCK();
    return size;
}
