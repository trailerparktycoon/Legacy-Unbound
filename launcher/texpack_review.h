/* Reviewing the HD textures before a build (docs/hd-textures.md): which
 * model each texture goes through, by folder and by texture, with every
 * model's result side by side. No UI here; the launcher's review screen
 * draws it.
 *
 * The choices live in hd-textures-choices.txt next to gdl.ini, the file
 * the build reads: "* <model>" for every texture, "<FOLDER>/ <model>" for
 * a folder, "<16-digit key> <model>" for one texture, and the model
 * "original" keeps the game's own. A texture belongs to the first folder
 * the disc walk finds it in (the build's rule), so a folder's line covers
 * exactly the textures the review shows under it. */
#ifndef TEXPACK_REVIEW_H
#define TEXPACK_REVIEW_H

#include <stdint.h>

#define TR_ORIGINAL "original"
#define TR_MAX_CANDIDATES 8

/* ---- choices ---- */

/* The picks built into the launcher (launcher/hd-textures-choices.txt). */
const char *tr_shipped(void);
/* The file picks are saved to: with dev, the checkout's
 * launcher/hd-textures-choices.txt when there is one (the shipped picks
 * themselves); else hd-textures-choices.txt next to gdl.ini, over the
 * shipped picks. *is_shipped says which. */
const char *tr_choices_target(int dev, int *is_shipped);
/* Loads the choices file (missing is empty) over base (text, or NULL):
 * base lines count but are never saved; a file line wins over them, and the
 * last of two for the same thing over the first. Capitals don't matter. */
void tr_choices_load(const char *path, const char *base);
/* Saves it (temp file, then replaced). 0 on success. A file that was there
 * but couldn't be read when it was loaded, as while another program held
 * it, is read first and the picks made since go over it; until it can be,
 * nothing is saved (-1) and the picks stay here for the next save. */
int tr_choices_save(const char *path);
/* The model a line names: "*" for the default, "LEVELS/levelA1/" for a
 * folder, or a key's 16 hex digits. NULL when there is no such line. */
const char *tr_choice_get(const char *what);
/* Sets or (model NULL) removes a line. */
void tr_choice_set(const char *what, const char *model);
/* The model a texture goes through, as the build will choose it, and
 * whether it is the texture's own line (1), its folder's (2) or the
 * default's (0). */
const char *tr_choice_for(uint64_t key, const char *dir, int *from);
/* A pick for a texture in dir: model, or its folder's when NULL. It gets a
 * line of its own only when it wouldn't go through that model without. */
void tr_pick(uint64_t key, const char *dir, const char *model);

/* ---- the disc's folders ---- */

typedef struct TrFolder {
    char dir[96]; /* relative to the disc, as LEVELS/levelA1 */
    int count;    /* textures first found here */
} TrFolder;

/* Reading the disc's index: every texture's key, size and first folder.
 * disc is the extracted folder or the image (tp_disc_walk).
 * Kept in <work>/review/index.txt so it is read once. Runs on a thread;
 * *done counts textures as they come. 0 on success. */
int tr_index_build(const char *disc, const char *work_dir, volatile int *done, volatile int *cancel);
int tr_index_ready(void);
int tr_folder_count(void);
const TrFolder *tr_folder_at(int i);

/* ---- one folder's textures ---- */

typedef struct TrTex {
    uint64_t key;
    int w, h, opaque;
    unsigned char *orig; /* w * h RGBA */
} TrTex;

/* Loads folder i's textures from the disc and upscales them with each
 * model that has no preview yet (<work>/review/<folder>/<model>/). Runs on
 * a thread; *step and *steps say how far it is. 0 on success, 1 if
 * cancelled, -1 with err set. */
int tr_folder_load(int i, const char *disc, const char *work_dir, const char *upscaler_dir,
                   const char *const *models, int nmodels, volatile int *step, volatile int *steps,
                   volatile int *cancel, char *err, int errsz);
/* The loaded folder: its index (or -1) and textures. */
int tr_loaded_folder(void);
int tr_tex_count(void);
const TrTex *tr_tex_at(int i);
/* A texture's preview from one model, 4x RGBA (cached, freed by the next
 * folder load), or NULL when there is none. */
const unsigned char *tr_preview(int tex, const char *model, const char *work_dir);
/* Frees the loaded folder. */
void tr_folder_free(void);

#endif
