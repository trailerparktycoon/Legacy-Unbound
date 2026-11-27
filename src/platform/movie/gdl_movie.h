/* The movie decoder (docs/movies.md): an ASF file with WMV1 video and
 * WMA v2 audio, the format of every movie on the game's disc, through the
 * port's small LGPL FFmpeg build (tools/scripts/build_ffmpeg.py).
 *
 * The decoder only demuxes and decodes. Video frames come out as
 * A8R8G8B8 texels (alpha 0xFF) for the D3D layer's overlay, converted from
 * the decoder's YUV 4:2:0 on the CPU; audio comes out as interleaved
 * signed 16-bit stereo at the file's own rate. Times are in microseconds
 * from the start of the movie. What to show when, the sound and the skip
 * buttons are the player's (play.c).
 *
 * Built without FFmpeg (GDL_FFMPEG_DIR unset), gdl_movie_open always
 * fails and every movie is skipped, as before. */
#ifndef GDL_MOVIE_H
#define GDL_MOVIE_H

#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct GdlMovie GdlMovie;

typedef struct GdlMovieInfo {
    int width, height;     /* the video's size; 0 with no video stream */
    double fps;            /* its frame rate, 0 if the file doesn't say */
    int sample_rate;       /* the audio's rate; 0 with no audio stream */
    int64_t duration_us;   /* the file's duration, 0 if unknown */
} GdlMovieInfo;

/* 1 if this build can decode movies at all. */
int gdl_movie_available(void);

/* Opens a movie read from f, which the decoder takes over and closes. NULL
 * (f closed, a line on stderr) when the file isn't a movie it can decode. */
GdlMovie *gdl_movie_open(FILE *f, const char *name);
void gdl_movie_close(GdlMovie *m);
void gdl_movie_info(const GdlMovie *m, GdlMovieInfo *info);

/* Demuxes and decodes until at least `audio_frames` sample frames of
 * sound and `video_frames` pictures are waiting, or the file ends.
 * Returns 0, or -1 once nothing more will come (the end, or an error). */
int gdl_movie_fill(GdlMovie *m, int audio_frames, int video_frames);

/* Picture i of those waiting (0 is the next): 1 and its time, or 0 when
 * fewer are waiting. */
int gdl_movie_peek_video(const GdlMovie *m, int i, int64_t *pts_us);
/* Takes the next picture: into `texels` as width x height A8R8G8B8 rows
 * `pitch` bytes apart, or dropped when texels is NULL. 0 on success. */
int gdl_movie_take_video(GdlMovie *m, uint32_t *texels, int pitch);

/* Sound waiting, in stereo sample frames. */
int gdl_movie_audio_waiting(const GdlMovie *m);
/* Takes up to `frames` stereo sample frames into out; the number taken. */
int gdl_movie_take_audio(GdlMovie *m, int16_t *out, int frames);

/* 1 once the file has ended and nothing decoded is left waiting. */
int gdl_movie_done(const GdlMovie *m);

/* Totals for the log: pictures decoded, and the time spent decoding and
 * converting them and the sound, in microseconds. */
void gdl_movie_stats(const GdlMovie *m, int *video_frames, int64_t *decode_us, int64_t *convert_us);

/* YUV 4:2:0 (BT.601, studio range, as WMV1 is) to A8R8G8B8. Exposed for
 * the tests. */
void gdl_movie_yuv420_to_argb(const uint8_t *y, int ypitch, const uint8_t *u, int upitch, const uint8_t *v,
                              int vpitch, int w, int h, uint32_t *out, int pitch);

#ifdef __cplusplus
}
#endif

#endif
