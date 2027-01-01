/* The characters and options in the old saves (docs/old-saves.md), all made
 * up. play.c saves them with a release's own code, and load.c makes them
 * again with today's, to know what the old files should hold. So one that
 * is in a file never changes; new ones may be added. */
#ifndef GDL_OLD_SAVES_CHARACTERS_H
#define GDL_OLD_SAVES_CHARACTERS_H

#ifdef __cplusplus
extern "C" {
#endif

enum {
    OLD_EVERY,   /* a value of its own in every field, all sixteen classes */
    OLD_VETERAN, /* one class far along: crystals as the worlds ask for them, vibration at Medium */
    OLD_HIDDEN,  /* last played as an unlocked class */
    OLD_NEW,     /* never played: its first save */
    OLD_HOST,    /* the same, made in an online game by its host */
    OLD_GUEST,   /* and by a guest */
    OLD_CHARACTERS
};
const char *old_name(int who);
/* The character as it is first saved into rec, a P_SAVE. */
void old_character(int who, void *rec);
/* rec after some more play: experience, gold, crystals, time. */
void old_play(void *rec);

/* Two sets of the game's options into prefs, a PREFS. */
void old_options(int set, void *prefs);

#ifdef __cplusplus
}
#endif

#endif
