/* rollback_smooth.c (docs/rollback.md, "Pictures after a go-back"): after a
 * go-back a character is drawn where the last picture had it and slides to
 * where the game now has it, in about a fifth of a second and never past it;
 * a respawn or another character in the same slot isn't slid; what hangs on
 * a character moves with it; and nothing of the game's own changes. The
 * game's structs are the few fields it reads (fake/shared). */
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../platform/xdk/xapi/tests/check.h"

/* Its settings come from here, and what it says is kept. */
static const char *t_getenv(const char *name);
static int t_printf(const char *fmt, ...);
static int t_atexit(void (*fn)(void));
#undef printf
#define getenv t_getenv
#define printf t_printf
#define atexit t_atexit
#include "../rollback_smooth.c"
#undef getenv
#undef printf
#undef atexit

#define ENEMIES 300

struct player players[4];
struct enemy enemies[ENEMIES];
int NumEnemies;

static struct mbnode p_node[4], e_node[ENEMIES];
static const char *t_smooth, *t_log;
static char t_said[1024];
static void (*t_exit_fn)(void);

static const char *t_getenv(const char *name)
{
    if (strcmp(name, "GDL_ROLLBACK_SMOOTH") == 0)
        return t_smooth;
    return strcmp(name, "GDL_ROLLBACK_SMOOTH_LOG") == 0 ? t_log : NULL;
}

static int t_printf(const char *fmt, ...)
{
    size_t have = strlen(t_said);
    va_list ap;
    int n;

    va_start(ap, fmt);
    n = vsnprintf(t_said + have, sizeof t_said - have, fmt, ap);
    va_end(ap);
    return n;
}

static int t_atexit(void (*fn)(void))
{
    t_exit_fn = fn;
    return 0;
}

static void place(struct OBJGRP *o, struct mbnode *node, float x, float y, float z)
{
    memset(o, 0, sizeof *o);
    /* A turned character, so that a slide changing its facing shows. */
    o->worldmat[0][0] = 0.6f;
    o->worldmat[0][2] = 0.8f;
    o->worldmat[1][1] = 1.0f;
    o->worldmat[2][0] = -0.8f;
    o->worldmat[2][2] = 0.6f;
    o->worldmat[3][0] = x;
    o->worldmat[3][1] = y;
    o->worldmat[3][2] = z;
    o->worldmat[3][3] = 1.0f;
    o->node = node;
}

/* A new game, and rollback_smooth.c as a fresh process has it. */
static void start(const char *smooth, int n_enemies)
{
    keep = -1;
    shown_n = -1;
    nactive = 0;
    log_on = 0;
    memset(off, 0, sizeof off);
    memset(off_node, 0, sizeof off_node);
    memset(&st, 0, sizeof st);
    t_smooth = smooth;
    t_log = NULL;
    t_said[0] = 0;
    t_exit_fn = NULL;
    memset(players, 0, sizeof players);
    memset(enemies, 0, sizeof enemies);
    memset(p_node, 0, sizeof p_node);
    memset(e_node, 0, sizeof e_node);
    for (int i = 0; i < 4; i++)
        place(&players[i].objgrp, &p_node[i], 10.0f * (float)i, 0.0f, 5.0f);
    for (int i = 0; i < n_enemies; i++)
        place(&enemies[i].objgrp, &e_node[i], (float)i, 1.0f, -20.0f);
    NumEnemies = n_enemies;
}

/* The calls, each of which must leave the game as it is. */
static struct player was_p[4];
static struct enemy was_e[ENEMIES];

static void before(void)
{
    memcpy(was_p, players, sizeof players);
    memcpy(was_e, enemies, sizeof enemies);
}

static int same(void)
{
    return memcmp(was_p, players, sizeof players) == 0 && memcmp(was_e, enemies, sizeof enemies) == 0;
}

static void go_back_from_shown(void)
{
    before();
    gdl_smooth_shown();
    CHECK(same());
}

static void put_right(unsigned long long frame)
{
    before();
    gdl_smooth_put_right(frame);
    CHECK(same());
}

static void frame_end(int replayed)
{
    before();
    gdl_smooth_frame_end(replayed);
    CHECK(same());
}

/* Where an object is drawn less where the game has it. */
static float moved[3];

static int draw(const struct OBJGRP *o, struct mbnode *node)
{
    float mtx[4][4], tmp[4][4], kept[4][4];
    GdlMat4 *m;

    memcpy(mtx, o->worldmat, sizeof mtx);
    memcpy(kept, mtx, sizeof kept);
    memset(tmp, 0x7F, sizeof tmp);
    before();
    m = gdl_rollback_draw_matrix(mtx, node, tmp);
    CHECK(same());
    CHECK(memcmp(mtx, kept, sizeof mtx) == 0); /* the game's own matrix, not written */
    CHECK(m == mtx || m == tmp);
    for (int k = 0; k < 3; k++) {
        moved[k] = m[3][k] - mtx[3][k];
        CHECK(memcmp(m[k], mtx[k], sizeof m[k]) == 0); /* only moved, not turned */
    }
    CHECK(m[3][3] == 1.0f);
    return m != mtx;
}

static int close_to(float a, float b)
{
    return fabsf(a - b) < 0.0005f;
}

/* A remote player starts walking three frames before this console hears of
 * it: shown standing, then put 0.75 further. The picture goes on from where
 * it was and catches up. */
static void case_slide(void)
{
    struct OBJGRP *o = &players[2].objgrp;
    float shown, last;

    start(NULL, 3);
    CHECK(!draw(o, &p_node[2]));
    shown = o->worldmat[3][0];
    frame_end(0);
    go_back_from_shown();
    o->worldmat[3][0] -= 1.0f; /* the older state, and the frames since run again */
    for (int i = 0; i < 3; i++) {
        o->worldmat[3][0] += 1.75f / 3.0f;
        frame_end(1);
    }
    o->worldmat[3][0] = shown + 0.75f;
    o->worldmat[3][2] += 2.0f;
    put_right(100);
    /* The first picture after it: where the last one had it. */
    CHECK(draw(o, &p_node[2]));
    CHECK(close_to(o->worldmat[3][0] + moved[0], shown));
    CHECK(close_to(moved[2], -2.0f));
    CHECK(moved[1] == 0.0f);
    last = moved[2];
    for (int f = 1; f <= 20; f++) {
        frame_end(0);
        o->worldmat[3][0] += 0.25f; /* it walks on: the slide is on top */
        draw(o, &p_node[2]);
        /* Closer every picture, never past the place, and never a snap
         * while it is still a step away. */
        CHECK(moved[2] <= 0.0f && moved[0] <= 0.0f);
        CHECK(last == 0.0f ? moved[2] == 0.0f : moved[2] > last);
        CHECK(last > -0.1f || close_to(moved[2], last * 0.6f));
        if (f == 3)
            CHECK(moved[2] < -0.25f); /* still sliding after a twentieth of a second */
        if (f == 12)
            CHECK(moved[2] > -0.02f); /* there after a fifth */
        last = moved[2];
    }
    CHECK(!draw(o, &p_node[2])); /* done: drawn with the game's own matrix again */
    CHECK_EQ(nactive, 0);
    /* The others never moved. */
    CHECK(!draw(&players[0].objgrp, &p_node[0]));
    CHECK(!draw(&enemies[1].objgrp, &e_node[1]));
}

/* A replay's frames aren't shown: the slide waits for the next picture. */
static void case_replays(void)
{
    struct OBJGRP *o = &enemies[1].objgrp;

    start(NULL, 3);
    go_back_from_shown();
    o->worldmat[3][1] += 1.0f;
    put_right(1);
    for (int i = 0; i < 10; i++)
        frame_end(1);
    CHECK(draw(o, &e_node[1]));
    CHECK(close_to(moved[1], -1.0f));
    frame_end(0);
    CHECK(draw(o, &e_node[1]));
    CHECK(close_to(moved[1], -0.6f));
}

/* Another go-back while it still slides: the picture goes on from where it
 * is drawn, not from where the game had it. */
static void case_twice(void)
{
    struct OBJGRP *o = &players[1].objgrp;
    float drawn_x, step;

    start(NULL, 0);
    go_back_from_shown();
    o->worldmat[3][0] += 2.0f;
    put_right(10);
    frame_end(0);
    draw(o, &p_node[1]);
    drawn_x = o->worldmat[3][0] + moved[0];
    step = -moved[0] * 0.4f; /* what the slide itself does by the next picture */
    frame_end(0);
    go_back_from_shown();
    o->worldmat[3][0] += 1.5f;
    put_right(12);
    CHECK(draw(o, &p_node[1]));
    CHECK(close_to(o->worldmat[3][0] + moved[0], drawn_x + step));

    /* A replay that is run again before it ends slides from the picture,
     * not from the state in between. */
    start(NULL, 0);
    drawn_x = o->worldmat[3][0];
    go_back_from_shown();
    o->worldmat[3][0] += 3.0f;
    go_back_from_shown();
    o->worldmat[3][0] -= 1.0f;
    put_right(20);
    CHECK(draw(o, &p_node[1]));
    CHECK(close_to(o->worldmat[3][0] + moved[0], drawn_x));
    /* The go-back after it starts from its own picture. */
    frame_end(0);
    go_back_from_shown();
    put_right(21);
    CHECK(draw(o, &p_node[1]));
    CHECK(close_to(moved[0], -2.0f * 0.6f));
}

/* A respawn or a teleport isn't slid across the level, nor what adds up to
 * as much. */
static void case_jump(void)
{
    struct OBJGRP *o = &players[3].objgrp;

    start(NULL, 0);
    go_back_from_shown();
    o->worldmat[3][0] += 5.9f;
    put_right(1);
    CHECK(draw(o, &p_node[3]));

    start(NULL, 0);
    go_back_from_shown();
    o->worldmat[3][0] += 4.5f;
    o->worldmat[3][2] += 4.5f;
    put_right(1);
    CHECK(!draw(o, &p_node[3]));

    start(NULL, 0);
    go_back_from_shown();
    o->worldmat[3][0] += 4.0f;
    put_right(1);
    frame_end(0);
    go_back_from_shown();
    o->worldmat[3][0] += 4.0f; /* 2.4 left and 4 more */
    put_right(2);
    CHECK(!draw(o, &p_node[3]));

    /* A jump while an earlier slide goes on ends that one too. */
    start(NULL, 0);
    go_back_from_shown();
    o->worldmat[3][0] += 1.0f;
    put_right(1);
    go_back_from_shown();
    o->worldmat[3][0] -= 50.0f;
    put_right(2);
    CHECK(!draw(o, &p_node[3]));
    CHECK_EQ(nactive, 0);
}

/* An enemy slot that holds another monster after the go-back: the new one
 * doesn't come sliding in from the old one's place. */
static void case_slot(void)
{
    static struct mbnode other;

    start(NULL, 4);
    go_back_from_shown();
    enemies[2].objgrp.worldmat[3][0] += 1.0f;
    put_right(1);
    CHECK(draw(&enemies[2].objgrp, &e_node[2]));
    go_back_from_shown();
    place(&enemies[2].objgrp, &other, 4.0f, 1.0f, -20.0f);
    put_right(2);
    CHECK(!draw(&enemies[2].objgrp, &other));
    CHECK(!draw(&enemies[2].objgrp, &e_node[2]));

    /* Dead by then, and one that is there only after the go-back. */
    start(NULL, 4);
    go_back_from_shown();
    enemies[1].objgrp.node = NULL;
    enemies[1].objgrp.worldmat[3][0] += 1.0f;
    place(&enemies[4].objgrp, &e_node[4], 0.0f, 0.0f, 0.0f);
    NumEnemies = 5;
    put_right(3);
    CHECK(!draw(&enemies[1].objgrp, &e_node[1]));
    CHECK(!draw(&enemies[1].objgrp, NULL));
    CHECK(!draw(&enemies[4].objgrp, &e_node[4]));
    CHECK_EQ(nactive, 0);

    /* The slot's next monster doesn't take over what is left of a slide. */
    start(NULL, 4);
    go_back_from_shown();
    enemies[3].objgrp.worldmat[3][0] += 2.0f;
    put_right(4);
    frame_end(0);
    place(&enemies[3].objgrp, &other, 9.0f, 1.0f, -20.0f);
    CHECK(!draw(&enemies[3].objgrp, &other));
    go_back_from_shown();
    enemies[3].objgrp.worldmat[3][0] += 1.0f;
    put_right(5);
    CHECK(draw(&enemies[3].objgrp, &other));
    CHECK(close_to(moved[0], -1.0f));
}

/* A sword in a hand, a hat on a head: drawn moved with the character it
 * hangs on, and nothing else is. */
static void case_child(void)
{
    static struct mbnode chain[13], loose;
    struct OBJGRP thing;

    start(NULL, 0);
    memset(chain, 0, sizeof chain);
    chain[0].parent = &p_node[0];
    for (int i = 1; i < 13; i++)
        chain[i].parent = &chain[i - 1];
    place(&thing, &chain[0], 3.0f, 4.0f, 5.0f);
    go_back_from_shown();
    players[0].objgrp.worldmat[3][1] += 1.5f;
    put_right(1);
    CHECK(draw(&thing, &chain[0]));
    CHECK(close_to(moved[1], -1.5f) && moved[0] == 0.0f && moved[2] == 0.0f);
    CHECK(draw(&thing, &chain[10]));
    CHECK(close_to(moved[1], -1.5f));
    CHECK(!draw(&thing, &chain[12])); /* the walk up ends */
    CHECK(!draw(&thing, &loose));
    CHECK(!draw(&thing, NULL));
    CHECK(gdl_rollback_draw_matrix(NULL, &p_node[0], NULL) == NULL);
}

/* No picture to slide from: the go-back found no slot. */
static void case_cancel(void)
{
    start(NULL, 0);
    go_back_from_shown();
    gdl_smooth_cancel();
    players[0].objgrp.worldmat[3][0] += 1.0f;
    put_right(1);
    CHECK(!draw(&players[0].objgrp, &p_node[0]));
}

/* The setting: 0 is off, and nothing makes a slide that never ends. */
static void case_setting(void)
{
    static const struct {
        const char *set;
        float left;
    } c[] = {{"0", -1.0f}, {"-5", -1.0f}, {"", 0.6f}, {"30", 0.3f}, {"400", 0.95f}};

    for (int i = 0; i < (int)(sizeof c / sizeof c[0]); i++) {
        start(c[i].set, 0);
        go_back_from_shown();
        players[0].objgrp.worldmat[3][0] += 2.0f;
        put_right(1);
        CHECK_EQ(draw(&players[0].objgrp, &p_node[0]), c[i].left > 0.0f);
        frame_end(0);
        CHECK_EQ(draw(&players[0].objgrp, &p_node[0]), c[i].left > 0.0f);
        CHECK(c[i].left < 0.0f || close_to(moved[0], -2.0f * c[i].left));
    }
}

/* More enemies than are kept: the first 256 slide, and nothing is written
 * past the end. */
static void case_many(void)
{
    start(NULL, ENEMIES);
    go_back_from_shown();
    for (int i = 0; i < ENEMIES; i++)
        enemies[i].objgrp.worldmat[3][2] += 1.0f;
    put_right(1);
    CHECK_EQ(nactive, 256);
    CHECK(draw(&enemies[0].objgrp, &e_node[0]));
    CHECK(draw(&enemies[255].objgrp, &e_node[255]));
    CHECK(close_to(moved[2], -1.0f));
    CHECK(!draw(&enemies[256].objgrp, &e_node[256]));
    for (int i = 0; i < 20; i++)
        frame_end(0);
    CHECK_EQ(nactive, 0);
}

/* GDL_ROLLBACK_SMOOTH_LOG and the summary at the exit. */
static void case_log(void)
{
    start(NULL, 0);
    CHECK(gdl_rollback_draw_matrix(NULL, NULL, NULL) == NULL);
    t_log = "1";
    go_back_from_shown();
    CHECK(t_exit_fn != NULL);
    if (!t_exit_fn)
        return;
    t_exit_fn();
    CHECK(t_said[0] == 0); /* no go-back: nothing to say */
    players[0].objgrp.worldmat[3][0] += 2.5f;
    players[1].objgrp.worldmat[3][0] += 70.0f;
    put_right(33);
    CHECK(strstr(t_said, "frame 33: 1 characters slide, the most 2.50 units") != NULL);
    draw(&players[0].objgrp, &p_node[0]);
    t_exit_fn();
    CHECK(strstr(t_said, "1 go-backs, 1 characters slid into place, 1 jumps too large to slide, 1 objects drawn "
                         "moved") != NULL);
}

int main(void)
{
    case_slide();
    case_replays();
    case_twice();
    case_jump();
    case_slot();
    case_child();
    case_cancel();
    case_setting();
    case_many();
    case_log();
    return check_result("rollback_smooth");
}
