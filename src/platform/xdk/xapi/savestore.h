/* The session's saves, in memory (savestore.c, docs/netplay.md "Each
 * player's own characters").
 *
 * In a netplay session the game's T:\ and U:\ are served from here, not
 * from the disk: every console holds the same eight save slots and the
 * same options, built from fixed-size records (include/gdl_charrec.h) that
 * each console checked itself. Nothing another console sent is ever
 * written to this console's storage. When the game saves a slot, only the
 * console that owns that slot also writes it to the disk, into its own
 * save slot.
 *
 * The set every console loads (all little-endian):
 *   0  "GDLS"
 *   4  u16 version (GDL_STORE_VERSION)
 *   6  u8  records that follow (0 to 8)
 *   7  u8  1 if the options hold the host's, 0 for none (the game's defaults)
 *   8  u8  owner[8]: the seat owning each session slot, 0xFF for nobody
 *  16  u8  origin[8]: the owner's own save slot for it, 0xFF for none yet
 *  24  32  the options (PREFS)
 *  56  records, GDL_CHAR_RECORD each, in slot order */
#ifndef GDL_XAPI_SAVESTORE_H
#define GDL_XAPI_SAVESTORE_H

#include <stddef.h>
#include <stdint.h>

#include "gdl_charrec.h"

#define GDL_STORE_VERSION 1u
#define GDL_STORE_HEAD (24u + GDL_PREFS_SIZE)
#define GDL_STORE_MAX (GDL_STORE_HEAD + GDL_CHAR_SLOTS * GDL_CHAR_RECORD)
#define GDL_STORE_NOBODY 0xFFu

/* This console's own characters from its disk: up to 8 records, the most
 * recently saved first, each with this seat and the save slot it came
 * from. Kept for gdl_store_load's check. Returns how many. */
int gdl_store_mine(unsigned seat, unsigned char *recs);

/* The host's set for the seats in `seats` (a mask; the host, seat 0, is
 * always in): the eight slots split evenly between the seats in seat
 * order, any left over the host's, and each seat's records (as
 * gdl_store_mine gave them: recs[seat], nrecs[seat]) in its own slots, as
 * many as fit. Alone, the host's characters keep their own slots. Each
 * record is checked again; one with another seat, or a save slot twice,
 * is left out. prefs: the options, or NULL. Returns the set's length in
 * out (GDL_STORE_MAX bytes). */
size_t gdl_store_assign(unsigned char *out, const unsigned char *prefs, unsigned seats,
                        const unsigned char *const recs[4], const int nrecs[4]);

/* This console's options from its disk into prefs; 0 if it has none. */
int gdl_store_own_prefs(unsigned char prefs[GDL_PREFS_SIZE]);

/* Checks a set and serves it as T:\ and U:\ from now on. A slot this
 * seat owns must be empty and new (no origin), or hold one of the
 * characters gdl_store_mine read, exactly, from the save slot it came
 * from: so a host can't have this console save anything but its own
 * character over its own save slot. 0, or -1 for a set that isn't whole
 * and well formed. */
int gdl_store_load(const unsigned char *set, size_t len, unsigned seat);

int gdl_store_active(void);
/* The owner of a session slot (GDL_STORE_NOBODY when out of range). */
unsigned gdl_store_owner(int slot);
/* The game's character select (src/game/patches.txt, PlayerLoadSaveFile
 * and PlayerWriteSaveFile): player `plyr` may load or save slot `slot`;
 * in a session only its own console's slots. Always 1 outside one. */
int gdl_store_slot_ok(int plyr, int slot);

/* Files on T:\ and U:\ while the store is active (file.c, save.c). Paths
 * are Xbox paths; the store keeps at most 64 entries of up to 64 KB. */
typedef struct GdlMemFile GdlMemFile;
int gdl_store_claims(const char *xbox_path);
/* disposition as CreateFile's; *err gets the Win32 error (or 0, or
 * ERROR_ALREADY_EXISTS as CreateFile reports it). NULL when it fails. */
GdlMemFile *gdl_store_open(const char *xbox_path, int write, unsigned disposition, unsigned *err);
uint64_t gdl_store_size(GdlMemFile *f);
size_t gdl_store_read(GdlMemFile *f, uint64_t pos, void *buf, size_t n);
size_t gdl_store_write(GdlMemFile *f, uint64_t pos, const void *buf, size_t n);
/* Closes; a save slot's Game.xsv or the options written by this
 * console's own slot are put on its disk then. */
void gdl_store_close(GdlMemFile *f, int wrote);

/* Save folders (save.c). dir is a folder name (gdl_save_dir_name). */
int gdl_store_save_exists(char drive, const char *dir);
int gdl_store_save_create(char drive, const char *dir, const uint16_t *name); /* 0 or -1 */
int gdl_store_save_delete(char drive, const char *dir);                       /* 0 or -1 if none */
/* Calls fn for each save folder on the drive, in name order. */
void gdl_store_save_list(char drive, void (*fn)(const char *dir, void *ctx), void *ctx);
/* A file's bytes, up to max; how many, or -1 if there is none. */
int gdl_store_file(const char *xbox_path, unsigned char *buf, size_t max);

/* save.c: SHA-1 as the game's signatures, and a save written to this
 * console's own disk, into real slot `slot` (its Game.xsv and, if meta,
 * its SaveMeta.xbx), crash-safe. */
void gdl_save_sign(const void *data, size_t n, unsigned char out[20]);
int gdl_save_put_real(int slot, const unsigned char *meta, size_t meta_n, const unsigned char *xsv,
                      size_t xsv_n);
int gdl_save_put_real_file(const char *xbox_path, const unsigned char *data, size_t n);

#endif
