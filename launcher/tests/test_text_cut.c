/* Text that has to fit on a page (ui_font.c, ui_notes.c). A path or an error
 * longer than the page's own buffer is cut to its width all the same, with
 * its start and a path's file name kept and no letter halved, instead of
 * running off the page. In the release notes a heading's words stand as far
 * apart as bold ones in a paragraph. Real fonts, no window. */
#include "ui_draw.h"
#include "ui_font.h"
#include "ui_notes.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(c)                                                                  \
    do {                                                                          \
        if (!(c)) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); \
            failures++;                                                           \
        }                                                                         \
    } while (0)

#define W 640
#define H 80
#define PAGE 848 /* the widest text on a page */
#define DISC "Gauntlet Dark Legacy.iso"
#define ZHE "\xD0\xB6" /* a Cyrillic letter, two bytes */

static uint32_t px[W * H];
static UiCanvas cv;

/* Fits the page and has no half letter in it. */
static int tidy(const char *s)
{
    const unsigned char *p = (const unsigned char *)s;

    while (*p)
        if (*p < 0x80)
            p++;
        else if (p[0] == 0xD0 && p[1] == 0xB6)
            p += 2;
        else
            return 0;
    return ui_text_width(&cv, UI_REGULAR, 13, s) <= PAGE;
}

/* A path of about `bytes` bytes, the page's buffer of outsz with it. */
static void long_path(int bytes, int outsz, const char *letter)
{
    char path[1200], out[704], guard[64];
    const char *got;
    size_t n;
    int before = failures;

    strcpy(path, "C:/Games/");
    while ((int)strlen(path) < bytes - (int)strlen(DISC))
        strcat(path, letter);
    strcat(path, "/" DISC);
    memset(out, 1, sizeof out);
    memset(guard, 1, sizeof guard);

    got = ui_fit_mid(&cv, UI_REGULAR, 13, PAGE, path, out, outsz);
    n = strlen(got);
    CHECK(tidy(got));
    CHECK(strncmp(got, "C:/Games/", 9) == 0 && strstr(got, "...") != NULL);
    CHECK(n > strlen(DISC) && strcmp(got + n - strlen(DISC), DISC) == 0);
    got = ui_fit_end(&cv, UI_REGULAR, 13, PAGE, path, out, outsz);
    n = strlen(got);
    CHECK(tidy(got));
    CHECK(strncmp(got, "C:/Games/", 9) == 0);
    CHECK(n > 3 && strcmp(got + n - 3, "...") == 0);
    /* Nothing written past what the page gave. */
    CHECK(memcmp(out + outsz, guard, sizeof out - (size_t)outsz < sizeof guard ? sizeof out - (size_t)outsz
                                                                               : sizeof guard) == 0);
    if (failures != before)
        fprintf(stderr, "  (%d bytes, a buffer of %d)\n", (int)strlen(path), outsz);
}

/* The widest gap between two letters of a line of notes. */
static int word_gap(const char *notes)
{
    static const UiNotesStyle style = {14, 20, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFF000000u};
    int x, y, run = 0, gap = 0, seen = 0;

    for (x = 0; x < W * H; x++)
        px[x] = 0xFF000000u;
    ui_notes_draw(&cv, &style, notes, 10, 10, W - 20, H - 20, 0);
    for (x = 0; x < W; x++) {
        for (y = 0; y < H && px[y * W + x] == 0xFF000000u; y++)
            ;
        if (y == H) {
            run++;
            continue;
        }
        gap = seen && run > gap ? run : gap;
        seen = 1;
        run = 0;
    }
    return gap;
}

int main(void)
{
    static const int sizes[] = {200, 256, 300, 640};
    size_t i;

    ui_canvas_init(&cv, px, W, H, 1.0f);
    CHECK(ui_font_init() == 0);
    for (i = 0; i < sizeof sizes / sizeof *sizes; i++) {
        /* Just too long for the buffer, and far too long. */
        long_path(sizes[i] - 3, sizes[i], "m");
        long_path(sizes[i] + 40, sizes[i], "m");
        long_path(1000, sizes[i], "m");
        long_path(1000, sizes[i], ZHE);
        long_path(1001, sizes[i], ZHE);
    }
    CHECK(word_gap("# Troubleshooting fixes") >= word_gap("**Troubleshooting fixes**"));
    CHECK(word_gap("# Multiplayer Improvements") >= word_gap("**Multiplayer Improvements**"));

    if (failures) {
        fprintf(stderr, "text_cut: %d check(s) failed\n", failures);
        return 1;
    }
    printf("text_cut: ok\n");
    return 0;
}
