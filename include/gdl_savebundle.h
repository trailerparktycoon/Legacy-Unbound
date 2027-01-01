/* A player's saves as one file, to move them between devices
 * (docs/cross-save.md): Export saves writes one, Import saves replaces all
 * eight slots with one, and every import first keeps the saves it
 * replaces as a backup.
 *
 * A .lus bundle (all little-endian):
 *   0  "LUSV"
 *   4  u16 version (GDL_LUS_VERSION)
 *   6  u8  records that follow (0 to 8)
 *   7  u8  flags: bit 0, the options are included (never set yet: a bundle
 *          carries saves only); every other bit 0
 *   8  u32 FNV-1a of everything after these 16 bytes
 *  12  4   zero
 *  16  32  the options (PREFS, include/gdl_charrec.h), zero without bit 0
 *  48  8 x u64 each slot's last save, Unix seconds (0 unknown, and for an
 *      empty slot)
 * 112  records, GDL_CHAR_RECORD each (include/gdl_charrec.h): seat 0, the
 *      slot the save is in, each slot once.
 *
 * Every record is read through gdl_char_unpack, so it is clamped to what
 * the game itself can produce, as a netplay character is. The file is
 * exactly as long as its header says.
 *
 * The saves are a user folder's U/ (src/platform/xdk/xapi/file.c): slot s
 * is U/0000000000<3s>/Game.xsv (a SHA-1 of the body, then the P_SAVE body)
 * and SaveMeta.xbx (UTF-16 "Name=..."). This file reads and writes them
 * with the C library only, so the launcher uses it without the game; the
 * game hands in its own writer (GdlSaveIo) so its caches see the change. */
#ifndef GDL_SAVEBUNDLE_H
#define GDL_SAVEBUNDLE_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "gdl_charrec.h"

#ifdef __cplusplus
extern "C" {
#endif

#define GDL_LUS_VERSION 1u
#define GDL_LUS_HEAD 16u
#define GDL_LUS_FIXED (GDL_LUS_HEAD + GDL_PREFS_SIZE + 8u * GDL_CHAR_SLOTS)
#define GDL_LUS_MAX (GDL_LUS_FIXED + GDL_CHAR_SLOTS * GDL_CHAR_RECORD)
#define GDL_LUS_FLAG_OPTIONS 1u
/* Backups kept in <user>/backups, the newest. */
#define GDL_LUS_KEEP 10
#define GDL_LUS_PATH 1024
/* A slot's Game.xsv: a SHA-1 of the body, then the body. */
#define GDL_XSV_SIZE (20u + GDL_CHAR_SIZE)

typedef struct GdlLus {
    unsigned flags;
    unsigned char prefs[GDL_PREFS_SIZE];
    int present[GDL_CHAR_SLOTS];
    int64_t time[GDL_CHAR_SLOTS];
    unsigned char body[GDL_CHAR_SLOTS][GDL_CHAR_SIZE];
} GdlLus;

/* Reasons gdl_lus_parse refuses a file. */
enum {
    GDL_LUS_OK = 0,
    GDL_LUS_E_SIZE = -1,    /* too short, too long, or not the length its header says */
    GDL_LUS_E_MAGIC = -2,   /* not a saves file */
    GDL_LUS_E_VERSION = -3, /* from a newer version of the game */
    GDL_LUS_E_CHECK = -4,   /* damaged: the check doesn't match */
    GDL_LUS_E_FIELD = -5,   /* a field out of range (flags, padding, a time) */
    GDL_LUS_E_RECORD = -6,  /* a character record that isn't one, or a slot twice */
};
const char *gdl_lus_error(int code);

/* The file for b into out (GDL_LUS_MAX bytes): its length. */
size_t gdl_lus_pack(const GdlLus *b, unsigned char *out);
/* A file's bytes into b: GDL_LUS_OK, or a reason with b undefined. */
int gdl_lus_parse(const unsigned char *buf, size_t len, GdlLus *b);
/* A file into b: GDL_LUS_OK, a reason, or GDL_LUS_E_SIZE when it can't
 * be read. */
int gdl_lus_load(const char *path, GdlLus *b);

/* One slot, for the confirm page. */
typedef struct GdlLusSlotInfo {
    int present;
    char name[9];
    int cls;      /* the class last played (0 to 15) */
    const char *class_name;
    int level;
    int64_t time; /* Unix seconds, 0 unknown */
} GdlLusSlotInfo;
void gdl_lus_slot_info(const GdlLus *b, int slot, GdlLusSlotInfo *out);
const char *gdl_lus_class_name(int cls);
/* 1 when the two slots hold different saves (or one is empty). */
int gdl_lus_slot_differs(const GdlLus *a, const GdlLus *b, int slot);

/* ---- one save file, whole or not at all (docs/xapi.md, "save") ---- */

/* Whether path names a slot's Game.xsv, and whether its n bytes are a whole
 * save: the right length, and signed. */
int gdl_save_is_xsv(const char *path);
int gdl_save_whole(const unsigned char *xsv, size_t n);
/* The newest whole save for the Game.xsv at path (which may be missing or
 * damaged): where it is, its path in from, its bytes in xsv
 * (GDL_XSV_SIZE + 1 bytes of room). */
enum {
    GDL_SAVE_NONE = -1,
    GDL_SAVE_FILE, /* path itself */
    GDL_SAVE_TMP,  /* path.tmp: finished, and cut off before it was put in place */
    GDL_SAVE_BAK,  /* path.bak: the one before */
    GDL_SAVE_OLD,  /* <folder>.old: as versions up to 0.9.8 left it */
};
int gdl_save_newest(const char *path, char *from, size_t n, unsigned char *xsv);
/* f's bytes on the disk itself: 0, or -1 when any of it failed since the
 * file was opened (a full disk may only say so here). close closes f too. */
int gdl_save_flush(FILE *f);
int gdl_save_close(FILE *f);
/* tmp (written and flushed) in place of path, which is kept as path.bak,
 * or as path.damaged when it is a damaged save and path.bak a whole one.
 * 0, or -1 with path as it was and tmp gone. */
int gdl_save_commit(const char *tmp, const char *path);
/* path when it is missing: the newest whole copy moved there (a file with
 * no signature: its .bak). 1 when one was, its old path in from. */
int gdl_save_recover(const char *path, char *from, size_t n);
/* A slot's folder dir taken away: kept as <dir>.removed. 0 or -1. */
int gdl_save_remove_slot(const char *dir);
/* n bytes as path, through path.tmp. 0, or -1 with path as it was. */
int gdl_save_put(const char *path, const unsigned char *data, size_t n);

/* How the saves are written. NULL anywhere: the C library on <user>/U.
 * busy: nonzero while the saves can't change (a netplay session). */
typedef struct GdlSaveIo {
    void *ctx;
    int (*busy)(void *ctx);
    /* xsv is the signature and the body; meta the SaveMeta.xbx bytes. */
    int (*write)(void *ctx, const char *user, int slot, const unsigned char *meta, size_t meta_n,
                 const unsigned char *xsv, size_t xsv_n);
    int (*remove)(void *ctx, const char *user, int slot);
} GdlSaveIo;

/* The game builds' writer (save.c): through the port's own save calls,
 * busy during a netplay session. Its user folder is the game's own
 * (gdl_xapi_user_dir), whatever user says. */
const GdlSaveIo *gdl_xapi_save_io(void);

/* The saves in the user folder: each slot with a signed save the game
 * would load. Returns how many. */
int gdl_lus_read(const char *user, GdlLus *b);

/* Writes the user folder's saves as a bundle: into dir (made if missing)
 * as <prefix>-YYYYMMDD-HHMMSS.lus, its path in path. 0, or -1. */
int gdl_lus_write_saves(const char *user, const char *dir, const char *prefix, char *path, size_t n);
/* b into path, crash-safe. 0 or -1. */
int gdl_lus_save_file(const GdlLus *b, const char *path);

/* <user>/backups. */
void gdl_lus_backup_dir(const char *user, char *out, size_t n);
/* Keeps the newest `keep` saves-*.lus in dir (by name: their times). How
 * many it removed. */
int gdl_lus_prune(const char *dir, int keep);

/* Replaces every slot of the user folder with b's (an empty slot in b
 * removes the slot here; one that is the same already isn't touched).
 * First the saves there now are written to <user>/backups (its path in
 * backup; the newest one when that holds the same saves) and the backups
 * pruned to GDL_LUS_KEEP; if that fails, or there is no room for the new
 * saves, nothing changes. A write that fails puts the old saves back. 0, or -1 with why in err. */
int gdl_lus_apply(const char *user, const GdlLus *b, const GdlSaveIo *io, char *backup, size_t backup_n, char *err,
                  size_t err_n);

/* b into <user>/backups as saves-YYYYMMDD-HHMMSS.lus, pruned to
 * GDL_LUS_KEEP (cross-save keeps the set the player didn't pick). 0 or -1. */
int gdl_lus_backup(const char *user, const GdlLus *b, char *path, size_t n);

/* A hash of b's characters (which slots hold one and their records, not
 * the times): the same saves, the same hash. 0 when b holds none, never
 * for one that holds some. Cross-save (gdl_sync.h) compares them. */
unsigned long gdl_lus_hash(const GdlLus *b);
/* The hash 0.9.6 to 0.9.8 made of the same saves, which they cut on the
 * way (gdl_char_cut_098): what a device updated from one of them has in
 * its sync-state.txt. */
unsigned long gdl_lus_hash_098(const GdlLus *b);

/* .lus files in dirs (NULL-terminated; a missing folder is skipped), the
 * newest first, at most max. */
typedef struct GdlLusFile {
    char path[GDL_LUS_PATH];
    const char *name; /* in path */
    int64_t time;
} GdlLusFile;
int gdl_lus_list(const char *const *dirs, GdlLusFile *out, int max);

/* The player's Downloads folder (PC, Mac, Linux), or "" when there is none. */
const char *gdl_lus_downloads(void);

/* Times as "2026-12-10 18:05" (local), or "unknown". */
void gdl_lus_time_text(int64_t t, char *out, size_t n);

#ifdef __cplusplus
}
#endif

#endif
