/* A small 2D rasterizer into an ARGB buffer: paths of lines and curves,
 * anti-aliased by signed-area accumulation (nonzero rule), solid and
 * vertical-gradient fills, a few shapes built on paths, and 8-bit masks.
 *
 * Coordinates are layout units (the launcher's 960 x 600 space); the
 * canvas scale turns them into pixels as points are added. */
#ifndef UI_DRAW_H
#define UI_DRAW_H

#include <stdint.h>

typedef struct UiCanvas {
    uint32_t *px; /* 0xAARRGGBB, opaque */
    int w, h;     /* pixels */
    float scale;  /* pixels per layout unit */
    float ox, oy; /* added to every point, in units */
    int cx0, cy0, cx1, cy1; /* clip, pixels, [x0, x1) */
} UiCanvas;

void ui_canvas_init(UiCanvas *c, uint32_t *px, int w, int h, float scale);
/* Clip to a rectangle in units, intersected with the canvas. */
void ui_clip(UiCanvas *c, float x, float y, float w, float h);
void ui_unclip(UiCanvas *c);
void ui_clear(UiCanvas *c, uint32_t color);

/* Paths: points in units, flattened to pixels as they are added. */
void ui_begin(UiCanvas *c);
void ui_move(UiCanvas *c, float x, float y);
void ui_line(UiCanvas *c, float x, float y);
void ui_quad(UiCanvas *c, float cx, float cy, float x, float y);
void ui_cubic(UiCanvas *c, float c1x, float c1y, float c2x, float c2y, float x, float y);
void ui_close(UiCanvas *c);
void ui_fill(UiCanvas *c, uint32_t color);
/* Top color at unit y0, bottom at unit y1, clamped outside. */
void ui_fill_vgrad(UiCanvas *c, float y0, uint32_t top, float y1, uint32_t bottom);

/* Shapes (they begin and fill their own path). */
void ui_rect(UiCanvas *c, float x, float y, float w, float h, uint32_t color);
void ui_round_rect(UiCanvas *c, float x, float y, float w, float h, float r, uint32_t color);
void ui_round_frame(UiCanvas *c, float x, float y, float w, float h, float r, float t, uint32_t color);
void ui_circle(UiCanvas *c, float x, float y, float r, uint32_t color);
void ui_ring(UiCanvas *c, float x, float y, float r, float t, uint32_t color);
/* Light around a lamp or a fire: the color up to the inner radius, then
 * fading to nothing at the outer one. */
void ui_glow(UiCanvas *c, float x, float y, float outer, float inner, uint32_t color);
void ui_vgrad_rect(UiCanvas *c, float x, float y, float w, float h, uint32_t top, uint32_t bottom);
/* A stroked line through n points, round caps and joins. */
void ui_polyline(UiCanvas *c, const float *xy, int n, float width, uint32_t color);

/* An 8-bit coverage mask at a pixel position, in a color. */
void ui_blit_mask(UiCanvas *c, const uint8_t *mask, int mw, int mh, int px, int py, uint32_t color);

/* An RGBA8 image's region (sx, sy, sw, sh, in image pixels) into a
 * rectangle in units, nearest-sampled, over a grey checkerboard where it is
 * see-through. */
void ui_image(UiCanvas *c, const unsigned char *rgba, int iw, int ih, float sx, float sy, float sw, float sh,
              float x, float y, float w, float h);

/* Colors. */
#define UI_RGB(r, g, b) (0xFF000000u | ((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(b))
#define UI_RGBA(r, g, b, a) (((uint32_t)(a) << 24) | ((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(b))
uint32_t ui_mix(uint32_t a, uint32_t b, float t);
uint32_t ui_alpha(uint32_t c, float a); /* scales the alpha channel */
float ui_clamp01(float v);

#endif
