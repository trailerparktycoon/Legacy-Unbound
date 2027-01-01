/* Shared by the xapi sources and their tests; not part of the XDK API. */
#ifndef GDL_XAPI_INTERNAL_H
#define GDL_XAPI_INTERNAL_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define GDL_PATH_MAX 1024

/* Host file system (hostfs.c). Paths use '/' on every host. */
int gdl_host_is_dir(const char *path);
int gdl_host_is_file(const char *path);
int gdl_host_mkdir(const char *path);       /* 0 if made or already there */
int gdl_host_mkdirs(const char *path);      /* every missing parent too */
int gdl_host_remove_tree(const char *path); /* 0 if gone */
int64_t gdl_host_mtime(const char *path);   /* seconds since 1970, or 0 */
/* Calls fn for every entry but . and ..; stops early if fn returns nonzero. */
int gdl_host_list(const char *dir, int (*fn)(const char *name, int is_dir, void *ctx), void *ctx);
/* Appends name to dir/, matching an existing entry case-insensitively, so
 * Xbox paths work on case-sensitive hosts. Returns 1 if the entry exists. */
int gdl_host_join_ci(char *out, size_t n, const char *dir, const char *name);
/* gdl_host_join_ci for a folder that never changes (the disc): each
 * folder is listed once and kept, so a name costs no file system call
 * after that. Not thread-safe: the caller serialises. */
int gdl_host_join_ro(char *out, size_t n, const char *dir, const char *name);
int gdl_host_seek(FILE *f, int64_t pos);
int64_t gdl_host_size(FILE *f);

/* XDVDFS images (xiso.c). */
typedef struct GdlXiso {
    FILE *fp;
    uint64_t base; /* byte offset of the XDVDFS partition in the file */
    uint64_t size; /* the file's length when it was opened */
    uint32_t root_sector, root_size;
} GdlXiso;

typedef struct GdlXisoEntry {
    uint32_t sector, size;
    uint8_t attributes; /* 0x10: directory */
} GdlXisoEntry;

#define GDL_XISO_SECTOR 2048
#define GDL_XISO_ATTR_DIRECTORY 0x10

int gdl_xiso_open(GdlXiso *iso, const char *path);
/* The image at path for reading: fopen, or on Android "fd:N" (a descriptor
 * from the file picker) through a FILE of its own. */
FILE *gdl_xiso_fopen(const char *path);
void gdl_xiso_close(GdlXiso *iso);
/* Looks a '\' or '/' separated path up from the root, case-insensitively.
 * The empty path is the root. Returns 0 if found. */
int gdl_xiso_lookup(GdlXiso *iso, const char *path, GdlXisoEntry *out);
/* Calls fn for each entry of the directory dir (from gdl_xiso_lookup), in
 * the table's tree order; stops early if fn returns nonzero. Returns -1 if
 * dir isn't a readable directory. */
int gdl_xiso_list(GdlXiso *iso, const GdlXisoEntry *dir,
                  int (*fn)(const char *name, const GdlXisoEntry *e, void *ctx), void *ctx);
/* Reads n bytes of a file's data from offset pos. Returns 0 on success. */
int gdl_xiso_read(GdlXiso *iso, const GdlXisoEntry *file, uint64_t pos, void *buf, size_t n);
/* Whether every file the image lists is in it, from its folders alone (a
 * couple of hundred small reads). CUT: one lies past the image's end, so
 * its copy or download stopped early. DAMAGED: a folder can't be read. */
enum { GDL_XISO_WHOLE, GDL_XISO_CUT, GDL_XISO_DAMAGED };
int gdl_xiso_whole(GdlXiso *iso);

/* Path mapping (file.c). */
typedef enum GdlPathKind {
    GDL_PATH_HOST,  /* host_path is a file in the user folder or GDL_DISC_DIR */
    GDL_PATH_IMAGE, /* image_path is inside GDL_DISC_IMAGE */
} GdlPathKind;

typedef struct GdlPath {
    GdlPathKind kind;
    int disc;      /* D:\, read-only */
    char drive;    /* upper case */
    char host_path[GDL_PATH_MAX];
    char image_path[GDL_PATH_MAX];
} GdlPath;

/* 0 on success; -1 with SetLastError on a malformed path or no disc. */
int gdl_xapi_resolve(const char *xbox_path, GdlPath *out);

/* Copies a file: 0, or -1 with no part of a copy left. (Saves are put in
 * place whole by gdl_savebundle.h's gdl_save_*.) */
int gdl_host_copy(const char *from, const char *to);
/* 1, once, when the save file at host_path is about to be written for the
 * first time since its slot was deleted and made again: it starts from
 * nothing (save.c). */
int gdl_save_fresh(const char *host_path);
/* Goes up whenever the port changes a save or the user folder (file.c,
 * save.c), so save.c's list of saves knows when to read the folder again. */
unsigned gdl_xapi_saves_generation(void);
void gdl_xapi_saves_changed(void);
/* Rollback's barrier before a write (file.c), for file.c and save.c. */
void gdl_xapi_write_barrier(void);
const char *gdl_xapi_user_dir(void);
GdlXiso *gdl_xapi_disc_image(void);

/* Pad bindings (bindings.c): a comma-separated list of SDL key names (or
 * "Key 100", by scancode) to scancodes, or of SDL game controller names to
 * buttons (axis 0) and axes (axis 1). Return how many, or -1 - i when entry
 * i names nothing. */
int gdl_pad_parse_keys(const char *list, int *codes, int max);
int gdl_pad_parse_buttons(const char *list, int *axis, int *ids, int max);

/* One pad's state, as XInputGetState gives it. */
typedef struct GdlPadState {
    uint16_t buttons;
    uint8_t analog[8];
    int16_t lx, ly, rx, ry;
} GdlPadState;

/* A pad's own buttons, by SDL game controller button and axis number
 * (positions, Xbox names): 0 or 255, the triggers 0-255. */
#define GDL_PHYS_BUTTONS 32
#define GDL_PHYS_AXES 8
typedef struct GdlPhys {
    uint8_t button[GDL_PHYS_BUTTONS];
    uint8_t axis[GDL_PHYS_AXES];
} GdlPhys;

/* bindings.c: the game's controls from a player's pad buttons, and from
 * the keyboard's keys (SDL's key state array); the sticks are the
 * caller's. gdl_bind_xbox_phys gives the pad presses that make an Xbox pad
 * state with the default bindings (a pad script line as a real pad).
 * gdl_bind_holding: the port waits for a rebinding press and reads as
 * nothing pressed. */
void gdl_bind_pad(int player, const GdlPhys *ph, GdlPadState *st);
void gdl_bind_keys(const uint8_t *keys, int nkeys, int alt, GdlPadState *st);
void gdl_bind_xbox_phys(const GdlPadState *st, GdlPhys *ph);
int gdl_bind_holding(int port);
/* Forgets what was read from the settings, so the next use reads them
 * again (tests). */
void gdl_bind_reload(void);

/* pad.c, for rebinding: a port's pad buttons now (0 if it has none), and
 * the keyboard's state (NULL if there is no live keyboard). */
int gdl_pad_phys(int port, GdlPhys *ph);
const uint8_t *gdl_pad_keys(int *nkeys);

/* pad.c, here for its test: whether a pad's minus and plus (nonzero while
 * down) open the Switch's controller screen now: once per press of both,
 * and never in a network game (net). A press that began in one, or before
 * this run's first look at the pad (leaving a session starts the game
 * again, the two often still held), doesn't count: both are let go first.
 * *state is the pad's, 0 at first. */
int gdl_pad_setup_opens(int *state, int minus, int plus, int net);

#endif
