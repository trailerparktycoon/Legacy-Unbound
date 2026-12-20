/* GDL_BOT: a simple player bot for recorded runs (trailers, soak tests).
 *
 * GDL_BOT=<ports> (e.g. 0123) hands those pad ports to the bot from frame
 * GDL_BOT_FROM (default 0) on, once that port's player is in the game; until
 * then the pad script or the controller drives them as usual. Each frame the
 * bot reads the players, enemies, the boss and the items and gives the port
 * a pad state (docs/bot.md):
 *
 * - a target: a boss when one is up, else the nearest enemy, generator or
 *   breakable near the group, kept unless another is much nearer;
 * - it turns to face the target and attacks only once it faces it and is in
 *   range, with the stick let go, so the game's own auto-aim (on by default)
 *   aims the swing or the shot; it never swings at empty space;
 * - against a boss, close-range classes close in and ranged ones keep their
 *   distance, all circling it slowly; a player that can get no closer (a
 *   boss in a pit or on a dais) fights from where it stands;
 * - Death first: the bot Death is on casts magic (Y) at once, since only magic
 *   kills it; magic also at a crowd and at a boss;
 * - its super, the turbo attack (A and B together), at a crowd;
 * - it keeps the four together, picks up items on the way and turns away
 *   from walls it walks into.
 *
 * The bot only reads game state, so a run is as deterministic as with a pad
 * script. Record it with GDL_PAD_RECORD and the recording replays the same
 * run without the bot (docs/xapi.md). Not for netplay: the bot drives local
 * ports only. GDL_BOT_LOG=N logs each bot player's view every N frames.
 *
 * Three settings apart from the bot change the game, so a recording replays
 * only with them set the same way (they work without GDL_BOT):
 * GDL_HEALTH_FLOOR=N puts a player's health back up to N at the end of a
 * frame (enemies hit, nobody dies on camera), and GDL_UNLIMITED_MAGIC=1 turns
 * on the game's own unlimited-potions option, and GDL_POWER_FLOOR=N keeps the
 * turbo power bar at N or more. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "shared/gamedefs.h"
#include "shared/player.h"
#include "shared/enemy.h"
#include "shared/item.h"
#include "game/newcam.h"
#include "game/critter.h"

extern int lbl_00BED088; /* BossType (game/gamemain.h): the level's boss type, 0 for none */
#define bot_boss_type lbl_00BED088

/* pad.c's hook, as include/gdl_platform.h declares it (that header isn't on
 * this library's include path). */
typedef int (*GdlPadBotFn)(int port, unsigned long long frame, uint16_t *buttons, uint8_t analog[8],
                           int16_t *lx, int16_t *ly, int16_t *rx, int16_t *ry);
extern GdlPadBotFn gdl_pad_bot_hook;

#define NP 4
#define PI 3.14159265f
#define DEATH 0x1e   /* the enemy type only magic kills */
#define BOSS_ID 5000 /* target ids: enemy slot, 1000 + item, BOSS_ID + critter */

/* Distances are world units: a player is about 1.6 tall (measured in A1 by
 * GDL_BOT_LOG), so these are short. Each can be tuned with GDL_BOT_<NAME>. */
static float r_attack = 2.2f;   /* close range: swing at a target this close */
static float r_shoot = 8.0f;    /* ranged classes shoot from this far */
static float r_engage = 14.0f;  /* go for targets this close to the group */
static float r_leash = 6.0f;    /* stay this close to the group's centre */
static float r_crowd = 5.0f;    /* enemies within this count as a crowd */
static float r_boss_near = 5.0f;  /* close-range classes stand this far from a boss */
static float r_boss_far = 10.0f;  /* ranged classes */
static float aim_tol = 0.35f;   /* radians off the target that still counts as facing it */
static int crowd_n = 3;         /* cast magic at a crowd this big */
static int magic_cool = 150;    /* frames between casts */

typedef struct Bot {
    int on;
    unsigned long long frame;    /* the frame the state below is for */
    uint16_t buttons;
    uint8_t analog[8];
    int16_t lx, ly;
    float theta;                 /* world angle = stick angle + theta */
    int theta_known;
    float hist[16][2];           /* positions, a ring by frame */
    float cmd[16];               /* commanded world angle, NAN for none */
    int detour;                  /* frames of detour left */
    float detour_ang;
    int detour_side;
    int stuck_runs;
    int last_magic;
    int swing;                   /* frames into the A tap cycle */
    int tgt;                     /* target id, -1 for none */
    float heading;               /* the smoothed world angle walked */
    int heading_set;
    int last_super;              /* frame of its last super */
    int super_left;              /* frames of A+B still to hold */
    int boss_block;              /* frames left of fighting a boss from where it stands */
} Bot;

static Bot bots[NP];
static int bot_from;
static int log_every;
static float group_heading;
static int group_heading_set;
static unsigned long long group_frame = ~0ull;
static float gx, gz;            /* the group's centre this frame */
static int ngroup;
static int boss_idx = -1;       /* the boss critter this frame, or -1 */
/* Death near the heroes: the port that casts at it this frame, or -1. Death
 * drains whoever it touches and only magic kills it, so it comes first. */
static float r_death_alert = 6.0f;
static int death_caster = -1;
static int death_near_now;      /* Death within r_death_alert of a player */
static float death_hp_now;      /* the weakest such Death's health, or -1 */
static int last_death_cast = -100000;
static int death_cast_gap = 12; /* frames between casts at Death, the group's */
static float r_death_cast = 3.0f; /* cast when Death is this close to the bot */
/* Buttons by Xbox pad position (analog index: A 0, B 1, X 2, Y 3): the game's
 * magic is Y (B alone blocks), and its turbo attack, the super, is A and B
 * together. */
static int magic_btn = 3;
static float low_hp_at = 250;   /* below this health a bot goes for food first */
static int potions_keep = 3;    /* potions kept back for Death */
static int death_bot_gap = 45;  /* frames between one bot's casts at Death */
/* Supers: the turbo attack (A and B together) when a crowd is close and the
 * power bar has 40 or more; each bot at most every super_cool frames. */
static int super_crowd = 3;
static float r_super = 8.0f;
static int super_cool = 90;
static int supers_now;

/* GDL_BOT_STATS=<file>: a CSV row a frame for picking the best windows of a
 * run (work/score.py in the trailer kit). See docs/bot.md for the columns. */
static FILE *stats;
static float last_health[25];
static int last_alive[25];
static float last_boss_health = -1;
static int stuck_now, swing_now, magic_now, wild_now, boss_hit_now, death_magic_now, misaim_now;
static int fight_now[4]; /* per port: frames attacking (or casting) with something to hit */

static float envf(const char *name, float def)
{
    const char *e = getenv(name);
    return e && *e ? (float)atof(e) : def;
}

static void pos_of(const struct OBJGRP *g, float *x, float *z)
{
    *x = g->worldmat[3][0];
    *z = g->worldmat[3][2];
}

static float wrap(float a)
{
    while (a > PI)
        a -= 2 * PI;
    while (a < -PI)
        a += 2 * PI;
    return a;
}

/* The stick's frame from the game camera: up walks away from it. Returns
 * theta with world angle = stick angle + theta, or NAN without a camera. */
static float camera_theta(void)
{
    float fx, fz, l;
    if (!StdCam)
        return NAN;
    fx = StdCam->attn[0] - StdCam->pos[0];
    fz = StdCam->attn[2] - StdCam->pos[2];
    l = hypotf(fx, fz);
    if (l < 1e-3f)
        return NAN;
    return wrap(atan2f(fz, fx) - PI / 2);
}

static int player_in(int i)
{
    return players[i].state == 1 && players[i].health > 0;
}

/* The boss: an active critter whose description is a boss's (etype 4). */
static int find_boss(void)
{
    int i, best = -1;
    float hp = 0;

    if (!bot_boss_type)
        return -1;
    for (i = 0; i < 16; i++) {
        const struct crit_inst *c = &CritterInsts[i];
        if (!c->state || c->health <= 0 || !c->type || !c->type->desc || c->type->desc->etype != 4)
            continue;
        if (c->health > hp) {
            hp = c->health;
            best = i;
        }
    }
    return best;
}

static int can_cast(const struct player *pp);
static void death_alert(unsigned long long frame);

static void update_group(unsigned long long frame)
{
    float sx = 0, sz = 0;
    int i;

    if (group_frame == frame)
        return;
    group_frame = frame;
    ngroup = 0;
    for (i = 0; i < NP; i++) {
        float x, z;
        if (!player_in(i))
            continue;
        pos_of(&players[i].objgrp, &x, &z);
        sx += x;
        sz += z;
        ngroup++;
    }
    if (ngroup) {
        gx = sx / ngroup;
        gz = sz / ngroup;
    }
    boss_idx = find_boss();
    death_alert(frame);
    if (stats) {
        float dmg = 0, spread = 0, bdmg = 0;
        int kills = 0, near = 0, names = 0, hurt = 0, potions = 0, j;
        float min_hp = 1e9f;
        for (j = 0; j < 25; j++) {
            const struct enemy *e = &enemies[j];
            int alive = e->state != 0 && e->health > 0;
            float x, z;
            /* hits and kills: health falling on a slot that stays in use */
            if (last_alive[j] && e->state != 0 && e->health < last_health[j]) {
                dmg += last_health[j] - (e->health > 0 ? e->health : 0);
                if (e->health <= 0)
                    kills++;
            }
            last_alive[j] = alive;
            last_health[j] = alive ? e->health : 0;
            if (alive && e->visible) {
                pos_of(&e->objgrp, &x, &z);
                if (hypotf(x - gx, z - gz) < r_engage)
                    near++;
            }
        }
        if (boss_idx >= 0) {
            float h = CritterInsts[boss_idx].health;
            if (last_boss_health >= 0 && h < last_boss_health)
                bdmg = last_boss_health - h;
            last_boss_health = h;
        } else {
            last_boss_health = -1;
        }
        for (j = 0; j < NP; j++) {
            float x, z, d;
            if (!player_in(j))
                continue;
            pos_of(&players[j].objgrp, &x, &z);
            d = hypotf(x - gx, z - gz);
            if (d > spread)
                spread = d;
            /* the game writes the players' names over them while it runs */
            if (players[j].timer.name > 0)
                names++;
            if (players[j].health < min_hp)
                min_hp = players[j].health;
            potions += players[j].numpotions;
            if (players[j].timer.pain > 0)
                hurt++;
        }
        /* the counters are last frame's, gathered by bot_pad */
        fprintf(stats, "%llu,%d,%.2f,%d,%d,%.2f,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.2f,%d,%d,%d,%d,%d,%.1f,%d,%.0f,%d,%.2f,%.2f\n", frame, ngroup, dmg,
                kills, near, spread, stuck_now, swing_now, magic_now, names, wild_now, misaim_now, fight_now[0], fight_now[1], fight_now[2], fight_now[3], bdmg, boss_hit_now,
                death_magic_now, hurt, boss_idx >= 0, death_near_now, death_hp_now, supers_now, min_hp < 1e9f ? min_hp : 0.0f,
                potions, gx, gz);
        memset(fight_now, 0, sizeof fight_now);
        stuck_now = swing_now = magic_now = wild_now = misaim_now = boss_hit_now = death_magic_now = supers_now = 0;
        if (frame % 60 == 0)
            fflush(stats);
    }
}

static int enemy_alive(const struct enemy *e)
{
    return e->state != 0 && e->health > 0 && e->visible;
}

/* The nearest thing worth hitting, or picking up, near the group. kind:
 * 0 enemy, 1 generator, 2 breakable, 3 pickup, 6 a Death statue (when the
 * player can cast: a hit wakes Death). The current target (*id)
 * is kept unless another is much nearer, so the player doesn't dither. */
static int magic_ok; /* this bot can cast (set before pick_target) */
static int low_hp;   /* this bot's health is low: food first (set before pick_target) */

static int pick_target_r(int *id, float px, float pz, float *tx, float *tz, int *kind, float reach)
{
    float best = 1e30f;
    int found = 0, i, cur = *id;

    for (i = 0; i < 25; i++) {
        const struct enemy *e = &enemies[i];
        float x, z, d;
        if (!enemy_alive(e))
            continue;
        pos_of(&e->objgrp, &x, &z);
        if (hypotf(x - gx, z - gz) > reach)
            continue;
        d = hypotf(x - px, z - pz);
        if (cur == i)
            d *= 0.55f;
        if (d < best) {
            best = d;
            *tx = x;
            *tz = z;
            *kind = 0;
            *id = i;
            found = 1;
        }
    }
    if (Items) {
        for (i = 0; i < NumItems; i++) {
            const struct item *it = &Items[i];
            int type, k;
            float x, z, d;
            if (!it->info || !it->active)
                continue;
            type = it->info->type;
            if (type == 3 && it->health > 0)
                k = 1;
            else if (type == 2 && it->health > 0)
                k = 2;
            else if (type == 1)
                k = 3;
            else if (type == 4 && it->data.enemy.etype == DEATH && magic_ok)
                k = 6; /* a Death statue: a hit wakes Death, then magic kills it */
            else
                continue;
            pos_of(&it->objgrp, &x, &z);
            if (hypotf(x - gx, z - gz) > reach * (k == 1 || k == 6 ? 1.0f : 0.5f))
                continue;
            d = hypotf(x - px, z - pz);
            /* enemies first, then generators; breakables and pickups when
             * they are much nearer than any enemy; Death statues first */
            d *= k == 6 ? 0.5f : k == 1 ? 1.3f : k == 3 && low_hp ? 0.4f : 2.5f;
            if (cur == 1000 + i)
                d *= 0.55f;
            if (d < best) {
                best = d;
                *tx = x;
                *tz = z;
                *kind = k;
                *id = 1000 + i;
                found = 1;
            }
        }
    }
    if (!found)
        *id = -1;
    return found;
}

static int pick_target(int *id, float px, float pz, float *tx, float *tz, int *kind)
{
    /* near the group first; with nothing there, look further (explore) */
    if (pick_target_r(id, px, pz, tx, tz, kind, r_engage))
        return 1;
    if (pick_target_r(id, px, pz, tx, tz, kind, r_engage * 3)) {
        if (*kind > 1) {
            *id = -1;
            return 0;
        }
        return 2;
    }
    return 0;
}

static int crowd_at_r(float px, float pz, float r)
{
    int n = 0, i;
    for (i = 0; i < 25; i++) {
        float x, z;
        if (!enemy_alive(&enemies[i]))
            continue;
        pos_of(&enemies[i].objgrp, &x, &z);
        if (hypotf(x - px, z - pz) < r)
            n++;
    }
    return n;
}

static int crowd_at(float px, float pz)
{
    int n = 0, i;
    for (i = 0; i < 25; i++) {
        float x, z;
        if (!enemy_alive(&enemies[i]))
            continue;
        pos_of(&enemies[i].objgrp, &x, &z);
        if (hypotf(x - px, z - pz) < r_crowd)
            n++;
    }
    return n;
}

/* Death near this player (within reach), or -1. */
static int death_near(float px, float pz, float reach, float *tx, float *tz)
{
    int i;
    for (i = 0; i < 25; i++) {
        const struct enemy *e = &enemies[i];
        float x, z;
        if (e->type != DEATH || !enemy_alive(e))
            continue;
        pos_of(&e->objgrp, &x, &z);
        if (hypotf(x - px, z - pz) < reach) {
            *tx = x;
            *tz = z;
            return i;
        }
    }
    return -1;
}

static int can_cast(const struct player *pp)
{
    return pp->numpotions > 0 || (Options.unlimited & 2);
}

/* Once a frame: is Death near any player, and which bot casts at it? The
 * bot with magic nearest to Death, as soon as the group's last cast at
 * Death is death_cast_gap frames old, whatever else it was doing. */
static void death_alert(unsigned long long frame)
{
    float best = 1e30f;
    int i, j;

    death_caster = -1;
    death_near_now = 0;
    death_hp_now = -1;
    for (i = 0; i < 25; i++) {
        const struct enemy *e = &enemies[i];
        float ex, ez;
        if (e->type != DEATH || !enemy_alive(e))
            continue;
        pos_of(&e->objgrp, &ex, &ez);
        for (j = 0; j < NP; j++) {
            float x, z, d;
            int port = players[j].index;
            if (!player_in(j))
                continue;
            pos_of(&players[j].objgrp, &x, &z);
            d = hypotf(ex - x, ez - z);
            if (d >= r_death_alert)
                continue;
            if (!death_near_now || e->health < death_hp_now)
                death_hp_now = e->health;
            death_near_now = 1;
            /* a bot's own cast takes a moment: each casts at most every
             * death_bot_gap frames, so the four take turns */
            /* a cast is a blast round the caster (the game's tap of B), so
             * it has to be the bot Death is on */
            if (port >= 0 && port < NP && bots[port].on && can_cast(&players[j]) && d < best &&
                d < r_death_cast &&
                (int)frame - bots[port].last_magic >= death_bot_gap) {
                best = d;
                death_caster = port;
            }
        }
    }
    if ((int)frame - last_death_cast < death_cast_gap)
        death_caster = -1;
}

/* Ranged classes (wizard 2, archer 3) shoot from afar; the rest close in. */
static int ranged(const struct player *pp)
{
    return pp->type == 2 || pp->type == 3;
}

/* Learn the stick-to-world rotation from how the player moved while the
 * stick held one direction (before the camera is known). */
static void learn(Bot *b, unsigned long long f)
{
    int i0 = (int)(f % 16), i3 = (int)((f + 16 - 4) % 16);
    float dx = b->hist[i0][0] - b->hist[i3][0], dz = b->hist[i0][1] - b->hist[i3][1];
    float c0 = b->cmd[(f + 16 - 1) % 16], c3 = b->cmd[(f + 16 - 4) % 16];
    float moved = hypotf(dx, dz), est;
    if (b->theta_known == 2 || f < 4 || isnan(c0) || isnan(c3) || fabsf(wrap(c0 - c3)) > 0.05f || moved < 0.08f)
        return;
    est = wrap(atan2f(dz, dx) - c0);
    if (!b->theta_known) {
        b->theta = est;
        b->theta_known = 1;
    } else {
        b->theta = wrap(b->theta + 0.2f * wrap(est - b->theta));
    }
}

/* How far the player faces off the way to (tx, tz), in radians: the game's
 * facing is faceang, its direction (sin, cos) in x and z. */
static float aim_error(const struct player *pp, float px, float pz, float tx, float tz)
{
    return fabsf(wrap(atan2f(tx - px, tz - pz) - pp->faceang));
}

/* Something the attack could hit: a live enemy or the boss in reach and in
 * front (ranged classes reach r_shoot). An attack with none is misaimed:
 * firing off into empty space. */
static int aim_has_target(const struct player *pp, float px, float pz)
{
    float reach = ranged(pp) ? r_shoot + 2.0f : r_attack + 1.5f, x, z;
    int i;

    for (i = 0; i < 25; i++) {
        if (!enemy_alive(&enemies[i]))
            continue;
        pos_of(&enemies[i].objgrp, &x, &z);
        if (hypotf(x - px, z - pz) < reach && aim_error(pp, px, pz, x, z) < 0.6f)
            return 1;
    }
    if (boss_idx >= 0) {
        pos_of(&CritterInsts[boss_idx].objgrp, &x, &z);
        if (hypotf(x - px, z - pz) < reach + 6.0f && aim_error(pp, px, pz, x, z) < 0.8f)
            return 1;
    }
    return 0;
}

static int bot_pad(int port, unsigned long long frame, uint16_t *buttons, uint8_t analog[8], int16_t *lx,
                   int16_t *ly, int16_t *rx, int16_t *ry)
{
    Bot *b;
    struct player *pp;
    float px, pz, tx = 0, tz = 0, want = NAN, stick, mag = 1.0f, range = 0, dist = 0;
    int kind = -1, have = 0, engage = 0, slot, i, boss = 0, attack = 0, cast = 0, death = -1;

    if (port >= 0 && port < NP && frame >= (unsigned long long)bot_from)
        update_group(frame);
    if (port < 0 || port >= NP || !bots[port].on || frame < (unsigned long long)bot_from)
        return 0;
    b = &bots[port];
    /* the player this port drives */
    pp = NULL;
    for (i = 0; i < NP; i++)
        if (players[i].index == port && players[i].state != 0)
            pp = &players[i];
    /* In play only: the shop, the menus and the select screen are the pad
     * script's (a tour goes on through them after the bot's fight). */
    if (!pp || pp->state != 1 || game_mode != 0x4010)
        return 0;
    if (b->frame == frame && frame != 0)
        goto out;
    b->frame = frame;
    update_group(frame);
    pos_of(&pp->objgrp, &px, &pz);
    slot = (int)(frame % 16);
    b->hist[slot][0] = px;
    b->hist[slot][1] = pz;
    {
        float ct = camera_theta();
        if (!isnan(ct)) {
            b->theta = ct;
            b->theta_known = 2;
        } else {
            learn(b, frame);
        }
    }
    memset(analog, 0, 8);
    *buttons = 0;

    /* Death on the heroes: cast now, before anything else */
    if (port == death_caster) {
        death_caster = -1;
        last_death_cast = (int)frame;
        b->last_magic = (int)frame;
        analog[magic_btn] = 255; /* magic, the stick let go */
        magic_now++;
        death_magic_now++;
        *lx = *ly = 0;
        b->cmd[slot] = NAN;
        goto done;
    }

    /* the target */
    if (can_cast(pp) && (int)frame - b->last_magic > magic_cool / 2 &&
        (death = death_near(px, pz, r_engage, &tx, &tz)) >= 0) {
        have = 1;
        kind = 4; /* Death: close in and cast */
        range = 4.0f;
    } else if (boss_idx >= 0) {
        float bx, bz, ring, orbit;
        pos_of(&CritterInsts[boss_idx].objgrp, &bx, &bz);
        have = boss = 1;
        kind = 5;
        tx = bx;
        tz = bz;
        ring = ranged(pp) ? r_boss_far : r_boss_near;
        range = ring + 3.0f;
        /* each player's own spot on a ring round the boss, drifting slowly */
        orbit = atan2f(pz - bz, px - bx) + 0.25f * sinf((float)frame * 0.015f + port * 1.7f);
        {
            float sx = bx + ring * cosf(orbit), sz = bz + ring * sinf(orbit);
            dist = hypotf(bx - px, bz - pz);
            if (fabsf(dist - ring) > 1.5f)
                want = atan2f(sz - pz, sx - px);
        }
    } else {
        magic_ok = can_cast(pp);
        low_hp = pp->health < low_hp_at;
        have = pick_target(&b->tgt, px, pz, &tx, &tz, &kind);
        if (have)
            range = kind == 3 ? 0 : ranged(pp) && (kind == 0 || kind == 6) ? r_shoot
                                                                             : r_attack * (kind == 0 ? 1.6f : 2.0f);
    }
    if (have && !boss) {
        dist = hypotf(tx - px, tz - pz);
        want = atan2f(tz - pz, tx - px);
        if (kind != 3 && dist < range)
            engage = 1;
    } else if (boss) {
        engage = dist < range || b->boss_block > 0;
        /* many bosses sit where nobody can walk (a pit, a dais): when the
         * player stops getting closer, fight from where it stands */
        if (!engage && frame > 12) {
            int j8 = (int)((frame + 16 - 8) % 16);
            if (hypotf(px - b->hist[j8][0], pz - b->hist[j8][1]) < 0.15f)
                b->boss_block = 90;
        }
        if (b->boss_block > 0)
            b->boss_block--;
    }
    /* the leash: back toward the group unless fighting right here */
    if (ngroup > 1 && !engage && !boss && hypotf(gx - px, gz - pz) > r_leash)
        want = atan2f(gz - pz, gx - px);
    if (isnan(want) && !engage) {
        /* nothing to do: keep moving with the group's heading */
        if (!group_heading_set) {
            group_heading = b->theta + PI / 2;
            group_heading_set = 1;
        }
        want = group_heading + 0.4f * sinf((float)frame * 0.02f + port);
    }
    /* walls: commanded to move but barely moving (not when enemies hold it) */
    if (!engage && !boss && frame > 12 && crowd_at(px, pz) == 0) {
        int j8 = (int)((frame + 16 - 8) % 16);
        float moved = hypotf(px - b->hist[j8][0], pz - b->hist[j8][1]);
        int held = !isnan(b->cmd[(frame + 16 - 1) % 16]) && !isnan(b->cmd[j8]);
        if (b->detour <= 0 && held && moved < 0.25f) {
            b->stuck_runs++;
            b->detour_side = -b->detour_side;
            b->detour_ang = b->detour_side * (b->stuck_runs > 2 ? 2.2f : 1.2f);
            b->detour = 12 + 6 * (b->stuck_runs % 3);
            stuck_now++;
            if (port == 0 || !group_heading_set) /* the leader turns the group */
                group_heading = wrap(group_heading + b->detour_ang);
        } else if (moved > 0.6f) {
            b->stuck_runs = 0;
        }
    }
    if (b->detour > 0 && !isnan(want)) {
        want = wrap(want + b->detour_ang);
        b->detour--;
    }

    if (engage) {
        /* In range: face the target, then let go of the stick and attack,
         * so the game's auto-aim lines the attack up. Never attack while
         * facing away. */
        float err = aim_error(pp, px, pz, tx, tz);
        if (err < aim_tol) {
            mag = 0;
            attack = kind != 4;
            cast = kind == 4 || (boss && pp->numpotions > potions_keep && (int)frame - b->last_magic > magic_cool);
        } else {
            want = atan2f(tz - pz, tx - px);
            mag = 0.6f; /* turn (a slow walk) */
        }
        if (boss && !isnan(want) && mag > 0 && err < aim_tol)
            mag = 0;
    }
    if (mag > 0 && !isnan(want)) {
        /* turn at most 0.3 rad a frame while walking; snap when fighting */
        if (!b->heading_set || engage) {
            b->heading = want;
            b->heading_set = 1;
        } else {
            float dlt = wrap(want - b->heading);
            if (dlt > 0.3f)
                dlt = 0.3f;
            if (dlt < -0.3f)
                dlt = -0.3f;
            b->heading = wrap(b->heading + dlt);
        }
        stick = wrap(b->heading - (b->theta_known ? b->theta : -PI / 2));
        b->cmd[slot] = stick;
        *lx = (int16_t)(cosf(stick) * 32767 * mag);
        *ly = (int16_t)(sinf(stick) * 32767 * mag);
    } else {
        b->cmd[slot] = NAN;
        *lx = *ly = 0;
    }

    /* attack in taps: 4 frames down, 4 up; with a big crowd close and power
     * in the bar, the turbo button held as well: a super */
    if (attack) {
        b->swing = (b->swing + 1) % 8;
        if (b->super_left == 0 && pp->power >= 40.0f && (int)frame - b->last_super > super_cool &&
            crowd_at_r(px, pz, r_super) >= super_crowd) {
            b->super_left = 6; /* A and B down together: the turbo attack */
            b->last_super = (int)frame;
            supers_now++;
        }
        if (b->super_left > 0) {
            analog[0] = analog[1] = 255;
            b->super_left--;
        } else if (b->super_left == 0 && b->swing < 4 && (int)frame - b->last_super > 12) {
            analog[0] = 255; /* A */
        }
        swing_now++;
        if (boss)
            boss_hit_now++;
    } else {
        b->swing = 0;
    }
    /* magic: at Death, at a boss, at a crowd */
    if (!cast && pp->numpotions > potions_keep && (int)frame - b->last_magic > magic_cool &&
        crowd_at(px, pz) >= crowd_n + 3)
        cast = 1; /* a potion on a big crowd only with potions to spare */
    if (b->super_left > 0 || (int)frame - b->last_super < 12)
        cast = 0; /* a super is going off */
    if (cast && (int)frame - b->last_magic > (kind == 4 ? magic_cool / 2 : magic_cool)) {
        analog[magic_btn] = 255; /* magic */
        analog[0] = 0;
        b->last_magic = (int)frame;
        magic_now++;
        if (kind == 4)
            death_magic_now++;
    } else if ((int)frame - b->last_magic < 3 && (int)frame - b->last_super >= 12) {
        analog[magic_btn] = 255;
        analog[0] = 0;
    }
    if (analog[0] && !engage)
        wild_now++; /* never expected: an attack with nothing in range */
    if (analog[0] && !aim_has_target(pp, px, pz))
        misaim_now++; /* attacking with nothing in front to hit */
    else if (port >= 0 && port < 4 && ((analog[0] && (boss || aim_has_target(pp, px, pz))) || analog[magic_btn]))
        fight_now[port]++; /* in the fight: an attack on something, or magic */
done:
    b->buttons = *buttons;
    memcpy(b->analog, analog, 8);
    b->lx = *lx;
    b->ly = *ly;
    if (log_every && frame % (unsigned)log_every == 0)
        printf("gdl: bot %d: frame %llu pos %.2f %.2f face %.2f target %d (%.2f %.2f) dist %.2f range %.2f "
               "engage %d stick %d %d A %d B %d boss %d hp %.0f power %.0f crowd %d magic %.1f action %d\n",
               port, frame, px, pz, pp->faceang, kind, tx, tz, dist, range, engage, *lx, *ly, analog[0],
               analog[magic_btn], boss_idx, pp->health, pp->power, crowd_at_r(px, pz, r_super), pp->atts.magic,
               pp->action);
    *rx = *ry = 0;
    return 1;
out:
    *buttons = b->buttons;
    memcpy(analog, b->analog, 8);
    *lx = b->lx;
    *ly = b->ly;
    *rx = *ry = 0;
    return 1;
}

/* GDL_HEALTH_FLOOR, GDL_UNLIMITED_MAGIC, GDL_POWER_FLOOR and
 * GDL_START_POTIONS, every frame (see the top). */
static void game_settings(void)
{
    static int read;
    static float floor_hp, floor_power;
    static int unlimited_magic, start_potions, stocked[NP];
    int i;

    if (!read) {
        read = 1;
        floor_hp = envf("GDL_HEALTH_FLOOR", 0);
        floor_power = envf("GDL_POWER_FLOOR", 0);
        unlimited_magic = envf("GDL_UNLIMITED_MAGIC", 0) != 0;
        start_potions = (int)envf("GDL_START_POTIONS", 0);
        if (start_potions > 9)
            start_potions = 9;
        if (floor_hp > 0 || unlimited_magic || floor_power > 0 || start_potions > 0)
            printf("gdl: health floor %.0f, power floor %.0f, unlimited magic %d, start potions %d\n", floor_hp,
                   floor_power, unlimited_magic, start_potions);
    }
    if (unlimited_magic)
        Options.unlimited |= 2;
    /* a stock of potions once, as each player first walks into a level, as
     * if picked up; they go down as the player casts */
    if (start_potions > 0)
        for (i = 0; i < NP; i++)
            if (players[i].state == 1 && !stocked[i]) {
                stocked[i] = 1;
                if (players[i].numpotions < start_potions)
                    players[i].numpotions = start_potions;
            }
    if (floor_hp > 0)
        for (i = 0; i < NP; i++)
            if (players[i].state == 1 && players[i].health > 0 && players[i].health < floor_hp)
                players[i].health = floor_hp;
    if (floor_power > 0)
        for (i = 0; i < NP; i++)
            if (players[i].state == 1 && players[i].power < floor_power)
                players[i].power = floor_power;
}

/* From entry.c's frame hook: the settings every frame; reads GDL_BOT once
 * and installs the hook. */
void gdl_trailer_bot_init(void)
{
    static int done;
    const char *e;
    int i;

    game_settings();
    if (done)
        return;
    done = 1;
    e = getenv("GDL_BOT");
    if (!e || !*e)
        return;
    for (; *e; e++)
        if (*e >= '0' && *e < '0' + NP) {
            bots[*e - '0'].on = 1;
            bots[*e - '0'].detour_side = (*e - '0') % 2 ? -1 : 1;
            bots[*e - '0'].last_magic = -100000;
            bots[*e - '0'].tgt = -1;
            bots[*e - '0'].last_super = -100000;
            for (i = 0; i < 16; i++)
                bots[*e - '0'].cmd[i] = NAN;
        }
    bot_from = (int)envf("GDL_BOT_FROM", 0);
    log_every = (int)envf("GDL_BOT_LOG", 0);
    r_attack = envf("GDL_BOT_ATTACK", r_attack);
    r_shoot = envf("GDL_BOT_SHOOT", r_shoot);
    r_engage = envf("GDL_BOT_ENGAGE", r_engage);
    r_leash = envf("GDL_BOT_LEASH", r_leash);
    r_crowd = envf("GDL_BOT_CROWD", r_crowd);
    r_boss_near = envf("GDL_BOT_BOSS_NEAR", r_boss_near);
    r_boss_far = envf("GDL_BOT_BOSS_FAR", r_boss_far);
    aim_tol = envf("GDL_BOT_AIM", aim_tol);
    crowd_n = (int)envf("GDL_BOT_CROWD_N", (float)crowd_n);
    magic_cool = (int)envf("GDL_BOT_MAGIC_COOL", (float)magic_cool);
    r_death_alert = envf("GDL_BOT_DEATH", r_death_alert);
    death_cast_gap = (int)envf("GDL_BOT_DEATH_GAP", (float)death_cast_gap);
    r_death_cast = envf("GDL_BOT_DEATH_CAST", r_death_cast);
    magic_btn = (int)envf("GDL_BOT_MAGIC_BUTTON", (float)magic_btn) & 7;
    low_hp_at = envf("GDL_BOT_LOW_HP", low_hp_at);
    potions_keep = (int)envf("GDL_BOT_POTIONS_KEEP", (float)potions_keep);
    death_bot_gap = (int)envf("GDL_BOT_DEATH_BOT_GAP", (float)death_bot_gap);
    super_crowd = (int)envf("GDL_BOT_SUPER_CROWD", (float)super_crowd);
    r_super = envf("GDL_BOT_SUPER_R", r_super);
    super_cool = (int)envf("GDL_BOT_SUPER_COOL", (float)super_cool);
    e = getenv("GDL_BOT_STATS");
    if (e && *e) {
        stats = fopen(e, "w");
        if (stats)
            fprintf(stats, "frame,players,damage,kills,near,spread,stuck,swinging,magic,names,wild,misaim,fight0,fight1,fight2,fight3,"
                           "boss_damage,boss_attacking,death_magic,hurt,boss_up,death_near,death_hp,supers,min_hp,potions,gx,gz\n");
    }
    gdl_pad_bot_hook = bot_pad;
    printf("gdl: bot drives ports %s from frame %d\n", getenv("GDL_BOT"), bot_from);
}
