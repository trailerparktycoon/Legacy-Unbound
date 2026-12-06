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
/* The game files: an extracted folder (GDL_DISC_DIR, else disc next to the
 * launcher, else assets/disc under the root) or a disc image
 * (GDL_DISC_IMAGE, else gdl.iso next to the launcher; "" when there is
 * none). lc_has_disc_dir: the folder has default.xbe; lc_has_disc: that
 * or the image. lc_disc_where: the one Play uses. lc_hd_disc: the one the
 * HD textures read, the folder or else an image lc_image_ok takes ("" when
 * neither). lc_disc_video_only: no game files, and the disc folder holds
 * only VIDEO_TS, the video part a PC's DVD drive shows of the disc.
 * lc_disc_help: where a player puts them, in a sentence (or why VIDEO_TS
 * isn't them). */
const char *lc_disc_dir(void);
const char *lc_disc_image(void);
int lc_has_disc_dir(void);
int lc_has_disc(void);
/* 1 when the image is an Xbox disc with default.xbe at its root (xiso.c). */
int lc_image_ok(const char *path);
const char *lc_disc_where(void);
const char *lc_hd_disc(void);
int lc_disc_video_only(void);
const char *lc_disc_help(void);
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
 * the files of the folder in use copied there when it has no gdl.ini yet
 * (a copy; the old folder stays), then portable.txt written or removed and
 * the settings read again. 0 on success; what happened, or why not, in msg. */
const char *lc_portable_game_dir(void);
int lc_portable_on(void);
int lc_portable_locked(void);
int lc_portable_set(int on, char *msg, int msgsz);

#endif
