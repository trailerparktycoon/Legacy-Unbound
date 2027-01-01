/* The rasterizer (ui_draw.c): colors mixed by run come out as each pixel
 * rounded on its own, coverage is the area a shape covers, light fades
 * evenly, and no fill leaves anything behind for the next. */
#include "ui_draw.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(c)                                                                  \
    do {                                                                          \
        if (!(c)) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); \
            failures++;                                                           \
        }                                                                         \
    } while (0)

/* src over dst by a / 255, rounded to nearest (255 is odd: never a tie). */
static unsigned mixed(unsigned src, unsigned dst, unsigned a)
{
    return (2 * (src * a + dst * (255 - a)) + 255) / 510;
}

/* Every alpha over every channel value, in a run longer than any SIMD step
 * and starting off its alignment. */
static void test_mix(void)
{
    enum { N = 259 };
    static uint32_t px[N];
    unsigned a, s;
    int i, bad = 0;
    UiCanvas c;

    ui_canvas_init(&c, px, N, 1, 1.0f);
    for (a = 0; a < 256; a++)
        for (s = 0; s < 256; s += a % 16 ? 51 : 1) {
            uint32_t color = a << 24 | s << 16 | (255 - s) << 8 | (s ^ 0x55);
            for (i = 0; i < N; i++)
                px[i] = 0xFF000000u | (uint32_t)(i & 255) << 16 | (uint32_t)(255 - (i & 255)) << 8 | (uint32_t)(i * 7 & 255);
            ui_rect(&c, 1, 0, N - 2, 1, color);
            CHECK(px[0] == (0xFF000000u | 255u << 8) && (px[N - 1] >> 16 & 255) == ((N - 1) & 255));
            for (i = 1; i < N - 1; i++) {
                unsigned r = mixed(s, (unsigned)i & 255, a), g = mixed(255 - s, 255 - ((unsigned)i & 255), a);
                unsigned b = mixed(s ^ 0x55, (unsigned)i * 7 & 255, a);
                bad += px[i] != (0xFF000000u | r << 16 | g << 8 | b);
            }
        }
    CHECK(bad == 0);
}

enum { W = 200, H = 120 };
static uint32_t a[W * H], b[W * H];

static int grey(const uint32_t *px, int x, int y)
{
    return (int)(px[y * W + x] & 255);
}

/* White on black: a pixel's grey is the area of it covered. */
static void test_coverage(void)
{
    UiCanvas c;
    double sum = 0;
    int x, y;

    ui_canvas_init(&c, a, W, H, 1.0f);
    ui_clear(&c, UI_RGB(0, 0, 0));
    ui_rect(&c, 10.25f, 20.5f, 100.5f, 30.25f, UI_RGB(255, 255, 255));
    CHECK(grey(a, 9, 30) == 0 && grey(a, 111, 30) == 0 && grey(a, 50, 19) == 0 && grey(a, 50, 51) == 0);
    CHECK(abs(grey(a, 10, 30) - 191) <= 1);  /* 0.75 of its width */
    CHECK(abs(grey(a, 110, 30) - 191) <= 1); /* 10.25 + 100.5 ends at 110.75 */
    CHECK(abs(grey(a, 50, 20) - 128) <= 1 && abs(grey(a, 50, 50) - 191) <= 1);
    CHECK(abs(grey(a, 10, 20) - 96) <= 1); /* a corner: 0.75 by 0.5 */
    for (x = 11; x < 110; x++)
        CHECK(grey(a, x, 21) == 255 && grey(a, x, 35) == 255 && grey(a, x, 49) == 255);

    ui_clear(&c, UI_RGB(0, 0, 0));
    ui_circle(&c, 100, 60, 41.5f, UI_RGB(255, 255, 255));
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++) {
            double d = hypot(x + 0.5 - 100, y + 0.5 - 60);
            if (d < 40)
                CHECK(grey(a, x, y) == 255);
            if (d > 43)
                CHECK(grey(a, x, y) == 0);
            sum += grey(a, x, y) / 255.0;
        }
    /* Its curves are short lines, inside the circle by a tenth of a pixel. */
    CHECK(sum < 3.14159265 * 41.5 * 41.5 && sum > 3.14159265 * 41.4 * 41.4);

    /* Larger than the canvas on every side, and clipped. */
    ui_clear(&c, UI_RGB(0, 0, 0));
    ui_clip(&c, 30, 40, 50, 20);
    ui_circle(&c, 90, 50, 500, UI_RGB(255, 255, 255));
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++)
            CHECK(grey(a, x, y) == (x >= 30 && x < 80 && y >= 40 && y < 60 ? 255 : 0));
    ui_unclip(&c);
}

/* Light: whole in the middle, gone at its edge, with no step to see on the
 * way, and the same drawn at once or a column at a time. */
static void test_glow(void)
{
    UiCanvas c;
    int x, y, far_off = 0;

    ui_canvas_init(&c, a, W, H, 1.0f);
    ui_clear(&c, UI_RGB(0, 0, 0));
    ui_glow(&c, 101.3f, 60.6f, 50, 10, UI_RGBA(255, 255, 255, 180));
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++) {
            double dx = x + 0.5 - 101.3, dy = y + 0.5 - 60.6, d2 = dx * dx + dy * dy;
            double want = 180 * (2500 - d2) / (2500 - 100);
            want = want < 0 ? 0 : want > 180 ? 180 : want;
            far_off += fabs(grey(a, x, y) - want) > 0.51;
            CHECK(x == 0 || abs(grey(a, x, y) - grey(a, x - 1, y)) <= 8);
        }
    CHECK(far_off == 0);
    ui_canvas_init(&c, b, W, H, 1.0f);
    ui_clear(&c, UI_RGB(0, 0, 0));
    for (x = 0; x < W; x++) {
        ui_clip(&c, (float)x, 0, 1, H);
        ui_glow(&c, 101.3f, 60.6f, 50, 10, UI_RGBA(255, 255, 255, 180));
    }
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++)
            CHECK(abs(grey(a, x, y) - grey(b, x, y)) <= 1);

    /* Every channel mixes on its own, over what is there. */
    ui_canvas_init(&c, a, W, H, 1.0f);
    ui_clear(&c, UI_RGB(10, 200, 90));
    ui_glow(&c, 50, 50, 40, 30, UI_RGBA(250, 0, 91, 102));
    CHECK(a[50 * W + 50] == UI_RGB(mixed(250, 10, 102), mixed(0, 200, 102), mixed(91, 90, 102)));
    CHECK(a[50 * W + 53] == a[50 * W + 50] && a[50 * W + 95] == UI_RGB(10, 200, 90));
}

/* A picture of many shapes is the same whatever was drawn before it. */
static void picture(uint32_t *px, int before)
{
    UiCanvas c;
    int i;

    ui_canvas_init(&c, px, W, H, 1.5f);
    for (i = 0; i < before; i++) {
        ui_circle(&c, 60.0f + (float)i * 3, 40, 30.0f + (float)i * 7, UI_RGBA(200, 10, 60, 90));
        ui_round_frame(&c, 3, 4, 120, 70, 9, 1.3f, UI_RGB(1, 2, 3));
    }
    ui_clear(&c, UI_RGB(18, 19, 28));
    ui_vgrad_rect(&c, 0, 0, W, 40, UI_RGB(70, 110, 160), UI_RGB(186, 200, 210));
    ui_round_rect(&c, 10.3f, 12.7f, 60, 25, 6, UI_RGB(228, 180, 92));
    ui_round_frame(&c, 10.3f, 45.1f, 60, 25, 6, 1, UI_RGBA(255, 255, 255, 40));
    ui_ring(&c, 100, 40, 20, 3, UI_RGB(230, 110, 110));
    for (i = 0; i < 8; i++)
        ui_circle(&c, 90.0f + (float)i, 60.0f - (float)i * 5, 4.0f + (float)i, UI_RGBA(96, 90, 92, 76 - i * 9));
}

static void test_leftovers(void)
{
    picture(a, 0);
    picture(b, 12);
    CHECK(memcmp(a, b, sizeof a) == 0);
}

int main(void)
{
    test_mix();
    test_coverage();
    test_glow();
    test_leftovers();
    printf("ui_draw: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
