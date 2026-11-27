/* The controller picture under Options > Controls > Control Style, as the
 * Switch's Pro Controller.
 *
 * The game draws an Xbox controller from three textures (CONTROLER_1 to _3
 * in its data: 256 x 128, 64 x 128 and 256 x 16, together a 320 x 144
 * picture), with red leader lines baked in that run from the labels to the
 * buttons. The Switch build maps buttons by position (docs/switch.md), so
 * the Switch button sits where each Xbox one did and the lines can stay:
 * each piece is found by a hash of its texels at upload, the controller
 * under its lines is replaced by a Pro Controller drawn here, and the
 * game's own line pixels go back on top. What moves:
 *
 * - The triggers' L and R badges become ZL and ZR.
 * - The White button (the Switch's L, docs/switch.md) gets an L badge at
 *   the end of its line, as the triggers have.
 * - Start (+) is at the top of a Pro Controller, so its line ends at a +
 *   badge where the Xbox Start was.
 *
 * Nothing from the disc is kept here: three hashes and where things sit
 * in the picture. */
#include "d3d_internal.h"

#include <math.h>
#include <string.h>

#define PW 320 /* the whole picture */
#define PH 144
#define SS 4   /* subsamples per texel, each way */

static const struct {
    uint64_t hash;
    int w, h, x, y; /* size, and where it sits in the picture */
} pieces[] = {
    {0xA6EC127CB362F047ull, 256, 128, 0, 0},
    {0xD558C47F21D5A106ull, 64, 128, 256, 0},
    {0x5C60FE085FBAA2E0ull, 256, 16, 32, 128}, /* the grips' feet, set in */
};
#define NPIECES 3

static uint32_t done[NPIECES][256 * 128]; /* level 0 as drawn */

int gdl_controller_piece(const GdlTexture *t)
{
    uint64_t h;
    int i;

    if (t->fmt != D3DFMT_P8)
        return -1;
    for (i = 0; i < NPIECES; i++) {
        if (t->width != (UINT)pieces[i].w || t->height != (UINT)pieces[i].h ||
            t->level_size[0] != (UINT)(pieces[i].w * pieces[i].h))
            continue;
        h = gdl_texfmt_hash64(GDL_TEXFMT_FNV64_INIT, t->mem + t->level_off[0], t->level_size[0]);
        if (h == pieces[i].hash)
            return i;
    }
    return -1;
}

/* ---- Where things are, in picture texels (the Xbox ones') ---- */

typedef struct {
    float x, y;
} P2;

static const P2 left_stick = {90.0f, 40.0f}, right_stick = {205.0f, 81.0f}, dpad = {103.0f, 81.0f};
/* The four face buttons where the Xbox's were, with the Switch letter in
 * each place: the Xbox Y (top), B (right), X (left), A (bottom). */
static const struct {
    P2 at;
    char letter;
} faces[4] = {
    {{207.0f, 33.0f}, 'X'},
    {{223.0f, 42.0f}, 'A'},
    {{207.0f, 50.0f}, 'Y'},
    {{223.0f, 57.0f}, 'B'},
};
static const struct {
    float x0, y0, x1, y1;
    const char *text;
} badges[] = {
    {56.0f, 3.0f, 78.0f, 18.0f, "ZL"},   /* the left trigger's line */
    {238.0f, 3.0f, 260.0f, 18.0f, "ZR"}, /* the right trigger's */
    {205.0f, 11.0f, 219.0f, 25.0f, "L"}, /* the White button's */
    {161.0f, 84.0f, 175.0f, 98.0f, "+"}, /* Start's */
};
#define NBADGES 4

/* ---- Shapes ---- */

static float len2(float x, float y)
{
    return sqrtf(x * x + y * y);
}

static float sd_circle(float x, float y, P2 c, float r)
{
    return len2(x - c.x, y - c.y) - r;
}

static float sd_round_rect(float x, float y, float cx, float cy, float hx, float hy, float r)
{
    float qx = fabsf(x - cx) - hx + r, qy = fabsf(y - cy) - hy + r;
    float ox = qx > 0.0f ? qx : 0.0f, oy = qy > 0.0f ? qy : 0.0f;
    float in = qx > qy ? qx : qy;
    return len2(ox, oy) + (in < 0.0f ? in : 0.0f) - r;
}

static float sd_capsule(float x, float y, float ax, float ay, float bx, float by, float r)
{
    float px = x - ax, py = y - ay, dx = bx - ax, dy = by - ay;
    float t = (px * dx + py * dy) / (dx * dx + dy * dy);
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    return len2(px - dx * t, py - dy * t) - r;
}

static float smin(float a, float b, float k)
{
    float h = 0.5f + 0.5f * (b - a) / k;
    h = h < 0.0f ? 0.0f : h > 1.0f ? 1.0f : h;
    return b + (a - b) * h - k * h * (1.0f - h);
}

/* The Pro Controller's outline: a wide top, a body, two grips. */
static float sd_body(float x, float y)
{
    float d = sd_round_rect(x, y, 160.0f, 40.0f, 101.0f, 31.0f, 27.0f);
    d = smin(d, sd_round_rect(x, y, 160.0f, 70.0f, 72.0f, 27.0f, 20.0f), 10.0f);
    d = smin(d, sd_capsule(x, y, 88.0f, 58.0f, 72.0f, 118.0f, 22.0f), 12.0f);
    d = smin(d, sd_capsule(x, y, 232.0f, 58.0f, 248.0f, 118.0f, 22.0f), 12.0f);
    return d;
}

/* A letter in a box of the given size centred on (cx, cy). */
static int letter_at(char c, float x, float y, float cx, float cy, float px_per_unit, float half_px)
{
    float u = 16.0f + (x - cx) / px_per_unit, v = 16.0f + (y - cy) / px_per_unit;
    if (u < 0.0f || u > 32.0f || v < 0.0f || v > 32.0f)
        return 0;
    return gdl_button_letter_hit(c, u, v, half_px / px_per_unit);
}

typedef struct {
    float r, g, b, a;
} Col;

static Col grey(float k)
{
    Col c = {k, k, k * 1.03f, 1.0f};
    return c;
}

/* A thumbstick: a dark well, a cap lit from the top left, a dished top. */
static int stick(float x, float y, P2 c, Col *out)
{
    float d = sd_circle(x, y, c, 13.0f);
    if (d > 0.0f)
        return 0;
    if (d > -2.5f) {
        *out = grey(0.05f);
    } else {
        float k = 0.30f - 0.010f * ((x - c.x) + (y - c.y));
        if (sd_circle(x, y, c, 7.0f) < 0.0f)
            k = 0.14f + 0.006f * ((x - c.x) + (y - c.y));
        if (fabsf(sd_circle(x, y, c, 7.0f)) < 0.6f)
            k = 0.09f;
        *out = grey(k);
    }
    return 1;
}

static int dpad_at(float x, float y, Col *out)
{
    float dx = fabsf(x - dpad.x), dy = fabsf(y - dpad.y);
    float arm = 12.0f, half = 4.2f, d;

    d = fminf(fmaxf(dx - half, dy - arm), fmaxf(dx - arm, dy - half));
    if (d > 0.0f)
        return 0;
    if (d > -1.0f) {
        *out = grey(0.04f);
    } else {
        float k = 0.26f - 0.006f * (y - dpad.y);
        /* a small arrow pressed into each arm */
        if ((dy < 1.6f - (dx - 6.0f) * 0.8f && dx > 6.0f && dx < 9.0f) ||
            (dx < 1.6f - (dy - 6.0f) * 0.8f && dy > 6.0f && dy < 9.0f))
            k = 0.12f;
        *out = grey(k);
    }
    return 1;
}

static int face_button(float x, float y, Col *out)
{
    int i;
    for (i = 0; i < 4; i++) {
        float d = sd_circle(x, y, faces[i].at, 6.4f);
        if (d > 0.0f)
            continue;
        if (d > -1.0f)
            *out = grey(0.03f);
        else if (letter_at(faces[i].letter, x, y, faces[i].at.x, faces[i].at.y, 0.42f, 0.75f))
            *out = grey(0.90f);
        else
            *out = grey(0.17f - 0.012f * (y - faces[i].at.y));
        return 1;
    }
    return 0;
}

/* -, +, Home and Capture between the sticks. */
static int small_buttons(float x, float y, Col *out)
{
    static const P2 minus = {136.0f, 27.0f}, plus = {184.0f, 27.0f}, home = {176.0f, 46.0f},
                    capture = {144.0f, 46.0f};
    float d;

    if (letter_at('-', x, y, minus.x, minus.y, 0.38f, 0.8f) ||
        letter_at('+', x, y, plus.x, plus.y, 0.38f, 0.8f)) {
        *out = grey(0.62f);
        return 1;
    }
    d = sd_circle(x, y, home, 4.6f);
    if (d < 0.0f) {
        *out = d > -1.0f ? grey(0.45f) : grey(0.10f);
        if (sd_circle(x, y, home, 1.6f) < 0.0f)
            *out = grey(0.45f);
        return 1;
    }
    d = sd_round_rect(x, y, capture.x, capture.y, 3.8f, 3.8f, 1.0f);
    if (d < 0.0f) {
        *out = d > -1.0f ? grey(0.40f) : grey(0.10f);
        if (sd_circle(x, y, capture, 1.6f) < 0.0f)
            *out = grey(0.40f);
        return 1;
    }
    return 0;
}

/* The controller under the lines, at one subsample. */
static Col controller_at(float x, float y)
{
    Col c = {0.0f, 0.0f, 0.0f, 0.0f};
    float d = sd_body(x, y);

    if (d > 0.0f)
        return c;
    if (stick(x, y, left_stick, &c) || stick(x, y, right_stick, &c) || dpad_at(x, y, &c) ||
        face_button(x, y, &c) || small_buttons(x, y, &c))
        return c;
    if (d > -1.3f)
        return grey(0.05f); /* the rim */
    {
        /* Charcoal, lighter towards the top, with a sheen along the top. */
        float k = 0.20f - 0.0006f * y;
        float top = sd_round_rect(x, y, 160.0f, 40.0f, 101.0f, 31.0f, 27.0f);
        if (y < 40.0f && top > -6.0f)
            k += 0.05f * (1.0f + top / 6.0f);
        return grey(k);
    }
}

/* A badge on top of everything: a dark plate, a light rim, light letters. */
static int badge_at(float x, float y, Col *out)
{
    int i;
    for (i = 0; i < NBADGES; i++) {
        float cx = 0.5f * (badges[i].x0 + badges[i].x1), cy = 0.5f * (badges[i].y0 + badges[i].y1);
        float hx = 0.5f * (badges[i].x1 - badges[i].x0), hy = 0.5f * (badges[i].y1 - badges[i].y0);
        float d = sd_round_rect(x, y, cx, cy, hx, hy, 2.5f);
        size_t n = strlen(badges[i].text), k;
        if (d > 0.0f)
            continue;
        *out = d > -1.1f ? grey(0.78f) : grey(0.10f);
        for (k = 0; k < n; k++) {
            float lx = cx + ((float)k - 0.5f * (float)(n - 1)) * 7.0f;
            if (letter_at(badges[i].text[k], x, y, lx, cy, 0.62f, 0.95f))
                *out = grey(0.92f);
        }
        return 1;
    }
    return 0;
}

/* The game's leader lines: their reddish brown (the Xbox controller's
 * own edge is a darker red, left out), outside the spots where
 * the Xbox picture has other red (its trigger badges, a mark at the top,
 * the red B and orange Y buttons, which the lines end on). */
static int is_line(uint32_t px, int x, int y)
{
    uint8_t c[4];
    int i;

    memcpy(c, &px, 4);
    if (c[3] < 16 || c[0] < 90 || c[0] < c[1] * 2 || c[0] < c[2] * 2)
        return 0;
    if ((x >= 55 && x <= 80 && y <= 19) || (x >= 236 && x <= 262 && y <= 19) ||
        (x >= 140 && x <= 170 && y >= 8 && y <= 15))
        return 0;
    for (i = 0; i < 4; i++) {
        float dx = (float)x + 0.5f - faces[i].at.x, dy = (float)y + 0.5f - faces[i].at.y;
        if (dx * dx + dy * dy < 7.5f * 7.5f)
            return 0;
    }
    return 1;
}

static uint32_t pack(Col c)
{
    uint8_t b[4];
    uint32_t v;
    float a = c.a > 1.0f ? 1.0f : c.a;
    b[0] = (uint8_t)(fminf(c.r, 1.0f) * 255.0f + 0.5f);
    b[1] = (uint8_t)(fminf(c.g, 1.0f) * 255.0f + 0.5f);
    b[2] = (uint8_t)(fminf(c.b, 1.0f) * 255.0f + 0.5f);
    b[3] = (uint8_t)(a * 255.0f + 0.5f);
    memcpy(&v, b, 4);
    return v;
}

static uint8_t line_mask[256 * 128];

/* A line texel has other line texels around it; the Xbox controller's
 * edge, which can come out the same colour, is a dotted single texel. */
static int keep_line(int w, int h, int x, int y)
{
    int i, j, n = 0;
    if (!line_mask[y * w + x])
        return 0;
    for (j = y - 2; j <= y + 2; j++)
        for (i = x - 2; i <= x + 2; i++)
            if (i >= 0 && j >= 0 && i < w && j < h)
                n += line_mask[j * w + i];
    return n >= 8;
}

static void draw_piece(int piece, const uint32_t *orig, uint32_t *out)
{
    int w = pieces[piece].w, h = pieces[piece].h, x, y, i, j;

    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
            line_mask[y * w + x] = (uint8_t)is_line(orig[y * w + x], x + pieces[piece].x, y + pieces[piece].y);

    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            int X = x + pieces[piece].x, Y = y + pieces[piece].y;
            Col acc = {0, 0, 0, 0};
            uint32_t o = orig[y * w + x];

            for (j = 0; j < SS; j++) {
                for (i = 0; i < SS; i++) {
                    float px = (float)X + ((float)i + 0.5f) / SS, py = (float)Y + ((float)j + 0.5f) / SS;
                    Col c;
                    if (!badge_at(px, py, &c))
                        c = controller_at(px, py);
                    /* premultiplied */
                    acc.r += c.r * c.a;
                    acc.g += c.g * c.a;
                    acc.b += c.b * c.a;
                    acc.a += c.a;
                }
            }
            acc.r /= SS * SS;
            acc.g /= SS * SS;
            acc.b /= SS * SS;
            acc.a /= SS * SS;
            /* The game's line on top, unless a badge covers the texel. */
            if (keep_line(w, h, x, y)) {
                Col b;
                float cx = (float)X + 0.5f, cy = (float)Y + 0.5f;
                if (!badge_at(cx, cy, &b)) {
                    uint8_t c[4];
                    float la;
                    memcpy(c, &o, 4);
                    la = c[3] / 255.0f;
                    acc.r = c[0] / 255.0f * la + acc.r * (1.0f - la);
                    acc.g = c[1] / 255.0f * la + acc.g * (1.0f - la);
                    acc.b = c[2] / 255.0f * la + acc.b * (1.0f - la);
                    acc.a = la + acc.a * (1.0f - la);
                }
            }
            if (acc.a > 0.0f) {
                acc.r /= acc.a;
                acc.g /= acc.a;
                acc.b /= acc.a;
            }
            out[y * w + x] = pack(acc);
        }
    }
}

void gdl_controller_piece_level(int piece, int level, int w, int h, uint32_t *out)
{
    int pw, ph, step = 1 << level, x, y, i, j;

    if (piece < 0 || piece >= NPIECES)
        return;
    pw = pieces[piece].w;
    ph = pieces[piece].h;
    if (level == 0) {
        if (w != pw || h != ph)
            return;
        draw_piece(piece, out, done[piece]);
        memcpy(out, done[piece], (size_t)pw * (size_t)ph * 4);
        return;
    }
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            unsigned acc[4] = {0, 0, 0, 0}, n = 0;
            for (j = 0; j < step; j++) {
                for (i = 0; i < step; i++) {
                    int sx = x * step + i, sy = y * step + j, k;
                    uint8_t c[4];
                    if (sx >= pw || sy >= ph)
                        continue;
                    memcpy(c, &done[piece][sy * pw + sx], 4);
                    for (k = 0; k < 4; k++)
                        acc[k] += c[k];
                    n++;
                }
            }
            if (n) {
                uint8_t c[4];
                for (i = 0; i < 4; i++)
                    c[i] = (uint8_t)((acc[i] + n / 2) / n);
                memcpy(&out[y * w + x], c, 4);
            } else {
                out[y * w + x] = 0;
            }
        }
    }
}
