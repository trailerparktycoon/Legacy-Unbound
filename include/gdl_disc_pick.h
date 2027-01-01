/* The player's own game files, whatever they are called
 * (src/platform/sdl/disc_pick.c): a disc image or a folder of the files
 * extracted from one, picked once (the launcher's Game files card, the
 * start screen's Game files page) and kept in gdl.ini ([game] disc), or
 * found next to the game. No file has to have a set name. */
#ifndef GDL_DISC_PICK_H
#define GDL_DISC_PICK_H

#include <stddef.h>
#include <stdint.h>

/* What a path is. */
enum {
    GDL_DISC_OK,
    GDL_DISC_GONE,       /* it doesn't open */
    GDL_DISC_NOT_XBOX,   /* not an Xbox disc image with a game on it, or a folder without default.xbe */
    GDL_DISC_OTHER_GAME, /* another Xbox game */
    GDL_DISC_NOT_US,     /* the game, but not the US release */
    GDL_DISC_CUT         /* the game, but the end of the image is missing */
};

/* Reads the image's or folder's default.xbe header: its title and region.
 * An image must also be long enough for every file it lists. */
int gdl_disc_check(const char *path);
/* Why a path can't be used, in a sentence ("" for GDL_DISC_OK). */
const char *gdl_disc_check_text(int r);
/* What the start screen says after the game stopped over one of its files. */
#define GDL_DISC_LOST_TEXT \
    "The game stopped: one of its files couldn't be read. Is the drive or card with your game files still in? If it " \
    "is, copy them again."
int gdl_disc_is_folder(const char *path);
/* 1 when name ends in .iso or .xiso, in any case. */
int gdl_disc_image_name(const char *name);
/* The first image of the game in dir by name, an old install's gdl.iso
 * before any other; 1 with its path in out. */
int gdl_disc_image_in(const char *dir, char *out, size_t n);

/* Where the game files are. picked is gdl.ini's [game] disc (NULL or ""
 * none); base the game's folder with its trailing separator. In order:
 * the picked one, base's disc folder, an image in base. 1 a folder, its
 * path in out; 2 an image; 0 neither. */
int gdl_disc_locate(const char *base, const char *picked, char *out, size_t n);

/* A folder's entries for a picker, folders first, then images, each by
 * name; hidden ones and other files left out. Returns how many (at most
 * max: folders are left out before images), or -1 when the folder can't be
 * read. */
typedef struct GdlDiscEntry {
    char name[256];
    int is_dir;
    int64_t size; /* an image's */
} GdlDiscEntry;
int gdl_disc_list(const char *dir, GdlDiscEntry *out, int max);
/* The folders and images of one folder the picker takes: about 1 MB. */
#define GDL_DISC_LIST_MAX 4096

/* The places a picker starts from: the game's folder, the player's own
 * folders, the drives or cards. Returns how many. */
typedef struct GdlDiscPlace {
    char label[96];
    char path[1024];
} GdlDiscPlace;
int gdl_disc_places(const char *base, GdlDiscPlace *out, int max);
/* Linux: adds the drives and cards in table (/proc/self/mounts), whatever is
 * mounted under /run/media, /media or /mnt, to the n places in out; returns
 * how many there are then. By the table, not by the folders there: SteamOS
 * has mounted the Deck's card both at /run/media/mmcblk0p1 and at
 * /run/media/deck/<its name>. prefix goes before those three (tests), or "". */
int gdl_disc_mounts(const char *table, const char *prefix, GdlDiscPlace *out, int n, int max);

/* Images of the game in the usual spots (the game's folder, Downloads and
 * Desktop, or on the Switch the SD card two folders deep), for at most
 * about ms milliseconds. Returns how many paths went in out. */
int gdl_disc_search(const char *base, char (*out)[1024], int max, int ms);

/* A path in UTF-8 for showing (Windows keeps it in the system's own code
 * page, as fopen takes it). */
const char *gdl_disc_shown(const char *path, char *out, size_t n);
/* path's own name in UTF-8 for a message, a long one cut short: a whole
 * path has no space for the line to wrap at. */
const char *gdl_disc_name(const char *path, char *out, size_t n);

/* path's folder and name joined / its parent folder (0 at the top). */
void gdl_disc_join(char *out, size_t n, const char *dir, const char *name);
int gdl_disc_parent(char *path);

#endif
