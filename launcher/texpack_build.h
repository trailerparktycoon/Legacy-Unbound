/* Building an HD texture pack from the player's disc (docs/hd-textures.md):
 * read every texture, upscale them 4x with Real-ESRGAN's ncnn upscaler on
 * the GPU, then pack them as BC7 with their mips. No UI; the launcher's
 * page and its --cli both run it, the page on a thread. */
#ifndef TEXPACK_BUILD_H
#define TEXPACK_BUILD_H

#include <stdint.h>
#include <stdio.h>

/* The upscaler's models the launcher offers. */
typedef struct TpModel {
    const char *name;  /* the ncnn model, and the cache folder */
    const char *label; /* for people */
    const char *brief; /* a few letters, for the review screen */
} TpModel;
extern const TpModel tp_models[];
extern const int tp_nmodels;

/* The HD texture styles players pick from (docs/hd-textures.md): each is
 * the shipped picks with a few lines over them, so the styles can't drift
 * apart. The first is the default; a pack records its style's index in its
 * header's flags (TP_STYLE_MASK). More can be added at the end. */
typedef struct TpStyle {
    const char *name;  /* gdl.ini's [video] hd_style, GDL_HD_STYLE */
    const char *label; /* for people */
    const char *lines; /* choices lines over the shipped picks ("" for none) */
    const char *model; /* a model the launcher carries for it, or NULL */
} TpStyle;
extern const TpStyle tp_styles[];
extern const int tp_nstyles;
#define TP_STYLE_MASK 0xffu
/* A style by its name (case ignored), or 0 (the default) for any other. */
int tp_style_index(const char *name);

typedef struct TpBuildOpts {
    const char *disc_dir;     /* the extracted disc, or its image */
    const char *out_path;     /* the pack to write */
    const char *work_dir;     /* the upscaled images, kept between builds */
    const char *upscaler_dir; /* realesrgan-ncnn-vulkan and its models/ */
    const char *model;        /* the default model (tp_models) */
    const char *choices;      /* optional: per-folder or per-texture models */
    const char *choices_base; /* optional: picks the file's lines override (text) */
    int style;                /* tp_styles: its lines go over choices_base, under the file */
    int scale;                /* 4 (the PC) or 2 (the Switch) */
    const char *from_pack;    /* optional: a bigger pack to take the levels from */
} TpBuildOpts;

enum { TP_READING, TP_UPSCALING, TP_PACKING, TP_DONE };

/* Written by the build, read by whoever watches it. */
typedef struct TpProgress {
    volatile int cancel; /* set to stop */
    volatile int stage;  /* TP_* */
    volatile int done, total;
    volatile int finished; /* the build returned */
    int result;            /* 0 ok, -1 failed, 1 cancelled */
    char err[512];
    uint64_t bytes; /* the pack's size */
    int textures;   /* in the pack */
} TpProgress;

/* For the review screen: one texture's upscaler input (dir/rgb and dir/a,
 * bled and padded as the build does it); upscaling a folder of them with
 * one model (in to out, 0 ok, 1 cancelled, -1 failed); and one result as
 * 4x RGBA with its border cropped off (malloc'd, or NULL). */
int tp_write_prep(const char *dir, uint64_t key, const unsigned char *rgba, int w, int h, int opaque);
int tp_upscale_dir(const char *upscaler_dir, const char *model, const char *in, const char *out,
                   const char *log, volatile int *cancel);
unsigned char *tp_load_upscaled(const char *dir, uint64_t key, int w, int h, int opaque);

/* Builds the pack. 0 on success, 1 if cancelled, -1 with pr->err set. */
int tp_build(const TpBuildOpts *o, TpProgress *pr);

/* The upscaler's program in dir, or "" when it isn't there; and whether
 * the named model's files are there too. */
const char *tp_upscaler_exe(const char *dir);
int tp_has_model(const char *dir, const char *model);

/* Downloads the upscaler and the models into dir (curl and tar, which
 * Windows 10 and later have). 0 on success, else why in err. */
int tp_fetch_upscaler(const char *dir, volatile int *cancel, char *err, int errsz);

/* Makes a folder and those above it. */
void tp_mkdirs(const char *path);

/* Files under a folder. */
int tp_count_files(const char *dir);

/* Bytes under a folder (the cache), and deleting it. */
uint64_t tp_dir_bytes(const char *dir);
int tp_dir_delete(const char *dir);

/* Opens a choices file for reading, past the byte order mark some Windows
 * editors begin a file with. NULL if there is none. */
FILE *tp_open_choices(const char *path);

/* Moves tmp over path. 0 on success. */
int tp_replace_file(const char *tmp, const char *path);
/* Copies a file. 0 on success. */
int tp_copy_file(const char *from, const char *to);
/* A memory card with a switch folder on it: "E:" on Windows, else where it
 * is mounted ("/Volumes/CARD", "/run/media/deck/CARD"). "" for none. */
void tp_find_sd_card(char *out, int n);

/* A pack's header: textures and scale, or -1 if path isn't a pack. */
int tp_pack_info(const char *path, int *count, int *scale, uint64_t *bytes);
/* The style a pack was built with (tp_styles), or -1 if path isn't a pack. */
int tp_pack_style(const char *path);

/* Writes the models the launcher carries (TpStyle.model) into dir/models
 * where they are missing or differ. 0 on success. */
int tp_install_models(const char *dir);

#endif
