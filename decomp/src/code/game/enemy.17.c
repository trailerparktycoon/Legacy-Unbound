/* code\game\enemy.c, continued: 0x45630-0x45990 (do_ai; enemy_ai_control stays asm, see the commit message).
 * The move_logic statics are stand-ins written only so cl gives them the
 * original's register conventions (ii in eax, ebx or edi); objfix drops them. */
#include "shared/enemy.h"
#include "shared/item.h"
#include <math.h>
#include "shared/player.h"
#include "game/enemy.h"

#pragma auto_inline(off)

int do_ai(int ii);

extern unsigned int vb_elapsed;
void kill_enemy(int ii);

int FoundSuicideBomber(int ii);
void format_brain(int ii);
float get_target_ang(struct enemy *e);
void set_enemy_trans(struct enemy *e, float spd, float ang);
float turn_enemy_ang(struct enemy *e, float ang);
void do_enemy_move(int ii);

/* Stand-ins, register-argument statics from earlier in the file. 64-bit
 * builds (no objfix) declare them instead, so do_ai calls the real move
 * logics (C, or the port's stubs). */
#ifndef _MSC_VER
void move_logic00(int ii);
void move_logic01(int ii);
void move_logic02(int ii);
void move_logic03(int ii);
void move_logic04(int ii);
void move_logic05(int ii);
void move_logic06(int ii);
void move_logic07(int ii);
void move_logic08(int ii);
void move_logic10(int ii);
void move_logic11(int ii);
void move_logic12(int ii);
void move_logic13(int ii);
void move_logic14(int ii);
void move_logic15(int ii);
void move_logic16(int ii);
void move_logic18(int ii);
void move_logic19(int ii);
void move_logic20(int ii);
void move_logic21(int ii);
void move_logic22(int ii);
void move_logic23(int ii);
void move_logic24(int ii);
void move_logic27(int ii);
void move_logic28(int ii);
void move_logic29(int ii);
void move_logic30(int ii);
void move_logic31(int ii);
#else
static void move_logic00(int ii)
{
    struct enemy *e = &enemies[ii];
    int hit = e->dead_end > 0;
    float ang;

    if (FoundSuicideBomber(ii)) {
        e->algorithm = 0x18;
        do_ai(ii);
        return;
    }
    if (!e->recognized || e->closest < 0) {
        e->algorithm = (ii & 1) + 5;
        do_ai(ii);
        return;
    }
    if (e->algorithm != e->prev_ai)
        format_brain(ii);
    ang = get_target_ang(e);
    e->ang = ang;
    if (e->area == 2 && e->dead_end > 0)
        e->dead_end -= vb_elapsed;
    if (e->dead_end <= 0 || fabs(ang - e->anghit) >= 0.1) {
        e->dead_end = 0;
        set_enemy_trans(e, 1.0f, ang);
    }
    e->pyr[1] = turn_enemy_ang(e, e->ang);
    do_enemy_move(ii);
    if (!hit && e->dead_end > 0)
        e->anghit = e->ang;
}

static void move_logic01(int ii)
{
    struct enemy *e = &enemies[ii];
    int hit = e->dead_end > 0;
    float ang;

    if (FoundSuicideBomber(ii)) {
        e->algorithm = 0x18;
        do_ai(ii);
        return;
    }
    if (!e->recognized || e->closest < 0) {
        e->algorithm = (ii & 1) + 5;
        do_ai(ii);
        return;
    }
    if (e->algorithm != e->prev_ai)
        format_brain(ii);
    ang = get_target_ang(e);
    e->ang = ang;
    if (e->area == 2 && e->dead_end > 0)
        e->dead_end -= vb_elapsed;
    if (e->dead_end <= 0 || fabs(ang - e->anghit) >= 0.1) {
        e->dead_end = 0;
        set_enemy_trans(e, 1.0f, ang);
    }
    e->pyr[1] = turn_enemy_ang(e, e->ang);
    do_enemy_move(ii);
    if (!hit && e->dead_end > 0)
        e->anghit = e->ang;
}

static void move_logic02(int ii) { enemies[ii].moved = 0; }
static void move_logic03(int ii)
{
    struct enemy *e = &enemies[ii];
    int hit = e->dead_end > 0;
    float ang;

    if (FoundSuicideBomber(ii)) {
        e->algorithm = 0x18;
        do_ai(ii);
        return;
    }
    if (!e->recognized || e->closest < 0) {
        e->algorithm = (ii & 1) + 5;
        do_ai(ii);
        return;
    }
    if (e->algorithm != e->prev_ai)
        format_brain(ii);
    ang = get_target_ang(e);
    e->ang = ang;
    if (e->area == 2 && e->dead_end > 0)
        e->dead_end -= vb_elapsed;
    if (e->dead_end <= 0 || fabs(ang - e->anghit) >= 0.1) {
        e->dead_end = 0;
        set_enemy_trans(e, 1.0f, ang);
    }
    e->pyr[1] = turn_enemy_ang(e, e->ang);
    do_enemy_move(ii);
    if (!hit && e->dead_end > 0)
        e->anghit = e->ang;
}

static void move_logic04(int ii) { enemies[ii].moved = 0; }
static void move_logic05(int ii) { enemies[ii].moved = 0; }
static void move_logic06(int ii) { enemies[ii].moved = 0; }
static void move_logic07(int ii)
{
    struct enemy *e = &enemies[ii];
    int hit = e->dead_end > 0;
    float ang;

    if (FoundSuicideBomber(ii)) {
        e->algorithm = 0x18;
        do_ai(ii);
        return;
    }
    if (!e->recognized || e->closest < 0) {
        e->algorithm = (ii & 1) + 5;
        do_ai(ii);
        return;
    }
    if (e->algorithm != e->prev_ai)
        format_brain(ii);
    ang = get_target_ang(e);
    e->ang = ang;
    if (e->area == 2 && e->dead_end > 0)
        e->dead_end -= vb_elapsed;
    if (e->dead_end <= 0 || fabs(ang - e->anghit) >= 0.1) {
        e->dead_end = 0;
        set_enemy_trans(e, 1.0f, ang);
    }
    e->pyr[1] = turn_enemy_ang(e, e->ang);
    do_enemy_move(ii);
    if (!hit && e->dead_end > 0)
        e->anghit = e->ang;
}

static void move_logic08(int ii)
{
    struct enemy *e = &enemies[ii];
    int hit = e->dead_end > 0;
    float ang;

    if (FoundSuicideBomber(ii)) {
        e->algorithm = 0x18;
        do_ai(ii);
        return;
    }
    if (!e->recognized || e->closest < 0) {
        e->algorithm = (ii & 1) + 5;
        do_ai(ii);
        return;
    }
    if (e->algorithm != e->prev_ai)
        format_brain(ii);
    ang = get_target_ang(e);
    e->ang = ang;
    if (e->area == 2 && e->dead_end > 0)
        e->dead_end -= vb_elapsed;
    if (e->dead_end <= 0 || fabs(ang - e->anghit) >= 0.1) {
        e->dead_end = 0;
        set_enemy_trans(e, 1.0f, ang);
    }
    e->pyr[1] = turn_enemy_ang(e, e->ang);
    do_enemy_move(ii);
    if (!hit && e->dead_end > 0)
        e->anghit = e->ang;
}

void move_logic10(int ii);
static void move_logic11(int ii) { struct enemy *e = &enemies[ii]; e->count = 1; do_ai(ii); e->lost = 2; do_ai(ii); e->play = ii; e->moved = 0; }
static void move_logic12(int ii) { enemies[ii].moved = 0; }
static void move_logic13(int ii)
{
    struct enemy *e = &enemies[ii];
    int hit = e->dead_end > 0;
    float ang;

    if (FoundSuicideBomber(ii)) {
        e->algorithm = 0x18;
        do_ai(ii);
        return;
    }
    if (!e->recognized || e->closest < 0) {
        e->algorithm = (ii & 1) + 5;
        do_ai(ii);
        return;
    }
    if (e->algorithm != e->prev_ai)
        format_brain(ii);
    ang = get_target_ang(e);
    e->ang = ang;
    if (e->area == 2 && e->dead_end > 0)
        e->dead_end -= vb_elapsed;
    if (e->dead_end <= 0 || fabs(ang - e->anghit) >= 0.1) {
        e->dead_end = 0;
        set_enemy_trans(e, 1.0f, ang);
    }
    e->pyr[1] = turn_enemy_ang(e, e->ang);
    do_enemy_move(ii);
    if (!hit && e->dead_end > 0)
        e->anghit = e->ang;
}

static void move_logic14(int ii)
{
    struct enemy *e = &enemies[ii];
    int hit = e->dead_end > 0;
    float ang;

    if (FoundSuicideBomber(ii)) {
        e->algorithm = 0x18;
        do_ai(ii);
        return;
    }
    if (!e->recognized || e->closest < 0) {
        e->algorithm = (ii & 1) + 5;
        do_ai(ii);
        return;
    }
    if (e->algorithm != e->prev_ai)
        format_brain(ii);
    ang = get_target_ang(e);
    e->ang = ang;
    if (e->area == 2 && e->dead_end > 0)
        e->dead_end -= vb_elapsed;
    if (e->dead_end <= 0 || fabs(ang - e->anghit) >= 0.1) {
        e->dead_end = 0;
        set_enemy_trans(e, 1.0f, ang);
    }
    e->pyr[1] = turn_enemy_ang(e, e->ang);
    do_enemy_move(ii);
    if (!hit && e->dead_end > 0)
        e->anghit = e->ang;
}

void move_logic15(int ii);
static void move_logic16(int ii) { enemies[ii].moved = 0; }
void move_logic18(int ii);
static void move_logic19(int ii)
{
    struct enemy *e = &enemies[ii];
    int hit = e->dead_end > 0;
    float ang;

    if (FoundSuicideBomber(ii)) {
        e->algorithm = 0x18;
        do_ai(ii);
        return;
    }
    if (!e->recognized || e->closest < 0) {
        e->algorithm = (ii & 1) + 5;
        do_ai(ii);
        return;
    }
    if (e->algorithm != e->prev_ai)
        format_brain(ii);
    ang = get_target_ang(e);
    e->ang = ang;
    if (e->area == 2 && e->dead_end > 0)
        e->dead_end -= vb_elapsed;
    if (e->dead_end <= 0 || fabs(ang - e->anghit) >= 0.1) {
        e->dead_end = 0;
        set_enemy_trans(e, 1.0f, ang);
    }
    e->pyr[1] = turn_enemy_ang(e, e->ang);
    do_enemy_move(ii);
    if (!hit && e->dead_end > 0)
        e->anghit = e->ang;
}

void move_logic20(int ii);
static void move_logic21(int ii)
{
    struct enemy *e = &enemies[ii];
    int hit = e->dead_end > 0;
    float ang;

    if (FoundSuicideBomber(ii)) {
        e->algorithm = 0x18;
        do_ai(ii);
        return;
    }
    if (!e->recognized || e->closest < 0) {
        e->algorithm = (ii & 1) + 5;
        do_ai(ii);
        return;
    }
    if (e->algorithm != e->prev_ai)
        format_brain(ii);
    ang = get_target_ang(e);
    e->ang = ang;
    if (e->area == 2 && e->dead_end > 0)
        e->dead_end -= vb_elapsed;
    if (e->dead_end <= 0 || fabs(ang - e->anghit) >= 0.1) {
        e->dead_end = 0;
        set_enemy_trans(e, 1.0f, ang);
    }
    e->pyr[1] = turn_enemy_ang(e, e->ang);
    do_enemy_move(ii);
    if (!hit && e->dead_end > 0)
        e->anghit = e->ang;
}

static void move_logic22(int ii)
{
    struct enemy *e = &enemies[ii];
    int hit = e->dead_end > 0;
    float ang;

    if (FoundSuicideBomber(ii)) {
        e->algorithm = 0x18;
        do_ai(ii);
        return;
    }
    if (!e->recognized || e->closest < 0) {
        e->algorithm = (ii & 1) + 5;
        do_ai(ii);
        return;
    }
    if (e->algorithm != e->prev_ai)
        format_brain(ii);
    ang = get_target_ang(e);
    e->ang = ang;
    if (e->area == 2 && e->dead_end > 0)
        e->dead_end -= vb_elapsed;
    if (e->dead_end <= 0 || fabs(ang - e->anghit) >= 0.1) {
        e->dead_end = 0;
        set_enemy_trans(e, 1.0f, ang);
    }
    e->pyr[1] = turn_enemy_ang(e, e->ang);
    do_enemy_move(ii);
    if (!hit && e->dead_end > 0)
        e->anghit = e->ang;
}

static void move_logic23(int ii) { struct enemy *e = &enemies[ii]; e->count = 1; do_ai(ii); e->lost = 2; do_ai(ii); e->play = ii; e->moved = 0; }
static void move_logic24(int ii) { struct enemy *e = &enemies[ii]; e->count = 1; do_ai(ii); e->lost = 2; do_ai(ii); e->play = ii; e->moved = 0; }
static void move_logic27(int ii) { enemies[ii].moved = 0; }
static void move_logic28(int ii) { struct enemy *e = &enemies[ii]; e->count = 1; do_ai(ii); e->lost = 2; do_ai(ii); e->play = ii; e->moved = 0; }
static void move_logic29(int ii) { enemies[ii].moved = 0; }
static void move_logic30(int ii) { enemies[ii].moved = 0; }
static void move_logic31(int ii) { struct enemy *e = &enemies[ii]; e->count = 1; do_ai(ii); e->lost = 2; do_ai(ii); e->play = ii; e->moved = 0; }
#endif

int do_ai(int ii)
{
    struct enemy *e = &enemies[ii];

    e->trans[0] = 0;
    e->trans[1] = 0;
    e->trans[2] = 0;
    switch (e->algorithm) {
    case 0:
    case 9:
        move_logic00(ii);
        break;
    case 1:
        move_logic01(ii);
        break;
    case 2:
        move_logic02(ii);
        break;
    case 3:
        move_logic03(ii);
        break;
    case 4:
        move_logic04(ii);
        break;
    case 5:
        move_logic05(ii);
        break;
    case 6:
        move_logic06(ii);
        break;
    case 7:
        move_logic07(ii);
        break;
    case 8:
        move_logic08(ii);
        break;
    case 10:
        move_logic10(ii);
        break;
    case 11:
        move_logic11(ii);
        break;
    case 12:
        move_logic12(ii);
        break;
    case 13:
        move_logic13(ii);
        break;
    case 14:
        move_logic14(ii);
        break;
    case 15:
        move_logic15(ii);
        break;
    case 18:
        move_logic18(ii);
        break;
    case 19:
        move_logic19(ii);
        break;
    case 20:
        move_logic20(ii);
        break;
    case 21:
        move_logic21(ii);
        break;
    case 22:
        move_logic22(ii);
        break;
    case 17:
    case 23:
        move_logic23(ii);
        break;
    case 24:
        move_logic24(ii);
        break;
    case 16:
    case 26:
        move_logic16(ii);
        break;
    case 27:
        move_logic27(ii);
        break;
    case 28:
        move_logic28(ii);
        break;
    case 29:
        move_logic29(ii);
        break;
    case 30:
        move_logic30(ii);
        break;
    case 31:
        move_logic31(ii);
        break;
    default:
        kill_enemy(ii);
        break;
    }
    return e->state ? 0 : -1;
}

#pragma auto_inline(on)
