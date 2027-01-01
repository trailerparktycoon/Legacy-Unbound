/* The movie player's sound (play.c) for every rate a movie's header can
 * give: what is written ahead is written, and the loop that writes it ends
 * (ctest's time limit is the check). No game files, no decoder. */
#include "../play.c"

void ReadControls(void) {}
void ControlsUpdate(void) {}
int any_level(int mask) { (void)mask; return 0; }

/* A movie that is only silence. */
int gdl_movie_available(void) { return 1; }
GdlMovie *gdl_movie_open(FILE *f, const char *name) { (void)f; (void)name; return NULL; }
void gdl_movie_close(GdlMovie *m) { (void)m; }
void gdl_movie_info(const GdlMovie *m, GdlMovieInfo *info) { (void)m; memset(info, 0, sizeof(*info)); }
int gdl_movie_fill(GdlMovie *m, int a, int v) { (void)m; (void)a; (void)v; return -1; }
int gdl_movie_peek_video(const GdlMovie *m, int i, int64_t *t) { (void)m; (void)i; (void)t; return 0; }
int gdl_movie_take_video(GdlMovie *m, uint32_t *t, int pitch) { (void)m; (void)t; (void)pitch; return -1; }
int gdl_movie_audio_waiting(const GdlMovie *m) { (void)m; return 0; }
int gdl_movie_take_audio(GdlMovie *m, int16_t *out, int n) { (void)m; (void)out; (void)n; return 0; }
void gdl_movie_stats(const GdlMovie *m, int *n, int64_t *d, int64_t *c) { (void)m; *n = 0; *d = *c = 0; }

int main(void)
{
    static const int rates[] = {-1, 0, 1, 3, 4, 9, 10, 99, 100, 999, 1000, 8000, 22050, 44100, 48000, 50000};
    size_t i;
    int bad = 0;

    for (i = 0; i < sizeof(rates) / sizeof(rates[0]); i++) {
        MovieSound s;
        int n = rates[i] / 10, open = sound_open(&s, rates[i]) == 0;
        int16_t *tmp = open ? (int16_t *)malloc(sizeof(int16_t) * 2 * (size_t)(n > 0 ? n : 1)) : NULL;

        printf("play_sound: %d Hz: %s\n", rates[i], open ? "played" : "no sound");
        fflush(stdout);
        if (tmp) {
            sound_feed(&s, NULL, tmp, n);
            if (s.written < (uint64_t)rates[i] * AUDIO_AHEAD_MS / 1000)
                bad = 1;
        }
        if (open != (rates[i] >= 1000))
            bad = 1;
        free(tmp);
        sound_close(&s);
    }
    printf("play_sound: %s\n", bad ? "FAIL" : "ok");
    return bad;
}
