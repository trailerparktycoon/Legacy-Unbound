/* The movie decoder (gdl_movie.h) on the clips tests/make_clip.py makes:
 * every picture comes out in order at the clip's rate, in the clip's
 * colour, with the clip's length of sound; a cut-off file ends early and
 * cleanly; a file that is no movie, and a missing one, fail to open. Plus
 * the YUV conversion on known values. Exit 77 (skipped) when the build has
 * no FFmpeg or the host had no ffmpeg program to make the clips. */
#include "gdl_movie.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(c)                                                         \
    do {                                                                 \
        if (!(c)) {                                                      \
            fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #c); \
            failures++;                                                  \
        }                                                                \
    } while (0)

static int near(int a, int b, int tol)
{
    return a - b <= tol && b - a <= tol;
}

static void test_yuv(void)
{
    uint8_t y[4] = {16, 235, 81, 145}, u[1] = {128}, v[1] = {128};
    uint8_t ry[2] = {81, 81}, ru[1] = {90}, rv[1] = {240};
    uint32_t out[4];

    /* Black and white at the ends of studio range; grey keeps R = G = B. */
    gdl_movie_yuv420_to_argb(y, 4, u, 1, v, 1, 2, 1, out, 16);
    CHECK(out[0] == 0xFF000000u);
    CHECK(out[1] == 0xFFFFFFFFu);
    /* BT.601 red (Y 81, U 90, V 240) is RGB 255, 0, 0 within a step. */
    gdl_movie_yuv420_to_argb(ry, 2, ru, 1, rv, 1, 2, 1, out, 8);
    CHECK(near((int)(out[0] >> 16 & 0xFF), 255, 2) && near((int)(out[0] >> 8 & 0xFF), 0, 2) &&
          near((int)(out[0] & 0xFF), 0, 2));
    CHECK((out[0] >> 24) == 0xFF && out[1] == out[0]);
}

static FILE *open_in(const char *dir, const char *name)
{
    char path[1024];

    snprintf(path, sizeof(path), "%s/%s", dir, name);
    return fopen(path, "rb");
}

/* Decodes the whole movie; returns the pictures, the sound frames, and
 * whether the times only went up. */
static void play_all(GdlMovie *m, int *pictures, int *sound, int *in_order, int64_t *first_pts, int64_t *last_pts,
                     uint32_t *texels, int pitch)
{
    int16_t pcm[4096 * 2];
    int64_t prev = -1, pts;
    int guard = 0;

    *pictures = *sound = 0;
    *in_order = 1;
    while (!gdl_movie_done(m) && guard++ < 100000) {
        gdl_movie_fill(m, 4096, 1);
        while (gdl_movie_peek_video(m, 0, &pts)) {
            if (pts <= prev)
                *in_order = 0;
            if (*pictures == 0)
                *first_pts = pts;
            prev = pts;
            CHECK(gdl_movie_take_video(m, *pictures == 0 ? texels : NULL, pitch) == 0);
            (*pictures)++;
        }
        for (;;) {
            int n = gdl_movie_take_audio(m, pcm, 4096);
            if (n <= 0)
                break;
            *sound += n;
        }
    }
    *last_pts = prev;
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    GdlMovieInfo info;
    GdlMovie *m;
    FILE *f;
    int pictures, sound, in_order, decoded;
    int64_t first = 0, last, decode_us, convert_us;
    uint32_t *texels;

    /* movie_test --probe <file>: what the decoder makes of a movie (the
     * player's own, read in place; nothing is copied or written). */
    if (argc > 2 && strcmp(argv[1], "--probe") == 0) {
        f = fopen(argv[2], "rb");
        m = f ? gdl_movie_open(f, argv[2]) : NULL;
        if (!m)
            return 1;
        gdl_movie_info(m, &info);
        texels = (uint32_t *)calloc((size_t)info.width * (size_t)info.height, 4);
        play_all(m, &pictures, &sound, &in_order, &first, &last, texels, info.width * 4);
        gdl_movie_stats(m, &decoded, &decode_us, &convert_us);
        printf("%s: %dx%d %.2f fps %d Hz %.3f s: %d pictures (%d decoded) %.3f-%.3f s%s, %.3f s of sound; "
               "decode %.3f ms a picture\n",
               argv[2], info.width, info.height, info.fps, info.sample_rate, info.duration_us / 1e6, pictures,
               decoded, first / 1e6, last / 1e6, in_order ? "" : " OUT OF ORDER",
               info.sample_rate ? (double)sound / info.sample_rate : 0.0,
               decoded ? decode_us / 1000.0 / decoded : 0.0);
        free(texels);
        gdl_movie_close(m);
        return 0;
    }
    test_yuv();
    if (!gdl_movie_available()) {
        printf("movie_test: no FFmpeg in this build; skipped\n");
        return failures ? 1 : 77;
    }
    f = open_in(dir, "clip.wmv");
    if (!f) {
        printf("movie_test: no clip in %s (no ffmpeg program to make one); skipped\n", dir);
        return failures ? 1 : 77;
    }

    m = gdl_movie_open(f, "clip.wmv");
    CHECK(m != NULL);
    if (!m)
        return 1;
    gdl_movie_info(m, &info);
    CHECK(info.width == 320 && info.height == 240);
    CHECK(info.fps > 29.9 && info.fps < 30.1);
    CHECK(info.sample_rate == 44100);
    CHECK(info.duration_us > 1800000 && info.duration_us < 2300000);
    texels = (uint32_t *)calloc(320 * 240, 4);
    play_all(m, &pictures, &sound, &in_order, &first, &last, texels, 320 * 4);
    printf("movie_test: %d pictures from %lld to %lld us; %d sound frames\n", pictures, (long long)first,
           (long long)last, sound);
    /* 2 s at 30 fps: 59 frame times from the first picture to the last
     * (ASF times are whole milliseconds), the first near the start. */
    CHECK(near(pictures, 60, 1));
    CHECK(in_order);
    CHECK(first >= 0 && first < 100000);
    CHECK(near((int)((last - first) / 1000), 1967, 40));
    /* 2 s of sound at 44.1 kHz, give or take the codec's frame. */
    CHECK(near(sound, 88200, 4096));
    /* Solid red, as encoded and decoded (4:2:0, studio range). */
    {
        uint32_t c = texels[120 * 320 + 160];
        int r = (int)(c >> 16 & 0xFF), g = (int)(c >> 8 & 0xFF), b = (int)(c & 0xFF);
        printf("movie_test: centre texel %08X\n", (unsigned)c);
        CHECK((c >> 24) == 0xFF);
        CHECK(r > 230 && g < 30 && b < 30);
    }
    gdl_movie_stats(m, &decoded, &decode_us, &convert_us);
    CHECK(decoded == pictures);
    printf("movie_test: decode %.3f ms a picture\n", decoded ? (double)decode_us / 1000.0 / decoded : 0.0);
    CHECK(gdl_movie_fill(m, 1, 1) == -1);
    gdl_movie_close(m);

    /* Cut off half way: fewer pictures, no crash, and it ends. */
    f = open_in(dir, "short.wmv");
    CHECK(f != NULL);
    m = f ? gdl_movie_open(f, "short.wmv") : NULL;
    if (m) {
        play_all(m, &pictures, &sound, &in_order, &first, &last, texels, 320 * 4);
        printf("movie_test: cut-off file: %d pictures\n", pictures);
        CHECK(pictures > 0 && pictures < 60);
        CHECK(gdl_movie_done(m));
        gdl_movie_close(m);
    }

    /* Not a movie; and no file at all. */
    f = open_in(dir, "junk.wmv");
    CHECK(f != NULL);
    CHECK(gdl_movie_open(f, "junk.wmv") == NULL);
    CHECK(gdl_movie_open(NULL, "missing.wmv") == NULL);
    gdl_movie_close(NULL);

    free(texels);
    if (failures)
        fprintf(stderr, "movie_test: %d failure(s)\n", failures);
    else
        printf("movie_test: ok\n");
    return failures ? 1 : 0;
}
