/* The rasterizer (ui_draw.h). Fills accumulate each edge's signed area
 * into a float buffer over the path's bounding box; a running sum along
 * each row is then the exact coverage of every pixel. */
#include "ui_draw.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define KAPPA 0.5522848f /* cubic control distance for a quarter circle */

typedef struct {
    float x, y;
} Pt;

static Pt *pts;
static int npts, cap_pts;
static int *starts; /* first point of each contour */
static int nstarts, cap_starts;
static float cur_x, cur_y; /* the pen, in pixels */
static float *acc;
static size_t cap_acc;

float ui_clamp01(float v)
{
    return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
}

uint32_t ui_mix(uint32_t a, uint32_t b, float t)
{
    uint32_t out = 0;
    int s;

    t = ui_clamp01(t);
    for (s = 0; s < 32; s += 8) {
        float ca = (float)((a >> s) & 0xFF), cb = (float)((b >> s) & 0xFF);
        out |= (uint32_t)(ca + (cb - ca) * t + 0.5f) << s;
    }
    return out;
}

uint32_t ui_alpha(uint32_t c, float a)
{
    uint32_t al = (uint32_t)(((c >> 24) & 0xFF) * ui_clamp01(a) + 0.5f);
    return (c & 0xFFFFFFu) | (al << 24);
}

void ui_canvas_init(UiCanvas *c, uint32_t *px, int w, int h, float scale)
{
    memset(c, 0, sizeof *c);
    c->px = px;
    c->w = w;
    c->h = h;
    c->scale = scale;
    ui_unclip(c);
}

void ui_unclip(UiCanvas *c)
{
    c->cx0 = c->cy0 = 0;
    c->cx1 = c->w;
    c->cy1 = c->h;
}

void ui_clip(UiCanvas *c, float x, float y, float w, float h)
{
    int x0 = (int)floorf((x + c->ox) * c->scale), y0 = (int)floorf((y + c->oy) * c->scale);
    int x1 = (int)ceilf((x + w + c->ox) * c->scale), y1 = (int)ceilf((y + h + c->oy) * c->scale);

    c->cx0 = x0 > 0 ? x0 : 0;
    c->cy0 = y0 > 0 ? y0 : 0;
    c->cx1 = x1 < c->w ? x1 : c->w;
    c->cy1 = y1 < c->h ? y1 : c->h;
}

void ui_clear(UiCanvas *c, uint32_t color)
{
    int y, x;

    for (y = c->cy0; y < c->cy1; y++)
        for (x = c->cx0; x < c->cx1; x++)
            c->px[(size_t)y * c->w + x] = color | 0xFF000000u;
}

static void add_pt(float x, float y)
{
    if (npts == cap_pts) {
        cap_pts = cap_pts ? cap_pts * 2 : 1024;
        pts = realloc(pts, (size_t)cap_pts * sizeof *pts);
    }
    pts[npts].x = x;
    pts[npts].y = y;
    npts++;
    cur_x = x;
    cur_y = y;
}

void ui_begin(UiCanvas *c)
{
    (void)c;
    npts = 0;
    nstarts = 0;
}

void ui_move(UiCanvas *c, float x, float y)
{
    if (nstarts == cap_starts) {
        cap_starts = cap_starts ? cap_starts * 2 : 64;
        starts = realloc(starts, (size_t)cap_starts * sizeof *starts);
    }
    starts[nstarts++] = npts;
    add_pt((x + c->ox) * c->scale, (y + c->oy) * c->scale);
}

void ui_line(UiCanvas *c, float x, float y)
{
    if (!nstarts)
        ui_move(c, x, y);
    else
        add_pt((x + c->ox) * c->scale, (y + c->oy) * c->scale);
}

static int steps(float len_px)
{
    int n = (int)(sqrtf(len_px) * 1.2f) + 1;
    return n < 1 ? 1 : n > 48 ? 48 : n;
}

void ui_quad(UiCanvas *c, float cx, float cy, float x, float y)
{
    float x0 = cur_x, y0 = cur_y;
    float x1 = (cx + c->ox) * c->scale, y1 = (cy + c->oy) * c->scale;
    float x2 = (x + c->ox) * c->scale, y2 = (y + c->oy) * c->scale;
    int i, n = steps(fabsf(x1 - x0) + fabsf(y1 - y0) + fabsf(x2 - x1) + fabsf(y2 - y1));

    for (i = 1; i <= n; i++) {
        float t = (float)i / n, u = 1.0f - t;
        add_pt(u * u * x0 + 2 * u * t * x1 + t * t * x2, u * u * y0 + 2 * u * t * y1 + t * t * y2);
    }
}

void ui_cubic(UiCanvas *c, float c1x, float c1y, float c2x, float c2y, float x, float y)
{
    float x0 = cur_x, y0 = cur_y;
    float x1 = (c1x + c->ox) * c->scale, y1 = (c1y + c->oy) * c->scale;
    float x2 = (c2x + c->ox) * c->scale, y2 = (c2y + c->oy) * c->scale;
    float x3 = (x + c->ox) * c->scale, y3 = (y + c->oy) * c->scale;
    int i, n = steps(fabsf(x1 - x0) + fabsf(y1 - y0) + fabsf(x2 - x1) + fabsf(y2 - y1) +
                     fabsf(x3 - x2) + fabsf(y3 - y2));

    for (i = 1; i <= n; i++) {
        float t = (float)i / n, u = 1.0f - t;
        float a = u * u * u, b = 3 * u * u * t, d = 3 * u * t * t, e = t * t * t;
        add_pt(a * x0 + b * x1 + d * x2 + e * x3, a * y0 + b * y1 + d * y2 + e * y3);
    }
}

void ui_close(UiCanvas *c)
{
    (void)c; /* every contour is closed when filled */
}

/* One edge into the accumulation buffer (w + 2 floats a row, h rows). */
static void acc_line(float *a, int w, int h, float x0, float y0, float x1, float y1)
{
    float dir = 1.0f, dxdy, x;
    int y, yend;

    if (y0 == y1)
        return;
    if (y0 > y1) {
        float t;
        dir = -1.0f;
        t = x0, x0 = x1, x1 = t;
        t = y0, y0 = y1, y1 = t;
    }
    dxdy = (x1 - x0) / (y1 - y0);
    x = x0;
    if (y0 < 0.0f) {
        x -= y0 * dxdy;
        y0 = 0.0f;
    }
    if (y1 > (float)h)
        y1 = (float)h;
    if (y0 >= y1)
        return;
    yend = (int)ceilf(y1);
    for (y = (int)y0; y < yend; y++) {
        float *row = a + (size_t)y * (w + 2);
        float dy = fminf((float)(y + 1), y1) - fmaxf((float)y, y0);
        float xnext = x + dxdy * dy, d = dy * dir;
        float xa = fminf(x, xnext), xb = fmaxf(x, xnext);
        float x0floor;
        int x0i, x1i;

        /* Left of the box counts in its first column, right of it nowhere
         * that is read. */
        xa = fminf(fmaxf(xa, 0.0f), (float)w);
        xb = fminf(fmaxf(xb, 0.0f), (float)w);
        x0floor = floorf(xa);
        x0i = (int)x0floor;
        x1i = (int)ceilf(xb);
        if (x1i <= x0i + 1) {
            float xmf = 0.5f * (xa + xb) - x0floor;
            row[x0i] += d - d * xmf;
            row[x0i + 1] += d * xmf;
        } else {
            float s = 1.0f / (xb - xa);
            float x0f = xa - x0floor;
            float a0 = 0.5f * s * (1.0f - x0f) * (1.0f - x0f);
            float x1f = xb - (float)x1i + 1.0f;
            float am = 0.5f * s * x1f * x1f;
            row[x0i] += d * a0;
            if (x1i == x0i + 2) {
                row[x0i + 1] += d * (1.0f - a0 - am);
            } else {
                float a1 = s * (1.5f - x0f), a2;
                int xi;
                row[x0i + 1] += d * (a1 - a0);
                for (xi = x0i + 2; xi < x1i - 1; xi++)
                    row[xi] += d * s;
                a2 = a1 + (float)(x1i - x0i - 3) * s;
                row[x1i - 1] += d * (1.0f - a2 - am);
            }
            row[x1i] += d * am;
        }
        x = xnext;
    }
}

static void blend(uint32_t *dst, uint32_t src, float a)
{
    uint32_t d = *dst;
    float ia;
    int r, g, b;

    if (a <= 0.0f)
        return;
    if (a >= 1.0f) {
        *dst = src | 0xFF000000u;
        return;
    }
    ia = 1.0f - a;
    r = (int)(((src >> 16) & 0xFF) * a + ((d >> 16) & 0xFF) * ia + 0.5f);
    g = (int)(((src >> 8) & 0xFF) * a + ((d >> 8) & 0xFF) * ia + 0.5f);
    b = (int)((src & 0xFF) * a + (d & 0xFF) * ia + 0.5f);
    *dst = 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static void fill_path(UiCanvas *c, float gy0, uint32_t top, float gy1, uint32_t bottom, int grad)
{
    float minx = 1e9f, miny = 1e9f, maxx = -1e9f, maxy = -1e9f;
    int i, k, bx0, by0, bx1, by1, bw, bh, x, y;
    size_t need;

    if (npts < 3)
        return;
    for (i = 0; i < npts; i++) {
        minx = fminf(minx, pts[i].x);
        maxx = fmaxf(maxx, pts[i].x);
        miny = fminf(miny, pts[i].y);
        maxy = fmaxf(maxy, pts[i].y);
    }
    bx0 = (int)floorf(minx);
    by0 = (int)floorf(miny);
    bx1 = (int)ceilf(maxx);
    by1 = (int)ceilf(maxy);
    if (bx0 < c->cx0) bx0 = c->cx0;
    if (by0 < c->cy0) by0 = c->cy0;
    if (bx1 > c->cx1) bx1 = c->cx1;
    if (by1 > c->cy1) by1 = c->cy1;
    bw = bx1 - bx0;
    bh = by1 - by0;
    if (bw <= 0 || bh <= 0)
        return;
    need = (size_t)(bw + 2) * bh;
    if (need > cap_acc) {
        cap_acc = need;
        acc = realloc(acc, cap_acc * sizeof *acc);
    }
    memset(acc, 0, need * sizeof *acc);
    for (k = 0; k < nstarts; k++) {
        int s = starts[k], e = k + 1 < nstarts ? starts[k + 1] : npts;
        for (i = s; i < e; i++) {
            Pt p = pts[i], q = pts[i + 1 < e ? i + 1 : s];
            acc_line(acc, bw, bh, p.x - bx0, p.y - by0, q.x - bx0, q.y - by0);
        }
    }
    gy0 = (gy0 + c->oy) * c->scale;
    gy1 = (gy1 + c->oy) * c->scale;
    for (y = 0; y < bh; y++) {
        float *row = acc + (size_t)y * (bw + 2), sum = 0.0f;
        uint32_t *dst = c->px + (size_t)(by0 + y) * c->w + bx0;
        uint32_t col = top;
        float ca;
        if (grad)
            col = ui_mix(top, bottom, gy1 > gy0 ? (by0 + y + 0.5f - gy0) / (gy1 - gy0) : 0.0f);
        ca = ((col >> 24) & 0xFF) / 255.0f;
        for (x = 0; x < bw; x++) {
            float cov;
            sum += row[x];
            cov = fabsf(sum);
            if (cov > 1.0f)
                cov = 1.0f;
            if (cov > 0.002f)
                blend(dst + x, col & 0xFFFFFFu, cov * ca);
        }
    }
}

void ui_fill(UiCanvas *c, uint32_t color)
{
    fill_path(c, 0, color, 0, color, 0);
}

void ui_fill_vgrad(UiCanvas *c, float y0, uint32_t top, float y1, uint32_t bottom)
{
    fill_path(c, y0, top, y1, bottom, 1);
}

void ui_rect(UiCanvas *c, float x, float y, float w, float h, uint32_t color)
{
    ui_begin(c);
    ui_move(c, x, y);
    ui_line(c, x + w, y);
    ui_line(c, x + w, y + h);
    ui_line(c, x, y + h);
    ui_fill(c, color);
}

void ui_vgrad_rect(UiCanvas *c, float x, float y, float w, float h, uint32_t top, uint32_t bottom)
{
    ui_begin(c);
    ui_move(c, x, y);
    ui_line(c, x + w, y);
    ui_line(c, x + w, y + h);
    ui_line(c, x, y + h);
    ui_fill_vgrad(c, y, top, y + h, bottom);
}

/* A rounded rectangle contour, clockwise on screen, or the other way for a
 * hole. */
static void rr_path(UiCanvas *c, float x, float y, float w, float h, float r, int reverse)
{
    float k = r * KAPPA;

    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    k = r * KAPPA;
    if (!reverse) {
        ui_move(c, x + r, y);
        ui_line(c, x + w - r, y);
        ui_cubic(c, x + w - r + k, y, x + w, y + r - k, x + w, y + r);
        ui_line(c, x + w, y + h - r);
        ui_cubic(c, x + w, y + h - r + k, x + w - r + k, y + h, x + w - r, y + h);
        ui_line(c, x + r, y + h);
        ui_cubic(c, x + r - k, y + h, x, y + h - r + k, x, y + h - r);
        ui_line(c, x, y + r);
        ui_cubic(c, x, y + r - k, x + r - k, y, x + r, y);
    } else {
        ui_move(c, x + r, y);
        ui_cubic(c, x + r - k, y, x, y + r - k, x, y + r);
        ui_line(c, x, y + h - r);
        ui_cubic(c, x, y + h - r + k, x + r - k, y + h, x + r, y + h);
        ui_line(c, x + w - r, y + h);
        ui_cubic(c, x + w - r + k, y + h, x + w, y + h - r + k, x + w, y + h - r);
        ui_line(c, x + w, y + r);
        ui_cubic(c, x + w, y + r - k, x + w - r + k, y, x + w - r, y);
    }
}

void ui_round_rect(UiCanvas *c, float x, float y, float w, float h, float r, uint32_t color)
{
    ui_begin(c);
    rr_path(c, x, y, w, h, r, 0);
    ui_fill(c, color);
}

void ui_round_frame(UiCanvas *c, float x, float y, float w, float h, float r, float t, uint32_t color)
{
    ui_begin(c);
    rr_path(c, x, y, w, h, r, 0);
    rr_path(c, x + t, y + t, w - 2 * t, h - 2 * t, r > t ? r - t : 0, 1);
    ui_fill(c, color);
}

/* A circle contour, counter-clockwise on screen (the same way round as a
 * polyline segment), or clockwise for a hole. */
static void circle_path(UiCanvas *c, float x, float y, float r, int reverse)
{
    float k = r * KAPPA, s = reverse ? -1.0f : 1.0f;

    ui_move(c, x + r, y);
    ui_cubic(c, x + r, y - s * k, x + k, y - s * r, x, y - s * r);
    ui_cubic(c, x - k, y - s * r, x - r, y - s * k, x - r, y);
    ui_cubic(c, x - r, y + s * k, x - k, y + s * r, x, y + s * r);
    ui_cubic(c, x + k, y + s * r, x + r, y + s * k, x + r, y);
}

void ui_circle(UiCanvas *c, float x, float y, float r, uint32_t color)
{
    ui_begin(c);
    circle_path(c, x, y, r, 0);
    ui_fill(c, color);
}

void ui_ring(UiCanvas *c, float x, float y, float r, float t, uint32_t color)
{
    ui_begin(c);
    circle_path(c, x, y, r, 0);
    circle_path(c, x, y, r - t, 1);
    ui_fill(c, color);
}

void ui_polyline(UiCanvas *c, const float *xy, int n, float width, uint32_t color)
{
    float hw = width / 2;
    int i;

    ui_begin(c);
    for (i = 0; i + 1 < n; i++) {
        float x0 = xy[2 * i], y0 = xy[2 * i + 1], x1 = xy[2 * i + 2], y1 = xy[2 * i + 3];
        float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy), nx, ny;
        if (len <= 0.0f)
            continue;
        nx = -dy / len * hw;
        ny = dx / len * hw;
        ui_move(c, x0 + nx, y0 + ny);
        ui_line(c, x1 + nx, y1 + ny);
        ui_line(c, x1 - nx, y1 - ny);
        ui_line(c, x0 - nx, y0 - ny);
    }
    for (i = 0; i < n; i++)
        circle_path(c, xy[2 * i], xy[2 * i + 1], hw, 0);
    ui_fill(c, color);
}

void ui_image(UiCanvas *c, const unsigned char *rgba, int iw, int ih, float sx, float sy, float sw, float sh,
              float x, float y, float w, float h)
{
    int x0 = (int)floorf((x + c->ox) * c->scale), y0 = (int)floorf((y + c->oy) * c->scale);
    int x1 = (int)ceilf((x + w + c->ox) * c->scale), y1 = (int)ceilf((y + h + c->oy) * c->scale);
    int px, py, check = (int)(6 * c->scale) + 1;
    float kx, ky;

    if (x1 <= x0 || y1 <= y0 || !rgba)
        return;
    kx = sw / (float)(x1 - x0);
    ky = sh / (float)(y1 - y0);
    for (py = y0 < c->cy0 ? c->cy0 : y0; py < y1 && py < c->cy1; py++) {
        int iy = (int)floorf(sy + (py - y0 + 0.5f) * ky);
        if (iy < 0 || iy >= ih)
            continue;
        for (px = x0 < c->cx0 ? c->cx0 : x0; px < x1 && px < c->cx1; px++) {
            int ix = (int)floorf(sx + (px - x0 + 0.5f) * kx);
            const unsigned char *s;
            uint32_t bg, *d;
            if (ix < 0 || ix >= iw)
                continue;
            s = rgba + ((size_t)iy * iw + ix) * 4;
            d = c->px + (size_t)py * c->w + px;
            bg = (((px - x0) / check + (py - y0) / check) & 1) ? 0xFF9A9A9Au : 0xFFC8C8C8u;
            *d = bg;
            blend(d, ((uint32_t)s[0] << 16) | ((uint32_t)s[1] << 8) | s[2], s[3] / 255.0f);
        }
    }
}

void ui_blit_mask(UiCanvas *c, const uint8_t *mask, int mw, int mh, int px, int py, uint32_t color)
{
    float ca = ((color >> 24) & 0xFF) / 255.0f;
    int x, y;

    for (y = 0; y < mh; y++) {
        int dy = py + y;
        if (dy < c->cy0 || dy >= c->cy1)
            continue;
        for (x = 0; x < mw; x++) {
            int dx = px + x;
            uint8_t m = mask[(size_t)y * mw + x];
            if (!m || dx < c->cx0 || dx >= c->cx1)
                continue;
            blend(c->px + (size_t)dy * c->w + dx, color & 0xFFFFFFu, m / 255.0f * ca);
        }
    }
}
