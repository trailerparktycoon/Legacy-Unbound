/* The game's own save code in a program of its own, for the old saves'
 * writer (play.c) and their check (load.c). */
#ifndef GDL_OLD_SAVES_GAME_H
#define GDL_OLD_SAVES_GAME_H

#ifdef __cplusplus
extern "C" {
#endif

/* The character select's list: each slot's name, "Empty" for a free one. */
void game_list(char names[8][9]);
/* A slot's save into rec, a P_SAVE: 1 when it's read and its signature
 * holds, 0 when it doesn't, -1 when the slot has none. */
int game_load(int slot, void *rec);
/* rec into the slot, over what is there. 1 when it's written. */
int game_save(int slot, const void *rec);
/* The options, a PREFS: written as the save page does before a character,
 * and read as the game does at its start (once in a run). */
int game_save_options(const void *prefs);
void game_load_options(void *prefs);

#ifdef __cplusplus
}
#endif

#endif
