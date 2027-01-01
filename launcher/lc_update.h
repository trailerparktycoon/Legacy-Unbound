/* The launcher's updates (docs/updater.md): look for a newer release, then
 * download its Windows zip into update\ next to the launcher, check it
 * against SHA256SUMS, unpack its files there (lc_zip.h), and swap them in.
 * Only the files in lc_update_files are ever written; saves, gdl.ini and
 * everything else in the user folder are never touched. */
#ifndef LC_UPDATE_H
#define LC_UPDATE_H

#include "gdl_update.h"

enum { LU_IDLE, LU_CHECKING, LU_NONE, LU_AVAILABLE, LU_APPLYING, LU_DONE, LU_FAILED };

typedef struct LcUpdate {
    volatile int state;
    char version[64]; /* the newer release's, once LU_AVAILABLE */
    char err[512];
    volatile long long got, total; /* the file being downloaded */
    volatile int file, files;      /* which file of how many */
    char applied[512];             /* the files swapped in, for the log */
    GdlRelease rel;
} LcUpdate;

/* macOS (docs/macos.md): the release's one asset for the Mac, the app zipped
 * with ditto, and the app's name in it and on disk. */
#define LC_MAC_ASSET "legacy-unbound-macos-arm64.zip"
#define LC_MAC_APP "Legacy Unbound.app"
/* Windows: the release's one asset for the PC (tools/release.py's WIN_ZIP),
 * and the folder its files are in. */
#define LC_WIN_ASSET "legacy-unbound-windows-x64.zip"
#define LC_WIN_TOP "Legacy Unbound"

/* The release files the PC install may take, and nothing else. */
extern const char *const lc_update_files[];

/* Why the launcher wouldn't look by itself (a dev build, [update] check =
 * 0, no HTTP), or NULL when it would. */
const char *lc_update_off(void);
/* Removes what an update left: the swapped-out files' .old copies (one is
 * the launcher that ran the update) and a broken-off update\ folder. An .old
 * whose file is missing, from an update cut off in its swap, is put back. */
void lc_update_cleanup(void);
/* Fetches the feed: LU_AVAILABLE or LU_NONE, or LU_FAILED with err. */
int lc_update_check(LcUpdate *u);
/* After LU_AVAILABLE: downloads and checks the release, then swaps it in
 * (LU_DONE), or leaves the install as it was (LU_FAILED). */
int lc_update_apply(LcUpdate *u);
/* Notify mode (the build's, or GDL_UPDATE_MODE=notify for tests):
 * a newer release is only announced, with its page; apply refuses. */
int lc_update_notify_only(void);
/* The release's page (html_url), or "" when the feed gave none. */
const char *lc_update_page(const LcUpdate *u);
/* Starts the (new) launcher again. 0 on success. */
int lc_update_restart(char *err, int errsz);

#endif
