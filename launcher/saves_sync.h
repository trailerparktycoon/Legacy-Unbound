/* A sync key's steps (docs/cross-save.md, "Sync key"): pull, decide, push
 * or take, or ask the player. The game's start screen pulls when it opens
 * and pushes when the game exits (src/game/net_screen.c); the Saves pages
 * (ui_saves.c) and the launcher's CLI run the rest. Each call blocks:
 * the pages run them on a thread. The requests are include/gdl_sync.h's. */
#ifndef SAVES_SYNC_H
#define SAVES_SYNC_H

#include "gdl_savebundle.h"
#include "gdl_sync.h"

/* A run's outcome. */
enum {
    SAVES_SYNC_SAME,   /* nothing to do: both sides hold the same saves */
    SAVES_SYNC_PUSHED, /* this device's saves went to the server */
    SAVES_SYNC_TOOK,   /* the server's saves replaced this device's (a backup first) */
    SAVES_SYNC_ASK,    /* the player picks (why): here and theirs hold the two sets */
    SAVES_SYNC_LATER,  /* push only: the next start takes the server's, or asks (why) */
    SAVES_SYNC_GONE,   /* the key has no saves on the server any more: sync is off here now */
    SAVES_SYNC_OFF,    /* cross-save is off (here or at the service) */
    SAVES_SYNC_FAILED  /* why in err */
};

/* Why it asks, or leaves it to the next start. */
enum {
    SAVES_SYNC_WHY_BOTH,       /* both devices changed them */
    SAVES_SYNC_WHY_NONE_HERE,  /* this device had saves and has none now: deleted, or lost? */
    SAVES_SYNC_WHY_NONE_THERE, /* the server's had some and has none now */
    SAVES_SYNC_WHY_NONE_KEPT,  /* not one of the server's characters is here any more, only new ones */
    SAVES_SYNC_WHY_UNREADABLE, /* a save here can't be read, or only an older copy of it, and the server has that slot */
    SAVES_SYNC_WHY_OTHER       /* the server's aren't the ones last synced, yet not newer (put back from a backup) */
};

typedef struct SavesSync {
    /* In. */
    char url[600];
    char user[GDL_LUS_PATH];
    char key[GDL_SYNC_KEY + 1];
    const GdlSaveIo *io; /* the game's writer, or NULL: the C library */
    int push_only;       /* at exit: push, never take or ask */
    volatile int cancel;
    /* Out. */
    int result;
    int why;                   /* ASK and LATER: SAVES_SYNC_WHY_* */
    char err[400];
    char backup[GDL_LUS_PATH]; /* TOOK, or a resolve: where the set not kept went */
    long long rev;             /* the server's revision now */
    GdlLus *here, *theirs;     /* ASK: this device's and the server's (malloc'd) */
    long long their_rev;
} SavesSync;

/* The key in gdl.ini ([sync] key, GDL_SYNC_KEY), "" when sync is off, "?"
 * when what gdl.ini has isn't one. */
const char *saves_sync_key(void);
/* Sets or clears it (and this device's sync state). 0 on success. When
 * gdl.ini can't be written sync is off for this run, and a key left in it
 * keeps its state. */
int saves_sync_set_key(const char *user, const char *key);

/* Pull, decide, act. */
int saves_sync_run(SavesSync *r);
/* After ASK: keep this device's set (1: pushed, the server's to backups)
 * or take the server's (0: this device's to backups). The same outcomes. */
int saves_sync_resolve(SavesSync *r, int keep_here);
/* Turn on: a new key, this device's saves pushed under it. The key in
 * r->key, kept in gdl.ini. With cancel set nothing is sent (FAILED). */
int saves_sync_turn_on(SavesSync *r);
/* Join with a pairing code or a key typed by hand (20 symbols): once the
 * server says it has saves, the key kept, then a run (TOOK, SAME, ASK,
 * ...). GONE when it has none; r->key is "" when the key wasn't kept. */
int saves_sync_join(SavesSync *r, const char *code_or_key);
/* Turn off: the server's copy deleted, the key and state forgotten here. */
int saves_sync_turn_off(SavesSync *r);
/* Frees here and theirs. */
void saves_sync_free(SavesSync *r);

/* The outcome in a sentence for the player; for ASK, why it asks. */
const char *saves_sync_text(const SavesSync *r);

#endif
