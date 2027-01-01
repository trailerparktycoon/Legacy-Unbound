/* Starting a class never played on a save keeps the stats the other classes
 * bought in the shop (src/game/patches.txt, player.13b.c). The game's own
 * generated code runs: player_get_from_save and clear_player. What they call
 * is stubbed; set_player_default_atts does what player.8.c's does to the
 * save, the zeroing this is about. */
#include <stdio.h>
#include <stdlib.h>

#include "src/code/game/player.13b.c"
#include "src/code/game/player.8b.c"

/* Not <string.h>: the generated code declares memset and memcpy its own way. */
int memcmp(const void *a, const void *b, size_t n);

struct player players[4];
PLAYERCONTROL PlayerControl[4];
char *player_sumner_desc = "sumner";
int lbl_00136240;

static int cleared; /* set_player_default_atts calls */

void set_player_default_atts(struct player *pp)
{
    int i;

    cleared++;
    for (i = 0; i < 16; i++) {
        pp->save.atts[i].fight_add = 0;
        pp->save.atts[i].armor_add = 0;
        pp->save.atts[i].magic_add = 0;
        pp->save.atts[i].speed_add = 0;
    }
}
void check_player_atts(struct player *p)
{
    (void)p;
}
int ExpToLevel(int xp)
{
    return xp ? 40 : 1;
}
void PlayerUpdateAtts(struct player *pp, int alttype, struct P_SAVE_ATTS *sa)
{
    if (!sa)
        sa = &pp->save.atts[alttype];
    pp->atts.base_fight = 100.0f + sa->fight_add;
}

static int fails;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("%s:%d: %s\n", __FILE__, __LINE__, #c);                                                             \
            fails++;                                                                                                   \
        }                                                                                                              \
    } while (0)

/* A save with two classes played: 3 (bought stats) and 9 (one bought). */
static void sample(struct player *p)
{
    memset(p, 0, sizeof *p);
    p->save.last_alttype = 3;
    p->save.class_unlock = 1 << 1;
    p->save.atts[3].exp = 85800;
    p->save.atts[3].health = 1450.0f;
    p->save.atts[3].fight_add = 30.0f;
    p->save.atts[3].armor_add = 20.0f;
    p->save.atts[3].magic_add = 10.0f;
    p->save.atts[3].speed_add = 40.0f;
    p->save.stuff[3].gold = 700;
    p->save.atts[9].exp = 85800;
    p->save.atts[9].health = 900.0f;
    p->save.atts[9].speed_add = 50.0f;
}

int main(void)
{
    struct player *p = &players[0];
    static struct P_SAVE before;

    /* A class already played loads as saved, with nothing cleared. */
    sample(p);
    before = p->save;
    player_get_from_save(p, 3);
    CHECK(cleared == 0);
    CHECK(memcmp(&before, &p->save, sizeof before) == 0);
    CHECK(p->atts.base_fight == 130.0f && p->lv == 40 && p->gold == 700);

    /* A new class starts afresh, and the save is as it was: every class's
     * bought stats, the new one's still none. */
    player_get_from_save(p, 5);
    CHECK(cleared == 1);
    CHECK(p->alttype == 5 && p->type == 5);
    CHECK(p->lv == 1 && p->exp == 0 && p->gold == 0 && p->health == 500.0f);
    CHECK(p->atts.base_fight == 100.0f);
    CHECK(p->save.atts[3].fight_add == 30.0f && p->save.atts[3].armor_add == 20.0f);
    CHECK(p->save.atts[3].magic_add == 10.0f && p->save.atts[3].speed_add == 40.0f);
    CHECK(p->save.atts[9].speed_add == 50.0f);
    CHECK(memcmp(&before, &p->save, sizeof before) == 0);

    /* Back to the first: it still has what it bought. */
    player_get_from_save(p, 3);
    CHECK(p->atts.base_fight == 130.0f);

    /* A new save (full) still clears everything. */
    clear_player(0, 1);
    CHECK(p->save.atts[3].fight_add == 0 && p->save.atts[9].speed_add == 0 && p->save.atts[3].exp == 0);

    printf(fails ? "class_upgrades: %d failed\n" : "class_upgrades: ok\n", fails);
    return fails != 0;
}
