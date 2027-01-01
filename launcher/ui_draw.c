/* The rasterizer (ui_draw.h). Fills accumulate each edge's signed area
 * into a float buffer over the path's bounding box; a running sum along
 * each row is then the exact coverage of every pixel. Between two cells an
 * edge touched the coverage doesn't change, so a row is drawn as runs, and
 * a big shape costs little more than its outline: what lets the pages be
 * drawn at a 4K screen's own pixels. */
#include "ui_draw.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#include <emmintrin.h>
#define UI_SSE2 1
#elif defined(__ARM_NEON) || defined(_M_ARM64)
#include <arm_neon.h>
#define UI_NEON 1
#endif
#ifdef _MSC_VER
#include <intrin.h>
#endif

#define KAPPA 0.5522848f /* cubic control distance for a quarter circle */

typedef struct {
    float x, y;
} Pt;

static Pt *pts;
static int npts, cap_pts;
static int *starts; /* first point of each contour */
static int nstarts, cap_starts;
static float cur_x, cur_y; /* the pen, in pixels */
static float *acc; /* all zero between fills */
static size_t cap_acc;
/* A bit for each block of cells an edge touched, MARK_WORDS words a row;
 * all zero between fills too. */
static uint32_t *marks;
static size_t cap_marks;
#define BLOCK 4 /* 16 cells a block */
#define MARK_WORDS(cells) ((((cells) - 1) >> (BLOCK + 5)) + 1)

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

/* n pixels of one color. */
static void run_solid(uint32_t *d, int n, uint32_t color)
{
    int i = 0;

    color |= 0xFF000000u;
#if defined(UI_SSE2)
    {
        __m128i v = _mm_set1_epi32((int)color);
        for (; i + 4 <= n; i += 4)
            _mm_storeu_si128((__m128i *)(d + i), v);
    }
#elif defined(UI_NEON)
    {
        uint32x4_t v = vdupq_n_u32(color);
        for (; i + 4 <= n; i += 4)
            vst1q_u32(d + i, v);
    }
#endif
    for (; i < n; i++)
        d[i] = color;
}

/* n pixels toward a color by a / 255, each channel rounded to nearest. The
 * sums stay under 65536, where (v + 1 + (v >> 8)) >> 8 is v / 255. */
static void run_mix(uint32_t *d, int n, uint32_t color, unsigned a)
{
    unsigned ia = 255 - a;
    unsigned sr = ((color >> 16) & 0xFF) * a + 127, sg = ((color >> 8) & 0xFF) * a + 127, sb = (color & 0xFF) * a + 127;
    int i = 0;

#if defined(UI_SSE2)
    {
        const __m128i zero = _mm_setzero_si128(), one = _mm_set1_epi16(1), opaque = _mm_set1_epi32((int)0xFF000000u);
        const __m128i k = _mm_set1_epi16((short)ia);
        const __m128i s = _mm_set_epi16(0, (short)sr, (short)sg, (short)sb, 0, (short)sr, (short)sg, (short)sb);
        for (; i + 4 <= n; i += 4) {
            __m128i v = _mm_loadu_si128((const __m128i *)(d + i));
            __m128i lo = _mm_add_epi16(_mm_mullo_epi16(_mm_unpacklo_epi8(v, zero), k), s);
            __m128i hi = _mm_add_epi16(_mm_mullo_epi16(_mm_unpackhi_epi8(v, zero), k), s);
            lo = _mm_srli_epi16(_mm_add_epi16(_mm_add_epi16(lo, one), _mm_srli_epi16(lo, 8)), 8);
            hi = _mm_srli_epi16(_mm_add_epi16(_mm_add_epi16(hi, one), _mm_srli_epi16(hi, 8)), 8);
            _mm_storeu_si128((__m128i *)(d + i), _mm_or_si128(_mm_packus_epi16(lo, hi), opaque));
        }
    }
#elif defined(UI_NEON)
    {
        const uint16x8_t one = vdupq_n_u16(1);
        const uint32x4_t opaque = vdupq_n_u32(0xFF000000u);
        const uint8x8_t k = vdup_n_u8((uint8_t)ia);
        const uint16_t sums[8] = {(uint16_t)sb, (uint16_t)sg, (uint16_t)sr, 0,
                                  (uint16_t)sb, (uint16_t)sg, (uint16_t)sr, 0};
        const uint16x8_t s = vld1q_u16(sums);
        for (; i + 4 <= n; i += 4) {
            uint8x16_t v = vreinterpretq_u8_u32(vld1q_u32(d + i));
            uint16x8_t lo = vmlal_u8(s, vget_low_u8(v), k), hi = vmlal_u8(s, vget_high_u8(v), k);
            uint8x8_t l = vshrn_n_u16(vaddq_u16(vaddq_u16(lo, one), vshrq_n_u16(lo, 8)), 8);
            uint8x8_t h = vshrn_n_u16(vaddq_u16(vaddq_u16(hi, one), vshrq_n_u16(hi, 8)), 8);
            vst1q_u32(d + i, vorrq_u32(vreinterpretq_u32_u8(vcombine_u8(l, h)), opaque));
        }
    }
#endif
    for (; i < n; i++) {
        unsigned r = sr + ((d[i] >> 16) & 0xFF) * ia, g = sg + ((d[i] >> 8) & 0xFF) * ia, b = sb + (d[i] & 0xFF) * ia;
        d[i] = 0xFF000000u | (r / 255) << 16 | (g / 255) << 8 | b / 255;
    }
}

void ui_clear(UiCanvas *c, uint32_t color)
{
    int y;

    for (y = c->cy0; y < c->cy1; y++)
        run_solid(c->px + (size_t)y * c->w + c->cx0, c->cx1 - c->cx0, color);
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

/* Cells x0 to x1 of a row were touched. */
static void mark(uint32_t *m, int x0, int x1)
{
    int b;

    for (b = x0 >> BLOCK; b <= x1 >> BLOCK; b++)
        m[b >> 5] |= 1u << (b & 31);
}

/* One edge into the accumulation buffer (w + 2 floats a row, h rows) and
 * its marks. */
static void acc_line(float *a, uint32_t *m, int w, int h, float x0, float y0, float x1, float y1)
{
    int mw = MARK_WORDS(w + 2);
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
        mark(m + (size_t)y * mw, x0i, x1i > x0i ? x1i : x0i + 1);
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

/* n pixels at one coverage, in a color with alpha al (0 to 255). */
static void run(uint32_t *d, int n, uint32_t color, unsigned al, float cov)
{
    int i;

    cov = fabsf(cov);
    if (cov <= 0.002f || !al)
        return;
    if (cov > 0.9999f) { /* inside: whole but for the sum's rounding */
        if (al == 255)
            run_solid(d, n, color);
        else
            run_mix(d, n, color, al);
        return;
    }
    cov *= al / 255.0f;
    for (i = 0; i < n; i++)
        blend(d + i, color, cov);
}

static int low_bit(uint32_t v)
{
#ifdef _MSC_VER
    unsigned long i;
    _BitScanForward(&i, v);
    return (int)i;
#else
    return __builtin_ctz(v);
#endif
}

static void fill_path(UiCanvas *c, float gy0, uint32_t top, float gy1, uint32_t bottom, int grad)
{
    float minx = 1e9f, miny = 1e9f, maxx = -1e9f, maxy = -1e9f;
    int i, k, bx0, by0, bx1, by1, bw, bh, cells, mw, y;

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
    cells = bw + 2;
    mw = MARK_WORDS(cells);
    if ((size_t)cells * bh > cap_acc) {
        cap_acc = (size_t)cells * bh;
        free(acc);
        acc = calloc(cap_acc, sizeof *acc);
    }
    if ((size_t)mw * bh > cap_marks) {
        cap_marks = (size_t)mw * bh;
        free(marks);
        marks = calloc(cap_marks, sizeof *marks);
    }
    for (k = 0; k < nstarts; k++) {
        int s = starts[k], e = k + 1 < nstarts ? starts[k + 1] : npts;
        for (i = s; i < e; i++) {
            Pt p = pts[i], q = pts[i + 1 < e ? i + 1 : s];
            acc_line(acc, marks, bw, bh, p.x - bx0, p.y - by0, q.x - bx0, q.y - by0);
        }
    }
    gy0 = (gy0 + c->oy) * c->scale;
    gy1 = (gy1 + c->oy) * c->scale;
    for (y = 0; y < bh; y++) {
        float *row = acc + (size_t)y * cells, sum = 0.0f;
        uint32_t *m = marks + (size_t)y * mw;
        uint32_t *dst = c->px + (size_t)(by0 + y) * c->w + bx0;
        uint32_t col = top, al;
        int x = 0; /* drawn up to here; sum is the coverage from here on */
        if (grad)
            col = ui_mix(top, bottom, gy1 > gy0 ? (by0 + y + 0.5f - gy0) / (gy1 - gy0) : 0.0f);
        al = col >> 24;
        for (k = 0; k < mw; k++) {
            uint32_t bits = m[k];
            m[k] = 0;
            while (bits) {
                int cell = ((k << 5) + low_bit(bits)) << BLOCK, end = cell + (1 << BLOCK);
                bits &= bits - 1;
                if (end > cells)
                    end = cells;
                for (; cell < end; cell++) {
                    if (row[cell] == 0.0f)
                        continue;
                    if (cell < bw) {
                        run(dst + x, cell - x, col, al, sum);
                        x = cell;
                        sum += row[cell];
                    }
                    row[cell] = 0.0f;
                }
            }
        }
        run(dst + x, bw - x, col, al, sum);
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

/* n pixels from column i toward a color, each by its own alpha: (far - its
 * distance from the middle column squared) * k, up to top. Rounded as in
 * run_mix. */
static void run_glow(uint32_t *d, int n, int i, uint32_t color, float mid, float far, float k, float top)
{
    unsigned sr = (color >> 16) & 0xFF, sg = (color >> 8) & 0xFF, sb = color & 0xFF;
    float off = 0.5f - mid;
    int end = i + n;

#if defined(UI_SSE2)
    {
        const __m128i zero = _mm_setzero_si128(), one = _mm_set1_epi16(1), opaque = _mm_set1_epi32((int)0xFF000000u);
        const __m128i whole = _mm_set1_epi16(255), half = _mm_set1_epi16(127), next = _mm_set_epi32(3, 2, 1, 0);
        const __m128i s = _mm_set_epi16(0, (short)sr, (short)sg, (short)sb, 0, (short)sr, (short)sg, (short)sb);
        for (; i + 4 <= end; i += 4, d += 4) {
            __m128 dx = _mm_add_ps(_mm_cvtepi32_ps(_mm_add_epi32(_mm_set1_epi32(i), next)), _mm_set1_ps(off));
            __m128 f = _mm_mul_ps(_mm_sub_ps(_mm_set1_ps(far), _mm_mul_ps(dx, dx)), _mm_set1_ps(k));
            __m128i a = _mm_cvttps_epi32(_mm_add_ps(_mm_min_ps(_mm_max_ps(f, _mm_setzero_ps()), _mm_set1_ps(top)), _mm_set1_ps(0.5f)));
            __m128i v = _mm_loadu_si128((const __m128i *)d), al, ah, lo, hi;
            a = _mm_or_si128(a, _mm_slli_epi32(a, 16));
            al = _mm_unpacklo_epi32(a, a);
            ah = _mm_unpackhi_epi32(a, a);
            lo = _mm_add_epi16(_mm_mullo_epi16(s, al), _mm_mullo_epi16(_mm_unpacklo_epi8(v, zero), _mm_sub_epi16(whole, al)));
            hi = _mm_add_epi16(_mm_mullo_epi16(s, ah), _mm_mullo_epi16(_mm_unpackhi_epi8(v, zero), _mm_sub_epi16(whole, ah)));
            lo = _mm_add_epi16(lo, half);
            hi = _mm_add_epi16(hi, half);
            lo = _mm_srli_epi16(_mm_add_epi16(_mm_add_epi16(lo, one), _mm_srli_epi16(lo, 8)), 8);
            hi = _mm_srli_epi16(_mm_add_epi16(_mm_add_epi16(hi, one), _mm_srli_epi16(hi, 8)), 8);
            _mm_storeu_si128((__m128i *)d, _mm_or_si128(_mm_packus_epi16(lo, hi), opaque));
        }
    }
#elif defined(UI_NEON)
    {
        const int32_t steps[4] = {0, 1, 2, 3};
        const int32x4_t next = vld1q_s32(steps);
        const uint16x8_t one = vdupq_n_u16(1), half = vdupq_n_u16(127);
        const uint32x4_t opaque = vdupq_n_u32(0xFF000000u);
        const uint8x8_t s = vreinterpret_u8_u32(vdup_n_u32(color & 0xFFFFFFu));
        for (; i + 4 <= end; i += 4, d += 4) {
            float32x4_t dx = vaddq_f32(vcvtq_f32_s32(vaddq_s32(vdupq_n_s32(i), next)), vdupq_n_f32(off));
            float32x4_t f = vmulq_f32(vsubq_f32(vdupq_n_f32(far), vmulq_f32(dx, dx)), vdupq_n_f32(k));
            uint32x4_t a = vcvtq_u32_f32(vaddq_f32(vminq_f32(vmaxq_f32(f, vdupq_n_f32(0)), vdupq_n_f32(top)), vdupq_n_f32(0.5f)));
            uint8x16_t v = vreinterpretq_u8_u32(vld1q_u32(d)), by = vreinterpretq_u8_u32(vmulq_n_u32(a, 0x01010101u));
            uint8x16_t rest = vmvnq_u8(by);
            uint16x8_t lo = vmlal_u8(vmlal_u8(half, s, vget_low_u8(by)), vget_low_u8(v), vget_low_u8(rest));
            uint16x8_t hi = vmlal_u8(vmlal_u8(half, s, vget_high_u8(by)), vget_high_u8(v), vget_high_u8(rest));
            uint8x8_t l = vshrn_n_u16(vaddq_u16(vaddq_u16(lo, one), vshrq_n_u16(lo, 8)), 8);
            uint8x8_t h = vshrn_n_u16(vaddq_u16(vaddq_u16(hi, one), vshrq_n_u16(hi, 8)), 8);
            vst1q_u32(d, vorrq_u32(vreinterpretq_u32_u8(vcombine_u8(l, h)), opaque));
        }
    }
#endif
    for (; i < end; i++, d++) {
        float dx = (float)i + off, f = (far - dx * dx) * k;
        unsigned a = (unsigned)((f < 0.0f ? 0.0f : f > top ? top : f) + 0.5f), ia = 255 - a;
        unsigned r = sr * a + ((*d >> 16) & 0xFF) * ia + 127, g = sg * a + ((*d >> 8) & 0xFF) * ia + 127;
        unsigned b = sb * a + (*d & 0xFF) * ia + 127;
        *d = 0xFF000000u | (r / 255) << 16 | (g / 255) << 8 | b / 255;
    }
}

void ui_glow(UiCanvas *c, float x, float y, float outer, float inner, uint32_t color)
{
    float mx = (x + c->ox) * c->scale, my = (y + c->oy) * c->scale;
    float ro = outer * c->scale, ri = inner * c->scale, top = (float)(color >> 24);
    int j = (int)floorf(my - ro), j1 = (int)ceilf(my + ro);

    if (j < c->cy0) j = c->cy0;
    if (j1 > c->cy1) j1 = c->cy1;
    for (; j < j1; j++) {
        float dy = (float)j + 0.5f - my, far = ro * ro - dy * dy, wide;
        int i0, i1;

        if (far <= 0.0f)
            continue;
        wide = sqrtf(far);
        i0 = (int)floorf(mx - wide);
        i1 = (int)ceilf(mx + wide);
        if (i0 < c->cx0) i0 = c->cx0;
        if (i1 > c->cx1) i1 = c->cx1;
        if (i0 < i1)
            run_glow(c->px + (size_t)j * c->w + i0, i1 - i0, i0, color, mx, far, top / (ro * ro - ri * ri), top);
    }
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
            if (color >> 24 == 255)
                run_mix(c->px + (size_t)dy * c->w + dx, 1, color, m);
            else
                blend(c->px + (size_t)dy * c->w + dx, color & 0xFFFFFFu, m / 255.0f * ca);
        }
    }
}
