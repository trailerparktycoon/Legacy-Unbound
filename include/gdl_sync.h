/* Cross-save over the internet (docs/cross-save.md): a player's .lus saves
 * file (gdl_savebundle.h) through the report service (server/report,
 * sync.go), over the updater's HTTP (gdl_update.h).
 *
 * Two ways. A one-off code: upload once, the service answers an 8-symbol
 * code good for 3 days or 10 downloads, typed on the other device. A sync
 * key: 20 symbols this game makes and keeps in gdl.ini's [sync] key; each
 * device pulls when the start screen opens and pushes when the game exits,
 * and a 10-minute pairing code brings the key to another device.
 *
 * This file: the requests, the codes and the decision a sync makes. The
 * pages are launcher/ui_saves.c's; a sync's steps launcher/saves_sync.c's. */
#ifndef GDL_SYNC_H
#define GDL_SYNC_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GDL_SYNC_CODE 8 /* a one-off or pairing code's symbols */
#define GDL_SYNC_KEY 20 /* a sync key's */
/* The answer's most: a .lus (GDL_LUS_MAX) and some. */
#define GDL_SYNC_BODY_MAX (128u << 10)

/* A request's outcome. */
enum {
    GDL_SYNC_OK,
    GDL_SYNC_NONE,   /* the service has no such code or key: wrong, expired or turned off */
    GDL_SYNC_STALE,  /* a push from an old revision (409): the server's saves came back */
    GDL_SYNC_OFF,    /* cross-save is off here or at the service */
    GDL_SYNC_FAILED  /* why in err */
};

/* The service: GDL_SYNC_URL ([sync] url, passed as setting), else the
 * report service's (gdl_report_url with report_setting) unless that is
 * "off", else the project's. "off" turns cross-save off. */
const char *gdl_sync_url(const char *setting, const char *report_setting);

/* A typed code or key, read as the service reads it: case, spaces and
 * dashes don't matter, O reads as 0, I and L as 1. 1 with the n symbols in
 * out (n + 1 bytes), else 0. */
int gdl_sync_norm(const char *in, int n, char *out);
/* As shown: XXXX-XXXX for a code, XXXXX-XXXXX-XXXXX-XXXXX for a key. */
void gdl_sync_shown(const char *code, char *out, size_t n);
/* A new random sync key (system randomness); 0 on success. */
int gdl_sync_new_key(char key[GDL_SYNC_KEY + 1]);

/* ---- requests (each blocks; run them off the UI's thread) ---- */

/* POST /v1/sync with the proof of work. The code and when it expires (Unix
 * seconds). cancel (may be NULL) stops the proof of work. */
int gdl_sync_upload(const char *url, const void *lus, size_t n, char code[GDL_SYNC_CODE + 1], long long *expires,
                    volatile int *cancel, char *err, size_t errsz);
/* GET /v1/sync/<code>: *lus malloc'd. */
int gdl_sync_download(const char *url, const char *code, unsigned char **lus, size_t *n, char *err, size_t errsz);
/* DELETE /v1/sync/<code>. */
int gdl_sync_delete(const char *url, const char *code, char *err, size_t errsz);
/* PUT /v1/key/<key> If-Match rev (0: a new key). OK with the new revision
 * in *new_rev; STALE with the server's saves in *theirs (malloc'd) and its
 * revision in *new_rev. */
int gdl_sync_push(const char *url, const char *key, long long rev, const void *lus, size_t n, long long *new_rev,
                  unsigned char **theirs, size_t *theirs_n, char *err, size_t errsz);
/* GET /v1/key/<key>: the saves and their revision. */
int gdl_sync_pull(const char *url, const char *key, unsigned char **lus, size_t *n, long long *rev, char *err,
                  size_t errsz);
/* DELETE /v1/key/<key>: sync off, the server's copy gone. */
int gdl_sync_forget(const char *url, const char *key, char *err, size_t errsz);
/* POST /v1/pair with the proof of work: a pairing code for key. */
int gdl_sync_pair(const char *url, const char *key, char code[GDL_SYNC_CODE + 1], long long *expires,
                  volatile int *cancel, char *err, size_t errsz);
/* GET /v1/pair/<code>: the key it stands for. */
int gdl_sync_paired(const char *url, const char *code, char key[GDL_SYNC_KEY + 1], char *err, size_t errsz);

/* ---- what this device last synced: <user>/sync-state.txt ---- */

typedef struct GdlSyncState {
    long long rev;      /* the server's revision this device last had (0: none yet) */
    unsigned long hash; /* gdl_lus_hash of the saves then */
    unsigned long key;  /* gdl_sync_key_tag of the sync key it is about (0: an older version didn't say) */
} GdlSyncState;

/* A few digits that tell one key from another without being it. 0 for "". */
unsigned long gdl_sync_key_tag(const char *key);

/* A missing, damaged or cut short file is revision 0. */
void gdl_sync_state_load(const char *user, GdlSyncState *st);
int gdl_sync_state_save(const char *user, const GdlSyncState *st);
/* The same with ren in place of rename(), for the tests: one that won't
 * replace an existing file, as the Switch's SD card's. */
int gdl_sync_state_save_with(const char *user, const GdlSyncState *st, int (*ren)(const char *, const char *));

/* One side's saves in a sync: their hash, and the hash 0.9.6 to 0.9.8 made
 * of the same saves. Those versions cut what they sent and took, so a
 * device updated from one may hold or have noted a cut copy. */
typedef struct GdlSyncHash {
    unsigned long hash;     /* gdl_lus_hash */
    unsigned long hash_098; /* gdl_lus_hash_098 */
} GdlSyncHash;

/* What a sync does, from the last state, the server's revision (-1: the
 * key has no saves there) and saves, and this device's saves now. */
enum {
    GDL_SYNC_DO_NOTHING, /* the same both sides */
    GDL_SYNC_DO_ADOPT,   /* the same saves under a newer revision: note it */
    GDL_SYNC_DO_PUSH,    /* only this device changed, the server's are a cut copy, or the key is new */
    GDL_SYNC_DO_TAKE,    /* only the server's changed, or this device has a cut copy */
    GDL_SYNC_DO_ASK,     /* both changed, or one side has none left: the player picks */
    GDL_SYNC_DO_GONE     /* the server had this key's saves and hasn't now */
};
int gdl_sync_decide(const GdlSyncState *last, long long server_rev, GdlSyncHash server, GdlSyncHash here);

#ifdef __cplusplus
}
#endif

#endif
