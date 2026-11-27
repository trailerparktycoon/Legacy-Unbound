/* The movie decoder for a build without FFmpeg (GDL_FFMPEG_DIR unset):
 * nothing opens, so the player skips every movie, as the port always did
 * before it had a decoder (gdl_movie.h). */
#include "gdl_movie.h"

#include <string.h>

int gdl_movie_available(void)
{
    return 0;
}

GdlMovie *gdl_movie_open(FILE *f, const char *name)
{
    (void)name;
    if (f)
        fclose(f);
    return NULL;
}

void gdl_movie_close(GdlMovie *m)
{
    (void)m;
}

void gdl_movie_info(const GdlMovie *m, GdlMovieInfo *info)
{
    (void)m;
    memset(info, 0, sizeof(*info));
}

int gdl_movie_fill(GdlMovie *m, int audio_frames, int video_frames)
{
    (void)m;
    (void)audio_frames;
    (void)video_frames;
    return -1;
}

int gdl_movie_peek_video(const GdlMovie *m, int i, int64_t *pts_us)
{
    (void)m;
    (void)i;
    (void)pts_us;
    return 0;
}

int gdl_movie_take_video(GdlMovie *m, uint32_t *texels, int pitch)
{
    (void)m;
    (void)texels;
    (void)pitch;
    return -1;
}

int gdl_movie_audio_waiting(const GdlMovie *m)
{
    (void)m;
    return 0;
}

int gdl_movie_take_audio(GdlMovie *m, int16_t *out, int frames)
{
    (void)m;
    (void)out;
    (void)frames;
    return 0;
}

int gdl_movie_done(const GdlMovie *m)
{
    (void)m;
    return 1;
}

void gdl_movie_stats(const GdlMovie *m, int *video_frames, int64_t *decode_us, int64_t *convert_us)
{
    (void)m;
    if (video_frames)
        *video_frames = 0;
    if (decode_us)
        *decode_us = 0;
    if (convert_us)
        *convert_us = 0;
}
