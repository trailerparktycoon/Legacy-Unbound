/* See characters.h. Whole numbers and quarters only, so every compiler and
 * processor makes the same bytes. */
#include <string.h> /* first: MSVC refuses it after memcard.h's own strncpy */

#include "game/memcard.h"
#include "shared/player.h"

#include <stddef.h>

#include "characters.h"

#define CLASSES 16

static const char *const names[OLD_CHARACTERS] = {"EVERY", "VETERAN", "HIDDEN", "NEW", "HOST", "GUEST"};

const char *old_name(int who)
{
    return names[who];
}

/* OLD_EVERY's values: a fixed sequence, each within lo..hi. */
static unsigned step;

static int pick(int lo, int hi)
{
    step = step * 1103515245u + 12345u;
    return lo + (int)((step >> 16) % (unsigned)(hi - lo + 1));
}

/* The worlds' crystals: eight in the struct, the game's ninth in the two
 * bytes after them. */
static short *crystal(struct P_SAVE_STUFF *u, int world)
{
    return (short *)((char *)u + offsetof(struct P_SAVE_STUFF, crystals)) + world;
}

static void every(struct P_SAVE *s)
{
    int c, i;

    step = 2003;
    s->last_alttype = 13;
    s->last_color = 3;
    s->class_unlock = 0x1FF;
    s->leveltot = 1203;
    for (c = 0; c < CLASSES; c++) {
        struct P_SAVE_ATTS *a = &s->atts[c];
        struct P_SAVE_STATS *t = &s->stats[c];
        struct P_SAVE_STUFF *u = &s->stuff[c];

        a->exp = pick(1, 30000) * 11;
        a->health = pick(1, 30000) * 0.25f;
        a->fight_add = pick(1, 1600) * 0.25f;
        a->armor_add = pick(1, 1600) * 0.25f;
        a->magic_add = pick(1, 1600) * 0.25f;
        a->speed_add = pick(-200, -1) * 0.25f;
        t->enemies_killed = pick(1, 30000) * 3;
        t->generals_killed = pick(1, 9999);
        t->golems_killed = pick(1, 9999);
        t->bosses_killed = pick(1, 999);
        t->generators_destroyed = pick(1, 30000);
        t->gold_found = pick(1, 30000) * 30;
        t->total_playtime = pick(1, 30000) * 8.25f;
        u->potions = (short)pick(1, 9);
        u->keys = (short)pick(1, 9);
        u->shards = (unsigned short)pick(1, 0x7FE);
        u->runes = (unsigned short)pick(1, 0x1FFF);
        u->legend_items = (unsigned short)pick(1, 0x7FFF);
        u->npowerups = 32;
        u->rune_attempt1 = (unsigned short)pick(1, 0x7FFF);
        u->rune_attempt2 = (unsigned short)pick(1, 0x7FFF);
        u->legend_attempt1 = (unsigned short)pick(1, 0x7FFF);
        u->legend_attempt2 = (unsigned short)pick(1, 0x7FFF);
        u->boss_attempt1 = (unsigned short)pick(1, 0x7FFF);
        u->boss_attempt2 = (unsigned short)pick(1, 0x7FFF);
        for (i = 0; i < 3; i++)
            u->garg_items[i] = (short)(i == c % 3 ? -1 : pick(1, 30));
        /* Above what the versions before 0.9.9 let through online. */
        for (i = 0; i < 9; i++)
            *crystal(u, i) = (short)(i == c % 9 ? -1 : pick(1, 250));
        u->gold = pick(1, 30000) * 3;
        for (i = 0; i < 32; i++) {
            struct P_POWERUP *p = &u->powerups[i];
            p->timeleft = i % 5 == 0 ? -1.0f : pick(1, 4000) * 0.25f;
            p->type = i;
            p->attributeadd = pick(1, 2000) * 0.25f;
            p->specialflags = pick(1, 0x7F) << 8;
            p->specialflags |= pick(0, 4); /* an attack's element */
            u->powerup_states[i] = (unsigned char)pick(1, 3);
        }
        for (i = 0; i < 14; i++)
            s->waves[c][i] = (unsigned char)pick(1, 255);
    }
    s->control_scheme = 3;
    s->control_rumble = 3;
    s->control_autoattack = 1;
    s->control_autoaim = 1;
    for (i = 0; i < 256; i++)
        s->help_disp[i] = (unsigned char)pick(1, 255);
}

static void veteran(struct P_SAVE *s)
{
    static const short got[9] = {-1, -1, 250, 143, 100, 99, 12, 0, 187};
    struct P_SAVE_STUFF *u = &s->stuff[2];
    int i;

    s->last_alttype = 2;
    s->last_color = 1;
    s->class_unlock = 0x003;
    s->leveltot = 61;
    s->atts[2].exp = 131500;
    s->atts[2].health = 4321.25f;
    s->atts[2].fight_add = 120.0f;
    s->atts[2].armor_add = 85.5f;
    s->atts[2].magic_add = 40.0f;
    s->atts[2].speed_add = 60.0f;
    s->stats[2].enemies_killed = 20417;
    s->stats[2].generals_killed = 214;
    s->stats[2].golems_killed = 63;
    s->stats[2].bosses_killed = 5;
    s->stats[2].generators_destroyed = 1893;
    s->stats[2].gold_found = 187450;
    s->stats[2].total_playtime = 51840.5f;
    u->potions = 7;
    u->keys = 4;
    u->shards = 0x01E;
    u->runes = 0x0157;
    u->legend_items = 0x0025;
    u->npowerups = 3;
    u->garg_items[0] = -1;
    u->garg_items[1] = 2;
    for (i = 0; i < 9; i++)
        *crystal(u, i) = got[i];
    u->gold = 42650;
    for (i = 0; i < 3; i++) {
        u->powerups[i].timeleft = i ? 90.0f * i : -1.0f;
        u->powerups[i].type = 4 + i;
        u->powerups[i].attributeadd = 25.0f * i;
        u->powerup_states[i] = 1;
    }
    for (i = 0; i < 9; i++)
        s->waves[2][i] = (unsigned char)(0x1F >> i % 4);
    /* A second class, begun. */
    s->atts[5].exp = 2200;
    s->atts[5].health = 650.0f;
    s->stats[5].enemies_killed = 310;
    s->stuff[5].gold = 900;
    s->control_scheme = 1;
    s->control_rumble = 2;
    s->control_autoaim = 1;
    for (i = 0; i < 40; i++)
        s->help_disp[i * 3] = 1;
}

static void hidden(struct P_SAVE *s)
{
    s->last_alttype = 9;
    s->last_color = 2;
    s->class_unlock = 0x102;
    s->leveltot = 38;
    s->atts[9].exp = 40250;
    s->atts[9].health = 1875.0f;
    s->atts[9].magic_add = 33.25f;
    s->stats[9].enemies_killed = 5120;
    s->stats[9].total_playtime = 9000.0f;
    s->stuff[9].potions = 2;
    s->stuff[9].gold = 3075;
    s->stuff[9].runes = 0x0003;
    *crystal(&s->stuff[9], 3) = 60;
    s->waves[9][3] = 0x07;
    s->control_rumble = 1;
    s->control_autoattack = 1;
}

/* As the game sets up a new character: vibration at Medium, and marked as
 * never saved, which its first save still says. */
static void new_one(struct P_SAVE *s, int color)
{
    s->last_alttype = 6;
    s->last_color = (char)color;
    s->saved = -1;
    s->leveltot = CLASSES;
    s->atts[6].health = 500.0f;
    s->control_rumble = 2;
}

void old_character(int who, void *rec)
{
    struct P_SAVE *s = (struct P_SAVE *)rec;

    memset(s, 0, sizeof *s);
    strcpy(s->name, names[who]);
    switch (who) {
    case OLD_EVERY:
        every(s);
        break;
    case OLD_VETERAN:
        veteran(s);
        break;
    case OLD_HIDDEN:
        hidden(s);
        break;
    default:
        new_one(s, who == OLD_NEW ? 0 : 1);
        break;
    }
}

void old_play(void *rec)
{
    struct P_SAVE *s = (struct P_SAVE *)rec;
    int c = s->last_alttype;
    struct P_SAVE_STUFF *u = &s->stuff[c];

    s->saved = 0;
    s->leveltot++;
    s->atts[c].exp += 9100;
    s->atts[c].health = 1000.75f;
    s->stats[c].enemies_killed += 640;
    s->stats[c].gold_found += 1500;
    s->stats[c].total_playtime += 1800.0f;
    u->keys = 9;
    u->runes |= 0x0800;
    u->gold += 1500;
    *crystal(u, 6) = 31;
    s->waves[c][10] |= 0x02;
}

void old_options(int set, void *prefs)
{
    static const PREFS sets[2] = {
        {200, 90, 1, 12, -8, 2, 1, 1},
        {64, 255, 0, -16, 20, 0, 0, 2},
    };

    memcpy(prefs, &sets[set], sizeof sets[set]);
}
