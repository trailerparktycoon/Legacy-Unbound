/* The launcher's jobs, with no UI: where the game and its files are, what
 * this PC has, and starting the game. The GUI and the CLI both call these. */
#ifndef LAUNCHER_CORE_H
#define LAUNCHER_CORE_H

typedef struct LcHardware {
    char renderer[128]; /* the GL renderer string, or "" */
    int screen_w, screen_h, hz; /* the desktop, in real pixels; 0 unknown */
} LcHardware;

/* The folder the launcher runs from, and the checkout or install above it
 * (the first folder up that holds play.bat). */
const char *lc_exe_dir(void);
const char *lc_root(void);
/* macOS: the app bundle the launcher runs from (".../Legacy Unbound.app"),
 * or "" outside one and on other systems (docs/macos.md). */
const char *lc_app_bundle(void);
/* The game files (gdl_disc_pick.h), an extracted folder or a disc image of
 * any name: GDL_DISC_DIR or GDL_DISC_IMAGE, else the one the player picked
 * (lc_disc_set), else disc next to the launcher, else assets/disc under the
 * root, else an image of the game next to the launcher. lc_disc_dir: the
 * folder (where disc/ would be when there is none); lc_disc_image: the
 * image, "" when it isn't one. lc_has_disc_dir: they are a folder;
 * lc_has_disc: they are there. lc_disc_where: the one Play uses. lc_hd_disc:
 * the one the HD textures read ("" when it isn't the game).
 * lc_disc_video_only: no game files, and the disc folder holds only
 * VIDEO_TS, the video part a PC's DVD drive shows of the disc. lc_disc_lost:
 * the name of the player's pick when it can't be used now, with
 * gdl_disc_check's answer in why, else ""; it stays picked, and other game
 * files may have been found. lc_disc_help: what is wrong and what a player
 * does about it, in a sentence or two. */
const char *lc_disc_dir(void);
const char *lc_disc_image(void);
int lc_has_disc_dir(void);
int lc_has_disc(void);
/* 1 when the image is an Xbox disc with default.xbe at its root (xiso.c). */
int lc_image_ok(const char *path);
const char *lc_disc_where(void);
const char *lc_hd_disc(void);
int lc_disc_video_only(void);
const char *lc_disc_lost(int *why);
const char *lc_disc_help(void);
/* The files are looked for at the first of these questions, then again only
 * here: asked when the player waits for the answer (Play, and lc_hd_disc),
 * else when a look isn't felt (the window is back in front). One can take
 * 40 seconds with the pick on a network machine that is off. lc_disc_due:
 * whether to look, the last look having taken took ms and ended ago ms ago:
 * never within a second, and a slow look is repeated unasked only after 20
 * times as long. lc_disc_known: they have been looked for. */
void lc_disc_again(int asked);
int lc_disc_due(int asked, unsigned took, unsigned ago);
int lc_disc_known(void);
/* The player's pick, kept in gdl.ini ([game] disc); "" forgets it. Returns
 * gdl_disc_check's answer, and keeps it only for GDL_DISC_OK, as a whole
 * path; -1 when gdl.ini can't be written. */
int lc_disc_set(const char *path);
/* Where an install's game files go: the launcher's folder, or on a Mac the
 * one the app is in. */
const char *lc_install_dir(void);
/* The game: GDL_EXE, else gdl.exe next to the launcher (a release
 * install's 64-bit build), else gdlboot.exe next to it or in the builds
 * play.bat looks in; "" when there is none. */
const char *lc_game_exe(void);

/* The display, and the GL renderer when probe_gpu (a hidden window). A
 * fixed typical PC when typical, for screenshots. */
void lc_hardware(LcHardware *hw, int probe_gpu, int typical);
/* The frame rate the game's vsync gives at this refresh (60 Hz: 30), or
 * 0 when no rate comes within 3% of 29.4 (src/platform/sdl/platform.c). */
double lc_vsync_fps(int hz);

/* Starts the game as play.bat does, its output to last-run.log in the
 * user folder. 0 on success; else why in err. */
int lc_play(char *err, int errsz, int wait, int *exit_code);

/* HD textures (docs/hd-textures.md): the user folder (gdl.ini's), the
 * upscaler (GDL_UPSCALER_DIR, else upscaler/ next to the launcher), the
 * upscaled images kept between builds, and the packs: the PC's next to
 * gdl.ini, where the game looks, and the Switch's in switch-sd/ laid out as
 * the SD card is (switch/gdl/hd-textures.gtp). */
const char *lc_user_dir(void);
const char *lc_upscaler_dir(void);
const char *lc_hd_work_dir(void);
const char *lc_hd_pack(int nx);

/* Portable mode (gdl_portable.h): the game's folder ("" unknown); on when
 * portable.txt is there; locked when GDL_USER_DIR comes from outside, which
 * wins. lc_portable_set switches it: the new folder is made and tested,
 * the files of the folder in use copied there, or only the saves or the
 * settings when it has the other (all or nothing, lc_copy.h; the old folder
 * stays), then portable.txt written or removed and the settings read again.
 * Saves of its own stay in use, and the ones in use before are left there
 * as a .lus file. 0 on success; what happened, or why not, in msg. */
const char *lc_portable_game_dir(void);
int lc_portable_on(void);
int lc_portable_locked(void);
int lc_portable_set(int on, char *msg, int msgsz);

#endif
