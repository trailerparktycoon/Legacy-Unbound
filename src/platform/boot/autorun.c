/* Headless test drivers for the boot path (docs/autorun.md): a level warp
 * through the game's own debug wave select, a per-frame watch of player
 * 1's health and position, and an optional health lock. Run from
 * gdl_boot_frame on the game thread, between game frames.
 *
 * Addresses are the retail XBE's (the image sits at its XBE base). Names
 * in brackets are the PDB's; the rest were read from the code that uses
 * them (init_next_level, _next_world, set_wave). */
#include "boot.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define G32(va) (*(volatile int32_t *)(uintptr_t)(va))
#define GF(va) (*(volatile float *)(uintptr_t)(va))

enum {
    A_GAME_WAVE = 0xBD4D08,    /* [game_wave]: < 0 makes _next_world take SEL_WAVE */
    A_SKIP_WAVE = 0xBD4C10,    /* [skip_wave]: >= 3 asks every player to exit */
    A_SEL_WAVE = 0xBD4D44,     /* the debug menu's wave (set_wave) */
    A_TOWER_WAVE = 0x135644,   /* [TowerWave] */
    A_ACTIVE = 0xBD4D0C,       /* [active_players]: bit per player */
    A_WORLD = 0xBD4B8C,        /* world of the loaded wave (_LoadGauntWorldStart) */
    A_LEVEL = 0xBD4B24,        /* its level */
    A_WORLDDATAS = 0x11DB50,   /* [worlddatas]: 14 of 0x2C; name at +4, letter at +0xF */
    A_PLAYERS = 0xBB4F60,      /* [players]: 4 of 0x6140 */
    A_WORLD_BASE = 0xBAC2E4,   /* [WorldBase]: the level's worldobj array */
    F_FIND_WAVE = 0x49940,     /* [_FindWave](char *desc): "A1" -> wave */
};
#define WOBJ_SIZE 0x3C   /* worldobj: desc[16], flags +0x10, trigger +0x14, pos +0x1C, rad +0x30 */
#define WOBJ_NEXT 0x2C   /* int16: next sibling's index, < 0 for none (_FindWORLDOBJ) */
#define WOBJ_CHILD 0x2E  /* int16: first child's index, < 0 for none */
#define WOBJ_MAX 20000
#define PLAYER_SIZE 0x6140
#define P_POS 0x44       /* objgrp.worldmat[3] */
#define P_NODE 0x74     /* objgrp.node: struct mbnode *, matrix first */
#define P_ROOTPOS 0xD0  /* [rootpos] */
#define P_PREVPOS 0x9E0 /* [prevpos] */
#define P_STATE 0xE8     /* [state]: 1 while playing */
#define P_HEALTH 0x3658  /* [health] */
#define SKIP_ON 0x10000  /* set_wave's "go there" flag over the wave */

static int warp_wave = -1;
static enum { W_OFF, W_WAIT, W_GOING, W_DONE } warp_state;
static uint32_t warp_frames;
static int watch_every, god, wobj_dump;
static const char *teleport;
static uint32_t level_frames;
static int32_t level_wave = -2;
static float last_health, god_health;
static int32_t last_wave = -2;

static int32_t cur_wave(void)
{
    return (G32(A_WORLD) << 8) | (G32(A_LEVEL) & 0xFF);
}

static const char *wave_name(int32_t wave, char *buf, size_t size)
{
    int i;
    for (i = 0; i < 14; i++) {
        uint32_t w = A_WORLDDATAS + i * 0x2Cu;
        if (G32(w) == wave >> 8) {
            snprintf(buf, size, "%c%d (%.11s)", *(const char *)(uintptr_t)(w + 0xF),
                     (wave & 0xFF) + 1, (const char *)(uintptr_t)(w + 4));
            return buf;
        }
    }
    snprintf(buf, size, "%04X", (unsigned)wave);
    return buf;
}

static void autorun_init(void)
{
    const char *v = getenv("GDL_WARP");
    if (v && *v) {
        warp_wave = ((int (__cdecl *)(const char *))(uintptr_t)F_FIND_WAVE)(v);
        if (warp_wave < 0)
            gdl_boot_log("warp: no level %s (a world letter and level number, e.g. A1)", v);
        else
            warp_state = W_WAIT;
    }
    v = getenv("GDL_WATCH");
    watch_every = v ? atoi(v) : 0;
    v = getenv("GDL_GOD");
    god = v && *v && *v != '0';
    v = getenv("GDL_WOBJS");
    wobj_dump = v && *v && *v != '0';
    teleport = getenv("GDL_TELEPORT");
    if (teleport && !*teleport)
        teleport = NULL;
}

/* The array has no count the host knows of. The objects are a tree from
 * index 0 (child and sibling indices), which _FindWORLDOBJ searches depth
 * first; list them in that order (an A1 has about 2,580). Whatever follows
 * the last object in memory isn't one, so the array's end can't be read
 * from the names. */
static int16_t wobj_list[WOBJ_MAX];

static int wobj_walk(const uint8_t *base)
{
    static uint8_t seen[WOBJ_MAX / 8];
    int16_t stack[512];
    int n = 0, sp = 0, i = 0;
    if (!base)
        return 0;
    memset(seen, 0, sizeof seen);
    for (;;) {
        while (i >= 0 && i < WOBJ_MAX && !(seen[i >> 3] & (1 << (i & 7)))) {
            const uint8_t *o = base + i * WOBJ_SIZE;
            int16_t next = *(const int16_t *)(o + WOBJ_NEXT);
            seen[i >> 3] |= 1 << (i & 7);
            wobj_list[n++] = (int16_t)i;
            if (next >= 0 && sp < (int)(sizeof stack / sizeof stack[0]))
                stack[sp++] = next;
            i = *(const int16_t *)(o + WOBJ_CHILD);
        }
        if (!sp)
            return n;
        i = stack[--sp];
    }
}

/* The level's world objects: index, name, flags, trigger, position. */
static void dump_wobjs(void)
{
    const uint8_t *base = *(const uint8_t *const *)(uintptr_t)A_WORLD_BASE;
    int n = wobj_walk(base), k;
    gdl_boot_log("wobjs: %d", n);
    for (k = 0; k < n; k++) {
        int i = wobj_list[k];
        const uint8_t *o = base + i * WOBJ_SIZE;
        const float *pos = (const float *)(o + 0x1C);
        gdl_boot_log("wobj %d %.16s flags %08X trigger %d/%d pos %.2f %.2f %.2f rad %.2f", i, (const char *)o,
                     *(const uint32_t *)(o + 0x10), *(const int16_t *)(o + 0x14), o[0x16], pos[0], pos[1], pos[2],
                     *(const float *)(o + 0x30));
    }
}

/* GDL_TELEPORT=x,y,z or a world object's name: player 1 there (an object
 * is stood on: its position plus GDL_TELEPORT_Y, default 0.5). */
static void do_teleport(void)
{
    float *pos = (float *)((uint8_t *)(uintptr_t)A_PLAYERS + P_POS);
    float to[3];
    uint8_t *node;
    const char *dy = getenv("GDL_TELEPORT_Y");
    if (sscanf(teleport, "%f,%f,%f", &to[0], &to[1], &to[2]) != 3) {
        const uint8_t *base = *(const uint8_t *const *)(uintptr_t)A_WORLD_BASE;
        int n = wobj_walk(base), k;
        for (k = 0; k < n; k++)
            if (strncmp((const char *)(base + wobj_list[k] * WOBJ_SIZE), teleport, 16) == 0)
                break;
        if (k == n) {
            gdl_boot_log("teleport: no world object %s", teleport);
            return;
        }
        memcpy(to, base + wobj_list[k] * WOBJ_SIZE + 0x1C, sizeof to);
        to[1] += dy ? (float)atof(dy) : 0.5f;
    }
    gdl_boot_log("teleport: %.2f %.2f %.2f to %.2f %.2f %.2f", pos[0], pos[1], pos[2], to[0], to[1], to[2]);
    /* Each copy the game keeps. The model node's matrix is the one the
     * world matrix is rebuilt from each frame; its parent is the world
     * root, so its translation is in world space. */
    node = *(uint8_t **)((uint8_t *)(uintptr_t)A_PLAYERS + P_NODE);
    if (node)
        memcpy(node + 0x30, to, sizeof to);
    memcpy(pos, to, sizeof to);
    memcpy((uint8_t *)(uintptr_t)A_PLAYERS + P_ROOTPOS, to, sizeof to);
    memcpy((uint8_t *)(uintptr_t)A_PLAYERS + P_PREVPOS, to, sizeof to);
}

static void warp(uint32_t frame)
{
    char a[48], b[48];
    uint8_t *p0 = (uint8_t *)(uintptr_t)A_PLAYERS;
    switch (warp_state) {
    case W_WAIT:
        /* In the Tower, playing, for a second: then ask for the level the
         * way the debug menu's wave select does. */
        if (cur_wave() == G32(A_TOWER_WAVE) && (G32(A_ACTIVE) & 1) && *(int32_t *)(p0 + P_STATE) == 1)
            warp_frames++;
        else
            warp_frames = 0;
        if (warp_frames < 30)
            break;
        G32(A_SEL_WAVE) = warp_wave;
        G32(A_GAME_WAVE) = -1;
        G32(A_SKIP_WAVE) = SKIP_ON + warp_wave;
        warp_state = W_GOING;
        gdl_boot_log("warp: frame %u, Tower to %s", frame, wave_name(warp_wave, a, sizeof a));
        break;
    case W_GOING:
        if (cur_wave() != warp_wave || *(int32_t *)(p0 + P_STATE) != 1)
            break;
        /* There: game_wave back to the level, as a normal entry leaves it. */
        G32(A_GAME_WAVE) = warp_wave;
        warp_state = W_DONE;
        gdl_boot_log("warp: frame %u, in %s (from %s)", frame, wave_name(warp_wave, a, sizeof a),
                     wave_name(G32(A_TOWER_WAVE), b, sizeof b));
        break;
    default:
        break;
    }
}

static void watch(uint32_t frame)
{
    char a[48];
    uint8_t *p0 = (uint8_t *)(uintptr_t)A_PLAYERS;
    float *pos = (float *)(p0 + P_POS);
    float health = *(float *)(p0 + P_HEALTH);
    int32_t wave = cur_wave();
    if (wave != last_wave) {
        gdl_boot_log("watch: frame %u, wave %s", frame, wave_name(wave, a, sizeof a));
        last_wave = wave;
        god_health = 0;
    }
    if (health < last_health || (watch_every > 0 && frame % (uint32_t)watch_every == 0))
        gdl_boot_log("watch: frame %u, health %.1f (%+.1f), pos %.2f %.2f %.2f, state %d", frame, health,
                     health - last_health, pos[0], pos[1], pos[2], *(int32_t *)(p0 + P_STATE));
    if (god && *(int32_t *)(p0 + P_STATE) == 1) {
        if (health > god_health)
            god_health = health;
        else if (health < god_health)
            *(float *)(p0 + P_HEALTH) = health = god_health;
    }
    last_health = health;
}

void gdl_autorun_frame(uint32_t frame)
{
    static int ready;
    if (!ready) {
        autorun_init();
        ready = 1;
    }
    if (warp_state != W_OFF)
        warp(frame);
    /* A level (not the Tower) that player 1 plays in: the dump, then the
     * teleport a second later. */
    if (cur_wave() != level_wave) {
        level_wave = cur_wave();
        level_frames = 0;
    }
    if (level_wave != G32(A_TOWER_WAVE) && *(int32_t *)((uint8_t *)(uintptr_t)A_PLAYERS + P_STATE) == 1) {
        if (++level_frames == 1 && wobj_dump)
            dump_wobjs();
        if (level_frames == 30 && teleport)
            do_teleport();
    }
    if (watch_every || god)
        watch(frame);
}
