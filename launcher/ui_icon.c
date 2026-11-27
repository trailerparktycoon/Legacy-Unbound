/* The app icon (ui_icon.h), in a 64-unit design space. */
#include "ui_icon.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* stb_image_write's implementation lives here; PNG in memory is only in
 * that part. */
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBIW_WINDOWS_UTF8
#include "third_party/stb_image_write.h"

#define TILE_R 13.0f

static void flame(UiCanvas *c, float x, float y, float h)
{
    ui_circle(c, x, y - h * 0.4f, h * 1.2f, UI_RGBA(255, 150, 60, 28));
    ui_circle(c, x, y - h * 0.4f, h * 0.75f, UI_RGBA(255, 150, 60, 30));
    ui_begin(c);
    ui_move(c, x, y - h);
    ui_cubic(c, x + h * 0.2f, y - h * 0.6f, x + h * 0.45f, y - h * 0.25f, x, y);
    ui_cubic(c, x - h * 0.45f, y - h * 0.25f, x - h * 0.2f, y - h * 0.6f, x, y - h);
    ui_fill(c, UI_RGB(255, 168, 70));
}

void ui_icon_draw(UiCanvas *c, int size)
{
    int detail = size >= 32;
    uint32_t stone = UI_RGB(104, 98, 112), dark = UI_RGB(70, 64, 80);

    ui_canvas_init(c, c->px, size, size, size / 64.0f);
    ui_clear(c, UI_RGB(0, 0, 0));
    /* The tile: a night sky (the corners are cut by the alpha). */
    ui_vgrad_rect(c, 0, 0, 64, 64, UI_RGB(22, 18, 40), UI_RGB(74, 42, 58));
    ui_round_frame(c, 0, 0, 64, 64, TILE_R, 1.4f, UI_RGB(22, 18, 40));
    /* The wall and its battlements. */
    ui_rect(c, 10, 20, 44, 38, stone);
    if (detail) {
        int i;
        for (i = 0; i < 4; i++)
            ui_rect(c, 10 + i * 12.67f, 14, 6, 7, stone);
        ui_rect(c, 10, 55, 44, 3, dark);
    } else {
        ui_rect(c, 10, 15, 44, 6, stone);
    }
    /* The gate, firelight inside. */
    ui_begin(c);
    ui_move(c, 23, 58);
    ui_line(c, 23, 38);
    ui_cubic(c, 23, 32, 27, 28, 32, 28);
    ui_cubic(c, 37, 28, 41, 32, 41, 38);
    ui_line(c, 41, 58);
    ui_fill_vgrad(c, 28, UI_RGB(255, 196, 110), 58, UI_RGB(196, 82, 34));
    if (detail) {
        flame(c, 16, 36, 7);
        flame(c, 48, 36, 7);
    }
}

/* The icon as RGBA with transparent corners: the colours from
 * ui_icon_draw, the alpha from the tile's own coverage. */
static unsigned char *icon_rgba(int size)
{
    uint32_t *px = malloc((size_t)size * size * 4), *mask = malloc((size_t)size * size * 4);
    unsigned char *out = malloc((size_t)size * size * 4);
    UiCanvas c;
    int i;

    if (!px || !mask || !out) {
        free(px);
        free(mask);
        free(out);
        return NULL;
    }
    c.px = px;
    ui_icon_draw(&c, size);
    ui_canvas_init(&c, mask, size, size, size / 64.0f);
    ui_clear(&c, UI_RGB(0, 0, 0));
    ui_round_rect(&c, 0, 0, 64, 64, TILE_R, UI_RGB(255, 255, 255));
    for (i = 0; i < size * size; i++) {
        unsigned a = mask[i] & 0xFF;
        out[4 * i] = (unsigned char)(px[i] >> 16);
        out[4 * i + 1] = (unsigned char)(px[i] >> 8);
        out[4 * i + 2] = (unsigned char)px[i];
        out[4 * i + 3] = (unsigned char)a;
    }
    free(px);
    free(mask);
    return out;
}

unsigned char *ui_icon_rgba(int size)
{
    return icon_rgba(size);
}

static void put16(unsigned char *p, unsigned v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
}

static void put32(unsigned char *p, unsigned v)
{
    put16(p, v & 0xFFFF);
    put16(p + 2, v >> 16);
}

int ui_icon_write_ico(const char *path)
{
    static const int sizes[] = {16, 20, 24, 32, 40, 48, 64, 128, 256};
    enum { N = sizeof sizes / sizeof sizes[0] };
    unsigned char *png[N], dir[6 + 16 * N];
    int len[N], i, ok = 1;
    unsigned offset = sizeof dir;
    FILE *f;

    put16(dir, 0);
    put16(dir + 2, 1); /* an icon */
    put16(dir + 4, N);
    for (i = 0; i < N; i++) {
        unsigned char *rgba = icon_rgba(sizes[i]), *e = dir + 6 + 16 * i;
        png[i] = rgba ? stbi_write_png_to_mem(rgba, sizes[i] * 4, sizes[i], sizes[i], 4, &len[i]) : NULL;
        free(rgba);
        if (!png[i]) {
            ok = 0;
            len[i] = 0;
        }
        e[0] = (unsigned char)(sizes[i] & 0xFF); /* 256 is written as 0 */
        e[1] = (unsigned char)(sizes[i] & 0xFF);
        e[2] = e[3] = 0;
        put16(e + 4, 1);
        put16(e + 6, 32);
        put32(e + 8, (unsigned)len[i]);
        put32(e + 12, offset);
        offset += (unsigned)len[i];
    }
    f = ok ? fopen(path, "wb") : NULL;
    if (f) {
        ok = fwrite(dir, sizeof dir, 1, f) == 1;
        for (i = 0; i < N && ok; i++)
            ok = fwrite(png[i], (size_t)len[i], 1, f) == 1;
        ok = fclose(f) == 0 && ok;
    } else {
        ok = 0;
    }
    for (i = 0; i < N; i++)
        free(png[i]);
    return ok ? 0 : -1;
}
