/* A game build's run files (src/game/run_dir.c): the folder exit-state.txt,
 * missing.txt, fatal.txt, crash-*.txt and previous-run.log go in. The
 * Switch's is sdmc:/switch/gdl; the PC's, Linux's and the Mac's is the
 * settings folder, with gdl.ini, last-run.log and the desync reports. */
#ifndef GDL_RUN_H
#define GDL_RUN_H

#ifdef __cplusplus
extern "C" {
#endif

/* The crash and desync reports kept (the newest). */
#define GDL_RUN_KEEP 5

/* The folder (made if it isn't there), without a trailing slash. */
const char *gdl_run_dir(void);
/* The folder and leaf, in one of four buffers so a call can use two. */
const char *gdl_run_path(const char *leaf);
/* Removes all but the newest GDL_RUN_KEEP crash-*.txt and desync-*.txt. */
void gdl_run_prune(void);
/* At start, before the log is opened again: log becomes previous-run.log,
 * so the run before a crash still has its log when this one reports it.
 * Not for headless runs or one started again after a netplay session. */
void gdl_run_keep_log(const char *log);
/* What a normal exit writes in exit-state.txt: "clean", unless the run set
 * another word, as "no game data" when the disc couldn't be used. */
extern const char *gdl_run_exit_state;

#ifdef __cplusplus
}
#endif

#endif
