/* A cheap hash of the game's state, for cross-build determinism checks
 * (docs/statehash.md): the same pad script on pc64 and the Switch should
 * give the same hashes frame for frame, and the first line that differs
 * says which part of the state went first.
 *
 *   GDL_STATEHASH=<file>        on: a line every GDL_STATEHASH_EVERY frames
 *   GDL_STATEHASH_EVERY=N       frames between lines (30, about a second)
 *   GDL_STATEHASH_DUMP=A[:B]    also writes every hashed field's value, one
 *                               per line, at the sampled frames A..B, to
 *                               <file>.dump (diff two of them to find the
 *                               field)
 *
 * Only plain values are hashed (ints, shorts, floats by their bits), never
 * pointers or padding, so a 64-bit build with other addresses gives the
 * same hash as long as the game logic computed the same numbers. Runs on
 * the game thread from entry.c's frame hook, between game frames. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "shared/enemy.h"
#include "shared/item.h"
#include "shared/player.h"
#include "mb/mb_particle.h"

extern PSYSINFO lbl_0012D078; /* mb_particle.cpp's psi: the particle systems */
#define psi_state lbl_0012D078
extern unsigned int sRandomSeed; /* the game's rand (mb/pb_utils.2.c) */
extern int NumEnemies;

void gdl_statehash_frame(uint64_t frame);
uint64_t gdl_statehash_now(void);
void gdl_statehash_write_dump(const char *path, uint64_t frame);

static FILE *out, *dump;
static unsigned every = 30;
static uint64_t dump_from = UINT64_MAX, dump_to;
static int started;
static int with_psys; /* GDL_STATEHASH_PSYS (hash_psys) */

typedef struct {
    uint64_t h;
    int dumping;
    const char *group;
    int index;
} Hash;

static void mix(Hash *s, const void *p, size_t n)
{
    const unsigned char *b = (const unsigned char *)p;
    while (n--) {
        s->h ^= *b++;
        s->h *= 0x100000001B3ull; /* FNV-1a, 64-bit */
    }
}

static void start(Hash *s, const char *group, int index, int dumping)
{
    s->h = 0xCBF29CE484222325ull;
    s->group = group;
    s->index = index;
    s->dumping = dumping;
}

static void note(Hash *s, const char *name, int i, uint32_t bits, double v)
{
    const char *arrow;

    if (!s->dumping || !dump)
        return;
    if ((arrow = strstr(name, "->")) != NULL)
        name = arrow + 2; /* "p->health" as "health" */
    if (i >= 0)
        fprintf(dump, "%s%d.%s[%d] %08X %.9g\n", s->group, s->index, name, i, bits, v);
    else
        fprintf(dump, "%s%d.%s %08X %.9g\n", s->group, s->index, name, bits, v);
}

static void hf(Hash *s, const char *name, int i, float f)
{
    uint32_t u;
    memcpy(&u, &f, 4);
    mix(s, &u, 4);
    note(s, name, i, u, f);
}

static void hi(Hash *s, const char *name, int i, int32_t v)
{
    mix(s, &v, 4);
    note(s, name, i, (uint32_t)v, v);
}

#define F(s, x) hf(s, #x, -1, (x))
#define I(s, x) hi(s, #x, -1, (int32_t)(x))
#define FA(s, x, n) do { for (int k_ = 0; k_ < (n); k_++) hf(s, #x, k_, (x)[k_]); } while (0)

static void objgrp(Hash *s, const struct OBJGRP *g, const char *p)
{
    char name[48];
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++) {
            snprintf(name, sizeof(name), "%s.worldmat%d", p, r);
            hf(s, name, c, g->worldmat[r][c]);
        }
}

static void animinfo(Hash *s, const struct animinfo *a)
{
    I(s, a->animseq);
    I(s, a->numframes);
    I(s, a->flags);
    F(s, a->transfrac);
    F(s, a->frame);
    I(s, a->active);
    F(s, a->starttime);
    F(s, a->atime);
    I(s, a->stage);
}

static uint64_t hash_player(const struct player *p, int i, int dumping)
{
    Hash s;
    start(&s, "p", i, dumping);
    I(&s, p->type);
    I(&s, p->state);
    I(&s, p->pstate);
    I(&s, p->pmotion);
    I(&s, p->action);
    I(&s, p->daction);
    objgrp(&s, &p->objgrp, "objgrp");
    animinfo(&s, &p->atree.animinfo);
    FA(&s, p->pyr, 3);
    FA(&s, p->rootpos, 3);
    F(&s, p->atts.fight);
    F(&s, p->atts.armor);
    F(&s, p->atts.magic);
    F(&s, p->atts.speed);
    I(&s, p->npowerups);
    F(&s, p->power);
    F(&s, p->powcur);
    FA(&s, p->pushed, 3);
    FA(&s, p->knockback, 3);
    FA(&s, p->prevpos, 3);
    F(&s, p->faceang);
    F(&s, p->stuntime);
    F(&s, p->movetime);
    F(&s, p->floory);
    F(&s, p->damage);
    I(&s, p->attack_type);
    I(&s, p->attack_count);
    I(&s, p->attack_flag);
    F(&s, p->total_damage);
    F(&s, p->prev_frame);
    F(&s, p->health);
    I(&s, p->keys);
    I(&s, p->numpotions);
    I(&s, p->exp);
    I(&s, p->gold);
    I(&s, p->mstate);
    return s.h;
}

static uint64_t hash_enemy(const struct enemy *e, int i, int dumping)
{
    Hash s;
    start(&s, "e", i, dumping);
    I(&s, e->type);
    I(&s, e->state);
    I(&s, e->action);
    I(&s, e->daction);
    objgrp(&s, &e->objgrp, "objgrp");
    animinfo(&s, &e->atree.animinfo);
    F(&s, e->health);
    I(&s, e->attack_timer);
    I(&s, e->stun_timer);
    FA(&s, e->trans, 3);
    FA(&s, e->pyr, 3);
    F(&s, e->ang);
    FA(&s, e->pushed, 3);
    F(&s, e->close_dist);
    F(&s, e->damage);
    FA(&s, e->dest, 3);
    F(&s, e->xspd);
    F(&s, e->zspd);
    I(&s, e->algorithm);
    I(&s, e->mode1);
    I(&s, e->mode2);
    I(&s, e->counter1);
    I(&s, e->counter2);
    I(&s, e->ai_flags);
    F(&s, e->prev_frame);
    return s.h;
}

/* The words of item.data that hold a pointer on the Xbox (shared/item.h):
 * on 64-bit builds those slots are holes the game may leave stale or fill
 * with an address, so they are left out, by the item's type. */
static unsigned ptr_words(int type)
{
    switch (type) {
    case 2: return 1u << 2 | 1u << 3;           /* container: attatch, contents */
    case 5: return 1u << 0 | 1u << 2;           /* trigger: target, next */
    case 11: return 1u << 2 | 1u << 4;          /* trans: dest (a 64-bit build keeps it at 0x10) */
    case 12: return 1u << 0 | 1u << 4;          /* rot: target (a 64-bit build keeps it at 0x10) */
    case 13: return 1u << 2;                    /* sound: parent */
    case 1: return 1u << 3;                     /* powerup: container */
    default: return 0;
    }
}

static uint64_t hash_item(const struct item *it, int i, int dumping)
{
    Hash s;
    int type = it->info ? it->info->type : -1;
    start(&s, "i", i, dumping);
    objgrp(&s, &it->objgrp, "objgrp");
    F(&s, it->atree.animinfo.frame);
    I(&s, it->active);
    I(&s, it->activetime);
    I(&s, it->action);
    I(&s, it->health);
    I(&s, type);
    for (int k = 0; k < 5; k++)
        if (type == 13 && k == 3) /* musicarea, not active: the mixer's track (netstate.c) */
            hi(&s, "data", k, it->data.sound.musicarea);
        else if (!(ptr_words(type) & (1u << k)))
            hi(&s, "data", k, it->data.raw[k]);
    return s.h;
}

static void setup(void)
{
    const char *path = getenv("GDL_STATEHASH");
    const char *e = getenv("GDL_STATEHASH_EVERY");
    const char *d = getenv("GDL_STATEHASH_DUMP");

    started = 1;
    if (!path || !*path)
        return;
    out = fopen(path, "w");
    if (!out) {
        printf("gdl: statehash: can't write %s\n", path);
        return;
    }
    if (e && atoi(e) > 0)
        every = (unsigned)atoi(e);
    e = getenv("GDL_STATEHASH_PSYS");
    with_psys = e && atoi(e) > 0;
    if (d && *d) {
        char dpath[1024];
        char *colon;
        dump_from = strtoull(d, &colon, 0);
        dump_to = *colon == ':' ? strtoull(colon + 1, NULL, 0) : dump_from;
        snprintf(dpath, sizeof(dpath), "%s.dump", path);
        dump = fopen(dpath, "w");
    }
    fprintf(out, "# gdl statehash v1, every %u frames, %d-bit\n", every, (int)(sizeof(void *) * 8));
    printf("gdl: statehash: every %u frames to %s%s\n", every, path, dump ? " (with a dump)" : "");
    fflush(stdout);
}

/* GDL_STATEHASH_PSYS=1: the particle systems' state as a `psN=` field
 * after the rest (N live systems). The draw walk runs them, not the game
 * logic, so the `all=` hash and netplay's desync check leave them out; a
 * rollback that left them behind (replays that skip their walk) shows as
 * torches and sparks that flicker, and this field catches it against a
 * run without rollback (ci.py, rollback check 1). Plain values only. */
static uint64_t hash_psys(int *count)
{
    uint64_t h = 0xCBF29CE484222325ull;
    int n = 0;

    h = (h ^ psi_state.current_time) * 0x100000001B3ull;
    for (const PSYS *p = psi_state.active.list; p && n < 4096; p = p->next, n++) {
        uint32_t v[8];
        memcpy(&v[0], &p->p_save_cnt, 4);
        v[1] = (uint32_t)p->id;
        v[2] = p->e_phase;
        v[3] = p->e_age;
        v[4] = p->e_last_time;
        v[5] = (uint32_t)(uint16_t)p->p_nactive;
        v[6] = (uint32_t)p->p_oldest_age << 16 | p->p_newest_age;
        v[7] = (uint32_t)(uint16_t)p->e_isvis;
        for (int i = 0; i < 8; i++)
            h = (h ^ v[i]) * 0x100000001B3ull;
    }
    *count = n;
    return h;
}

/* The whole state's hash, with its parts, as one statehash line has them. */
typedef struct {
    uint64_t all, hp[4], he, hit;
    int ne, ni;
} Parts;

static void compute(Parts *r, int dumping)
{
    uint64_t all;

    r->he = r->hit = 0xCBF29CE484222325ull;
    for (int i = 0; i < 4; i++)
        r->hp[i] = hash_player(&players[i], i, dumping);
    r->ne = NumEnemies;
    if (r->ne < 0 || r->ne > 25)
        r->ne = 25; /* enemies[] has 25 slots (common/enemies.c) */
    for (int i = 0; i < r->ne; i++) {
        uint64_t h = hash_enemy(&enemies[i], i, dumping);
        r->he = (r->he ^ h) * 0x100000001B3ull;
    }
    r->ni = Items ? NumItems : 0;
    if (r->ni < 0 || r->ni > 4096)
        r->ni = 0;
    for (int i = 0; i < r->ni; i++) {
        uint64_t h = hash_item(&Items[i], i, dumping);
        r->hit = (r->hit ^ h) * 0x100000001B3ull;
    }
    all = sRandomSeed;
    for (int i = 0; i < 4; i++)
        all = (all ^ r->hp[i]) * 0x100000001B3ull;
    r->all = ((all ^ r->he) * 0x100000001B3ull ^ r->hit) * 0x100000001B3ull;
}

/* The `all=` value of a statehash line for the state now, for netplay's
 * desync check (src/platform/xdk/xapi/net.c), which swaps it between
 * consoles every 30 frames. */
uint64_t gdl_statehash_now(void)
{
    Parts r;

    compute(&r, 0);
    return r.all;
}

/* GDL_NET_SPOIL=<frame> (tests, rollback.c): this console's game made to
 * differ from the others' on purpose, as a desync would, so a resync can
 * be seen to put it right: player 1's armour a little higher. */
void gdl_statehash_spoil(void)
{
    players[0].atts.armor += 0.25f;
}

/* GDL_CANON_SPOIL (tests, canon.c): a change that lasts, where the armour
 * above can be put back by the game the next frame: gold and health too. */
void gdl_statehash_spoil_lasting(void)
{
    players[0].atts.armor += 0.25f;
    players[0].gold += 7;
    players[0].health -= 3.0f;
}

/* Each player's state, for netstate.c's bench report. */
int gdl_statehash_player_states(int out[4])
{
    for (int i = 0; i < 4; i++)
        out[i] = players[i].state;
    return 4;
}

/* Every hashed field's value now, as a GDL_STATEHASH_DUMP frame, to
 * `path`: netplay writes one on each console after a desync, so the two
 * files diff to the field that differs. */
void gdl_statehash_write_dump(const char *path, uint64_t frame)
{
    FILE *was = dump;
    Parts r;

    dump = fopen(path, "w");
    if (!dump) {
        dump = was;
        return;
    }
    fprintf(dump, "frame %llu seed %08X\n", (unsigned long long)frame, sRandomSeed);
    compute(&r, 1);
    fprintf(dump, "all %016llX\n", (unsigned long long)r.all);
    fclose(dump);
    dump = was;
}

void gdl_statehash_frame(uint64_t frame)
{
    Parts r;
    int dumping;

    if (!started)
        setup();
    if (!out || frame % every)
        return;
    dumping = dump && frame >= dump_from && frame <= dump_to;
    if (dumping)
        fprintf(dump, "frame %llu seed %08X\n", (unsigned long long)frame, sRandomSeed);
    compute(&r, dumping);
    fprintf(out, "%llu all=%016llX seed=%08X p=%08X,%08X,%08X,%08X e%d=%08X i%d=%08X",
            (unsigned long long)frame, (unsigned long long)r.all, sRandomSeed,
            (unsigned)r.hp[0], (unsigned)r.hp[1], (unsigned)r.hp[2], (unsigned)r.hp[3],
            r.ne, (unsigned)r.he, r.ni, (unsigned)r.hit);
    if (with_psys) {
        int n = 0;
        uint64_t h = hash_psys(&n);
        fprintf(out, " ps%d=%08X", n, (unsigned)h);
    }
    fputc('\n', out);
    fflush(out);
    if (dumping)
        fflush(dump);
}

/* Rollback (netstate.c): items' sound handles. A sound item (type 13)
 * keeps the mixer's track mask, or minus the queued sound's id, in its
 * data's `active` (DoItemSound, sounds_8.c); the tracks follow the mixer,
 * not the game, so a restore leaves these as they are. Fills up to max of
 * each and returns the count. */
int gdl_netstate_item_sounds(short **field, int *sound, int max)
{
    int n = 0;

    for (int i = 0; Items && i < NumItems && n < max; i++)
        if (Items[i].info && Items[i].info->type == 13) {
            field[n] = &Items[i].data.sound.active;
            sound[n] = Items[i].data.sound.sound;
            n++;
        }
    return n;
}

/* GDL_DEBUG_ITEM=i (a debugging aid): each frame end, item i's sound
 * parent chain: each node's address, type and position. */
#include "shared/mb_node.h"
void gdl_debug_item_chain(unsigned long long frame)
{
    static int which = -2;
    if (which == -2) {
        const char *e = getenv("GDL_DEBUG_ITEM");
        which = e ? atoi(e) : -1;
    }
    if (which < 0 || !Items || which >= NumItems || !Items[which].info || Items[which].info->type != 13)
        return;
    {
        extern int *lbl_00B89168;
        extern int MEM_BYTES, lbl_00B891A0;
        extern unsigned int himem_alloced;
        printf("gdl: item %d at %llu (pool %p, used %X, MEM_BYTES %X, hi %X):", which, frame, (void *)lbl_00B89168,
               (unsigned)lbl_00B891A0, (unsigned)MEM_BYTES, himem_alloced);
    }
    for (struct mbnode *n = Items[which].data.sound.parent; n; n = n->parent)
        printf(" %p t%d (%.3f %.3f %.3f)", (void *)n, n->type, n->mat[3][0], n->mat[3][1], n->mat[0][0]);
    printf("\n");
}
