/* The hero scene (ui_scene.h), drawn in a 752 x 352 design space. Every
 * colour blends night to day by the daylight d, then toward a warm tint
 * by dusk, which peaks while the sun is on the horizon. */
#include "ui_scene.h"

#include <math.h>

#define SW 752.0f
#define SH 352.0f
#define PI 3.14159265f

static float d_light, dusk; /* this frame's daylight and dusk, 0..1 */

static uint32_t pal(uint32_t night, uint32_t day, uint32_t tint, float weight)
{
    return ui_mix(ui_mix(night, day, d_light), tint, dusk * weight);
}

static void stars(UiCanvas *c, double t)
{
    static const float xy[16][3] = {
        {40, 30, 1.2f},  {96, 70, 1.0f},  {150, 22, 1.5f}, {212, 58, 1.1f}, {268, 34, 1.3f}, {330, 84, 1.0f},
        {388, 18, 1.6f}, {446, 52, 1.0f}, {508, 28, 1.4f}, {566, 76, 1.1f}, {618, 40, 1.2f}, {676, 20, 1.5f},
        {720, 64, 1.0f}, {120, 112, 1.1f}, {300, 128, 1.0f}, {690, 118, 1.2f}};
    float sa = ui_clamp01(1.0f - d_light * 1.6f);
    int i;

    if (sa <= 0.0f)
        return;
    for (i = 0; i < 16; i++) {
        float a = sa * (0.75f + 0.25f * sinf((float)t * 1.3f + i));
        ui_circle(c, xy[i][0], xy[i][1], xy[i][2], ui_alpha(UI_RGB(240, 232, 214), a));
    }
}

static void mountains(UiCanvas *c, uint32_t col)
{
    static const float ridge[] = {0, 206, 40, 176, 78, 192, 120, 150, 168, 184, 214, 160, 262, 196,
                                  318, 170, 372, 200, 430, 168, 486, 190, 540, 146, 600, 182, 652, 158,
                                  700, 186, 752, 164};
    int i;

    ui_begin(c);
    ui_move(c, 0, SH);
    for (i = 0; i < (int)(sizeof ridge / sizeof ridge[0]); i += 2)
        ui_line(c, ridge[i], ridge[i + 1]);
    ui_line(c, SW, SH);
    ui_fill(c, col);
}

/* A band of ground: a start height and two cubic segments, closed below. */
static void band(UiCanvas *c, float y0, float y1, float y2, float lift, uint32_t col)
{
    ui_begin(c);
    ui_move(c, 0, SH);
    ui_line(c, 0, y0);
    ui_cubic(c, 120, y0 - lift, 260, y1 + lift, 376, y1);
    ui_cubic(c, 500, y1 - lift, 640, y2 + lift, SW, y2);
    ui_line(c, SW, SH);
    ui_fill(c, col);
}

/* Merlons along a top edge from x0 to x1 at y. */
static void merlons(UiCanvas *c, float x0, float x1, float y, int n)
{
    float step = (x1 - x0) / (2 * n - 1);
    int i;

    for (i = 0; i < n; i++) {
        float x = x0 + 2 * i * step;
        ui_move(c, x, y);
        ui_line(c, x + step, y);
        ui_line(c, x + step, y + 10);
        ui_line(c, x, y + 10);
    }
}

/* The houses inside the walls: x, width, eaves and ridge heights. */
static const float houses[][4] = {
    {318, 34, 188, 166}, {350, 28, 182, 162}, {420, 30, 186, 168}, {450, 38, 178, 154},
    {598, 34, 180, 158}, {676, 30, 184, 164}, {704, 40, 176, 150}};

/* The roofs of the town behind its wall: gabled houses, a round keep with
 * a cone roof and a chapel spire. Drawn a step lighter than the wall. */
static void rooftops(UiCanvas *c, uint32_t col)
{
    int i;

    ui_begin(c);
    for (i = 0; i < (int)(sizeof houses / sizeof houses[0]); i++) {
        float x = houses[i][0], w = houses[i][1], eave = houses[i][2], ridge = houses[i][3];
        ui_move(c, x, 210);
        ui_line(c, x, eave);
        ui_line(c, x + w / 2, ridge);
        ui_line(c, x + w, eave);
        ui_line(c, x + w, 210);
        /* a chimney */
        ui_move(c, x + w * 0.7f, ridge + 8);
        ui_line(c, x + w * 0.7f, ridge - 2);
        ui_line(c, x + w * 0.7f + 5, ridge - 2);
        ui_line(c, x + w * 0.7f + 5, ridge + 12);
    }
    /* the keep */
    ui_move(c, 374, 210);
    ui_line(c, 374, 140);
    ui_line(c, 406, 140);
    ui_line(c, 406, 210);
    ui_move(c, 368, 142);
    ui_line(c, 390, 98);
    ui_line(c, 412, 142);
    /* the chapel and its spire */
    ui_move(c, 630, 210);
    ui_line(c, 630, 150);
    ui_line(c, 644, 150);
    ui_line(c, 644, 120);
    ui_line(c, 651, 62);
    ui_line(c, 658, 120);
    ui_line(c, 658, 150);
    ui_line(c, 672, 150);
    ui_line(c, 672, 210);
    ui_fill(c, col);
}

/* The town wall across the view, its gatehouse and two squat towers. */
static void town_wall(UiCanvas *c, uint32_t col)
{
    ui_begin(c);
    ui_move(c, 286, 266);
    ui_line(c, 286, 204);
    ui_line(c, SW + 10, 204);
    ui_line(c, SW + 10, 266);
    merlons(c, 286, 486, 196, 11);
    merlons(c, 586, SW + 10, 196, 9);
    /* the gatehouse */
    ui_move(c, 486, 266);
    ui_line(c, 486, 160);
    ui_line(c, 586, 160);
    ui_line(c, 586, 266);
    merlons(c, 482, 590, 150, 6);
    /* towers along the wall */
    ui_move(c, 296, 266);
    ui_line(c, 296, 178);
    ui_line(c, 330, 178);
    ui_line(c, 330, 266);
    merlons(c, 292, 334, 170, 3);
    ui_move(c, 690, 266);
    ui_line(c, 690, 178);
    ui_line(c, 724, 178);
    ui_line(c, 724, 266);
    merlons(c, 686, 728, 170, 3);
    ui_fill(c, col);
}

/* The gate's arch, as a path: posts at x0 and x1 from the ground at yb, a
 * round top whose crown is at yt. */
static void arch_path(UiCanvas *c, float x0, float x1, float yt, float yb)
{
    float r = (x1 - x0) / 2, cx = x0 + r, k = r * 0.5523f;

    ui_move(c, x0, yb);
    ui_line(c, x0, yt + r);
    ui_cubic(c, x0, yt + r - k, cx - k, yt, cx, yt);
    ui_cubic(c, cx + k, yt, x1, yt + r - k, x1, yt + r);
    ui_line(c, x1, yb);
}

/* Lit windows in the houses, the keep and the chapel. */
static void windows(UiCanvas *c, uint32_t dark, float lit)
{
    static const float w[][2] = {{334, 190}, {464, 184}, {612, 186}, {720, 182},
                                 {390, 152}, {390, 176}, {651, 128}};
    int i;

    for (i = 0; i < (int)(sizeof w / sizeof w[0]); i++) {
        uint32_t col = ui_mix(dark, UI_RGB(255, 176, 84), lit * (0.75f + 0.25f * (i & 1)));
        ui_begin(c);
        arch_path(c, w[i][0] - 3, w[i][0] + 3, w[i][1], w[i][1] + 12);
        ui_fill(c, col);
    }
}

static float flicker(double t, int i)
{
    return 0.86f + 0.09f * sinf((float)t * 13.0f + i * 2.1f) + 0.05f * sinf((float)t * 29.0f + i * 1.3f);
}

static void torch(UiCanvas *c, float x, float y, double t, int i, float night)
{
    float f = flicker(t, i), hgt = 13.0f * f, r;
    float glow = 0.35f + 0.65f * night;

    /* Glow: stacked low-alpha discs. */
    for (r = 34.0f; r >= 6.0f; r -= 4.0f)
        ui_circle(c, x, y - 4, r * (0.92f + 0.08f * f), ui_alpha(UI_RGB(255, 150, 60), 0.035f * glow));
    /* The bracket and the cup. */
    ui_rect(c, x - 1.2f, y, 2.4f, 14, UI_RGB(30, 24, 22));
    ui_begin(c);
    ui_move(c, x - 5, y);
    ui_line(c, x + 5, y);
    ui_line(c, x + 3, y + 5);
    ui_line(c, x - 3, y + 5);
    ui_fill(c, UI_RGB(48, 38, 34));
    /* The flame: a teardrop, a hot core inside it. */
    ui_begin(c);
    ui_move(c, x, y - hgt);
    ui_cubic(c, x + 2, y - hgt * 0.6f, x + 5, y - 3, x, y);
    ui_cubic(c, x - 5, y - 3, x - 2, y - hgt * 0.6f, x, y - hgt);
    ui_fill(c, UI_RGB(250, 140, 50));
    ui_begin(c);
    ui_move(c, x, y - hgt * 0.6f);
    ui_cubic(c, x + 1, y - hgt * 0.35f, x + 3, y - 2, x, y);
    ui_cubic(c, x - 3, y - 2, x - 1, y - hgt * 0.35f, x, y - hgt * 0.6f);
    ui_fill(c, UI_RGB(255, 226, 150));
}

/* Sparks rising from the torches, fading as they go. */
static void embers(UiCanvas *c, double t)
{
    int i;

    for (i = 0; i < 14; i++) {
        float tx = i & 1 ? 584.0f : 488.0f;
        float speed = 14.0f + (float)((i * 7) % 11);
        float rise = fmodf((float)t * speed + i * 23.0f, 70.0f);
        float x = tx + 4.0f * sinf((float)t * 1.7f + i) + (float)((i * 13) % 9) - 4.0f;
        float a = 1.0f - rise / 70.0f;
        ui_circle(c, x, 192.0f - rise, 1.1f, ui_alpha(UI_RGB(255, 186, 90), a * 0.9f));
    }
}

/* A cloaked body, seen from behind: hooded (a point on top) or bare-headed,
 * h tall, standing at (x, y). */
static void body(UiCanvas *c, float x, float y, float h, float broad, int hood, uint32_t col)
{
    float s = h / 64.0f, w = broad * s;

    ui_begin(c);
    ui_move(c, x - 9 * w, y - 46 * s);
    ui_cubic(c, x - 14 * w, y - 42 * s, x - 15 * w, y - 30 * s, x - 16 * w, y - 18 * s);
    ui_cubic(c, x - 17 * w, y - 10 * s, x - 19 * w, y - 3 * s, x - 20 * w, y);
    ui_line(c, x + 20 * w, y);
    ui_cubic(c, x + 19 * w, y - 3 * s, x + 17 * w, y - 10 * s, x + 16 * w, y - 18 * s);
    ui_cubic(c, x + 15 * w, y - 30 * s, x + 14 * w, y - 42 * s, x + 9 * w, y - 46 * s);
    ui_fill(c, col);
    if (hood) {
        ui_begin(c);
        ui_move(c, x, y - 64 * s);
        ui_cubic(c, x + 7 * s, y - 60 * s, x + 10 * s, y - 52 * s, x + 9 * s, y - 44 * s);
        ui_line(c, x - 9 * s, y - 44 * s);
        ui_cubic(c, x - 10 * s, y - 52 * s, x - 6 * s, y - 62 * s, x, y - 64 * s);
        ui_fill(c, col);
    } else {
        ui_circle(c, x, y - 52 * s, 7 * s, col);
    }
}

/* Four adventurers walking up the road to the gate, seen from behind: a
 * fighter with a raised blade, a lantern-bearer, a mage with a glowing
 * staff and an archer. Generic silhouettes, nobody's own characters. */
static void party(UiCanvas *c, double t, uint32_t col, float night)
{
    float bob[4];
    int i;

    for (i = 0; i < 4; i++)
        bob[i] = 1.2f * sinf((float)t * 3.2f + i * 1.7f);
    { /* the archer, furthest back on the left */
        float x = 502, y = 318 + bob[3], s = 52 / 64.0f;
        body(c, x, y, 52, 0.9f, 1, col);
        ui_begin(c);
        ui_move(c, x - 14 * s, y - 62 * s);
        ui_cubic(c, x - 28 * s, y - 44 * s, x - 28 * s, y - 20 * s, x - 14 * s, y - 2 * s);
        ui_cubic(c, x - 24 * s, y - 20 * s, x - 24 * s, y - 44 * s, x - 14 * s, y - 62 * s);
        ui_fill(c, col);
        {
            float str[] = {x - 14 * s, y - 62 * s, x - 14 * s, y - 2 * s};
            ui_polyline(c, str, 2, 0.8f, col);
        }
    }
    { /* the wizard, further back on the right; the orb glows */
        float x = 546, y = 316 + bob[2], s = 52 / 64.0f;
        float staff[] = {x + 13 * s, y - 70 * s, x + 16 * s, y + 1};
        float glow = 0.5f + 0.5f * night, pulse = 0.85f + 0.15f * sinf((float)t * 2.3f);
        body(c, x, y, 52, 0.95f, 1, col);
        ui_polyline(c, staff, 2, 1.8f, col);
        ui_circle(c, staff[0], staff[1], 9 * pulse, ui_alpha(UI_RGB(140, 190, 255), 0.18f * glow));
        ui_circle(c, staff[0], staff[1], 5 * pulse, ui_alpha(UI_RGB(160, 210, 255), 0.35f * glow));
        ui_circle(c, staff[0], staff[1], 2.2f, ui_mix(col, UI_RGB(200, 230, 255), glow));
    }
    { /* the lantern-bearer, nearer on the left, the lantern held out */
        float x = 466, y = 344 + bob[1], s = 60 / 64.0f;
        float arm[] = {x - 14 * s, y - 40 * s, x - 26 * s, y - 30 * s, x - 26 * s, y - 24 * s};
        float lx = x - 26 * s, ly = y - 18 * s, sway = 1.5f * sinf((float)t * 3.2f + 1.0f);
        float glow = 0.4f + 0.6f * night;
        body(c, x, y, 60, 1.05f, 1, col);
        ui_polyline(c, arm, 3, 2.2f, col);
        ui_circle(c, lx + sway, ly, 14, ui_alpha(UI_RGB(255, 170, 70), 0.10f * glow));
        ui_circle(c, lx + sway, ly, 7, ui_alpha(UI_RGB(255, 190, 90), 0.25f * glow));
        ui_round_rect(c, lx + sway - 3, ly - 4, 6, 8, 1.5f, ui_mix(col, UI_RGB(255, 210, 120), glow));
    }
    { /* the warrior, nearest on the right, a broad blade raised */
        float x = 590, y = 348 + bob[0], s = 64 / 64.0f;
        body(c, x, y, 64, 1.25f, 0, col);
        ui_begin(c);
        ui_move(c, x + 20 * s, y - 40 * s);
        ui_line(c, x + 42 * s, y - 86 * s);
        ui_line(c, x + 46 * s, y - 84 * s);
        ui_line(c, x + 25 * s, y - 37 * s);
        ui_fill(c, col);
        {
            float guard[] = {x + 15 * s, y - 42 * s, x + 29 * s, y - 35 * s};
            ui_polyline(c, guard, 2, 2.6f, col);
        }
    }
}

/* Bats over the castle at dusk and night: a V whose wings beat. */
static void bats(UiCanvas *c, double t, uint32_t col, float night)
{
    int i;

    if (night < 0.2f)
        return;
    for (i = 0; i < 6; i++) {
        float speed = 22.0f + (float)((i * 11) % 13);
        float x = 380.0f + fmodf((float)t * speed + i * 97.0f, 420.0f) - 40.0f;
        float y = 60.0f + (float)((i * 37) % 70) + 10.0f * sinf((float)t * 0.9f + i * 2.0f);
        float flap = 4.0f * sinf((float)t * 14.0f + i * 1.3f), span = 6.0f + (i % 3);
        float p[] = {x - span, y - flap, x - span * 0.4f, y + 1, x, y - 1, x + span * 0.4f, y + 1, x + span, y - flap};
        ui_polyline(c, p, 5, 1.3f, ui_alpha(col, ui_clamp01((night - 0.2f) * 2.0f)));
    }
}

/* Ghosts drifting by the walls at night: a pale head and a wavering tail. */
static void ghosts(UiCanvas *c, double t, float night)
{
    int i;

    if (night < 0.3f)
        return;
    for (i = 0; i < 2; i++) {
        float x = (i ? 690.0f : 380.0f) + 26.0f * sinf((float)t * 0.35f + i * 3.0f);
        float y = (i ? 214.0f : 228.0f) + 6.0f * sinf((float)t * 1.1f + i);
        float w = 2.5f * sinf((float)t * 3.0f + i);
        float a = 0.32f * ui_clamp01((night - 0.3f) * 2.0f) * (0.8f + 0.2f * sinf((float)t * 0.7f + i));
        uint32_t col = ui_alpha(UI_RGB(200, 220, 235), a);
        ui_begin(c);
        ui_move(c, x - 8, y);
        ui_cubic(c, x - 8, y - 12, x + 8, y - 12, x + 8, y);
        ui_cubic(c, x + 8, y + 8, x + 4 + w, y + 14, x + 2 + w, y + 22);
        ui_cubic(c, x - 1 + w, y + 16, x - 4, y + 12, x - 6 - w, y + 18);
        ui_cubic(c, x - 7, y + 10, x - 8, y + 6, x - 8, y);
        ui_fill(c, col);
        ui_circle(c, x - 3, y - 2, 1.4f, ui_alpha(UI_RGB(20, 24, 40), a * 2.2f));
        ui_circle(c, x + 3, y - 2, 1.4f, ui_alpha(UI_RGB(20, 24, 40), a * 2.2f));
    }
}

/* Eyes that glow red in the dark. */
static void eyes(UiCanvas *c, float x, float y, float gap, float r, float night)
{
    uint32_t col = ui_alpha(UI_RGB(255, 70, 40), 0.25f + 0.75f * night);
    ui_circle(c, x - gap / 2, y, r, col);
    ui_circle(c, x + gap / 2, y, r, col);
}

/* A zombie, h tall at (x, y), shambling toward dir (-1 left, 1 right):
 * hunched, arms out in front. */
static void zombie(UiCanvas *c, float x, float y, float h, int dir, double t, int i, uint32_t col, float night)
{
    float s = h / 60.0f, d = (float)dir;
    float sway = sinf((float)t * 1.4f + i * 2.3f);
    float lean = 6 * s + 2 * s * sway;
    float hx = x + d * (lean + 4 * s), hy = y - 52 * s;
    float leg1[] = {x - 4 * s, y - 24 * s, x - 6 * s + 3 * s * sway, y};
    float leg2[] = {x + 4 * s, y - 24 * s, x + 5 * s - 3 * s * sway, y};
    float arm1[] = {x + d * lean * 0.6f, y - 42 * s, x + d * (lean + 20 * s), y - 40 * s + 2 * s * sway};
    float arm2[] = {x + d * lean * 0.4f, y - 40 * s, x + d * (lean + 17 * s), y - 35 * s - 2 * s * sway};

    ui_polyline(c, leg1, 2, 5 * s, col);
    ui_polyline(c, leg2, 2, 5 * s, col);
    ui_begin(c);
    ui_move(c, x - 8 * s, y - 22 * s);
    ui_line(c, x + 8 * s, y - 22 * s);
    ui_line(c, x + d * lean + 7 * s, y - 46 * s);
    ui_line(c, x + d * lean - 7 * s, y - 46 * s);
    ui_fill(c, col);
    ui_polyline(c, arm1, 2, 4 * s, col);
    ui_polyline(c, arm2, 2, 4 * s, col);
    ui_circle(c, hx, hy, 6.5f * s, col);
    eyes(c, hx + d * 2 * s, hy - 1 * s, 4 * s, 1.0f * s, night);
}

/* An orc: broad, tusked, a spiked club raised. */
static void orc(UiCanvas *c, float x, float y, float h, int dir, double t, uint32_t col, float night)
{
    float s = h / 60.0f, d = (float)dir, breathe = 1.2f * s * sinf((float)t * 1.8f);
    float hy = y - 50 * s - breathe;
    float club = 0.25f * sinf((float)t * 1.1f);
    float hx0 = x - d * 14 * s, hy0 = y - 40 * s;
    float cx = hx0 - d * (6 + 10 * club) * s, cy = hy0 - 26 * s;
    float arm[] = {x - d * 12 * s, y - 38 * s - breathe, hx0, hy0 - 6 * s, cx, cy};
    float legs1[] = {x - 8 * s, y - 18 * s, x - 10 * s, y};
    float legs2[] = {x + 8 * s, y - 18 * s, x + 10 * s, y};

    ui_polyline(c, legs1, 2, 8 * s, col);
    ui_polyline(c, legs2, 2, 8 * s, col);
    ui_begin(c);
    ui_move(c, x - 14 * s, y - 16 * s);
    ui_line(c, x + 14 * s, y - 16 * s);
    ui_line(c, x + 19 * s, y - 42 * s - breathe);
    ui_line(c, x - 19 * s, y - 42 * s - breathe);
    ui_fill(c, col);
    ui_circle(c, x + d * 2 * s, hy, 9 * s, col);
    ui_polyline(c, arm, 3, 6 * s, col);
    /* the club and its spikes */
    {
        float shaft[] = {cx, cy, cx - d * 4 * s, cy - 16 * s};
        ui_polyline(c, shaft, 2, 4 * s, col);
        ui_circle(c, cx - d * 5 * s, cy - 19 * s, 6 * s, col);
        ui_circle(c, cx - d * 11 * s, cy - 19 * s, 1.8f * s, col);
        ui_circle(c, cx - d * 5 * s, cy - 26 * s, 1.8f * s, col);
        ui_circle(c, cx + d * 1 * s, cy - 21 * s, 1.8f * s, col);
    }
    /* tusks */
    {
        uint32_t tusk = ui_mix(UI_RGB(200, 190, 160), col, 0.35f + 0.4f * night);
        float t1[] = {x + d * 5 * s, hy + 4 * s, x + d * 7 * s, hy - 1 * s};
        float t2[] = {x - d * 1 * s, hy + 4 * s, x - d * 2 * s, hy - 1 * s};
        ui_polyline(c, t1, 2, 1.6f * s, tusk);
        ui_polyline(c, t2, 2, 1.6f * s, tusk);
    }
    eyes(c, x + d * 4 * s, hy - 3 * s, 6 * s, 1.3f * s, night);
}

/* A skeleton with a sword: bones in pale lines. */
static void skeleton(UiCanvas *c, float x, float y, float h, int dir, double t, float night)
{
    float s = h / 60.0f, d = (float)dir, rattle = 1.5f * s * sinf((float)t * 5.0f);
    uint32_t bone = ui_mix(UI_RGB(196, 186, 160), UI_RGB(70, 66, 60), 0.6f * night);
    float spine[] = {x, y - 26 * s, x + d * 2 * s, y - 48 * s};
    float leg1[] = {x, y - 26 * s, x - 5 * s, y - 13 * s, x - 6 * s, y};
    float leg2[] = {x, y - 26 * s, x + 5 * s, y - 13 * s, x + 7 * s, y};
    float arm[] = {x + d * 2 * s, y - 45 * s, x + d * 10 * s, y - 36 * s, x + d * 17 * s, y - 40 * s + rattle};
    float blade[] = {x + d * 17 * s, y - 40 * s + rattle, x + d * 30 * s, y - 60 * s + rattle};
    int r;

    ui_polyline(c, leg1, 3, 2.2f * s, bone);
    ui_polyline(c, leg2, 3, 2.2f * s, bone);
    ui_polyline(c, spine, 2, 2.4f * s, bone);
    for (r = 0; r < 3; r++) {
        float rib[] = {x - 6 * s + d * r * 0.6f * s, y - (34 + 4 * r) * s, x + 6 * s + d * r * 0.6f * s,
                       y - (34 + 4 * r) * s};
        ui_polyline(c, rib, 2, 1.6f * s, bone);
    }
    ui_polyline(c, arm, 3, 2.0f * s, bone);
    ui_polyline(c, blade, 2, 2.0f * s, ui_mix(bone, UI_RGB(220, 226, 236), 0.3f));
    ui_circle(c, x + d * 3 * s, y - 55 * s, 6 * s, bone);
    eyes(c, x + d * 4 * s, y - 56 * s, 4.5f * s, 1.3f * s, 0.4f + 0.6f * night);
}

/* A horned demon crouched on a tower, its wings beating slowly. */
static void demon(UiCanvas *c, float x, float y, double t, uint32_t col, float night)
{
    float flap = 6.0f * sinf((float)t * 2.2f);

    ui_begin(c);
    /* the wings */
    ui_move(c, x - 4, y - 16);
    ui_line(c, x - 22, y - 30 - flap);
    ui_line(c, x - 18, y - 20 - flap * 0.5f);
    ui_line(c, x - 26, y - 18 - flap * 0.3f);
    ui_line(c, x - 6, y - 10);
    ui_move(c, x + 4, y - 16);
    ui_line(c, x + 22, y - 30 - flap);
    ui_line(c, x + 18, y - 20 - flap * 0.5f);
    ui_line(c, x + 26, y - 18 - flap * 0.3f);
    ui_line(c, x + 6, y - 10);
    ui_fill(c, col);
    /* body, crouched */
    ui_begin(c);
    ui_move(c, x - 8, y);
    ui_line(c, x + 8, y);
    ui_line(c, x + 6, y - 18);
    ui_line(c, x - 6, y - 18);
    ui_fill(c, col);
    ui_circle(c, x, y - 21, 5, col);
    {
        float h1[] = {x - 3, y - 24, x - 7, y - 31, x - 5, y - 34};
        float h2[] = {x + 3, y - 24, x + 7, y - 31, x + 5, y - 34};
        ui_polyline(c, h1, 3, 1.6f, col);
        ui_polyline(c, h2, 3, 1.6f, col);
    }
    eyes(c, x, y - 21, 3.6f, 0.9f, night);
}

/* The town is taken: firelight behind the roofs, brighter at night. */
static void fire_glow(UiCanvas *c, double t, float night)
{
    static const float cx[] = {390, 520, 650, 740};
    float f = 0.9f + 0.1f * sinf((float)t * 1.7f);
    float a = (0.018f + 0.03f * night) * f, r;
    int i, x0 = c->cx0, y0 = c->cy0, x1 = c->cx1, y1 = c->cy1;

    /* Stacked soft discs on the roofline, cut off at the wall's foot. */
    ui_clip(c, 0, 0, SW, 214);
    if (c->cx0 < x0) c->cx0 = x0;
    if (c->cy0 < y0) c->cy0 = y0;
    if (c->cx1 > x1) c->cx1 = x1;
    if (c->cy1 > y1) c->cy1 = y1;
    for (i = 0; i < 4; i++)
        for (r = 110.0f; r >= 30.0f; r -= 6.0f)
            ui_circle(c, cx[i], 214, r, ui_alpha(UI_RGB(255, 120, 40), a));
    c->cx0 = x0;
    c->cy0 = y0;
    c->cx1 = x1;
    c->cy1 = y1;
}

/* Flames on a burning roof: two flickering tongues. */
static void roof_fire(UiCanvas *c, float x, float y, float h, double t, int i)
{
    int k;

    for (k = 0; k < 2; k++) {
        float f = 0.8f + 0.2f * sinf((float)t * (9.0f + k * 4) + i * 1.9f + k);
        float fx = x + (k ? 5.0f : -4.0f), fh = h * f * (k ? 0.75f : 1.0f);
        ui_begin(c);
        ui_move(c, fx, y - fh);
        ui_cubic(c, fx + fh * 0.2f, y - fh * 0.6f, fx + fh * 0.4f, y - fh * 0.2f, fx, y);
        ui_cubic(c, fx - fh * 0.4f, y - fh * 0.2f, fx - fh * 0.2f, y - fh * 0.6f, fx, y - fh);
        ui_fill(c, k ? UI_RGB(255, 200, 110) : UI_RGB(250, 120, 40));
    }
}

/* Smoke rising from the town and drifting east. */
static void smoke(UiCanvas *c, double t, float night)
{
    static const float base[] = {340, 466, 612, 724};
    uint32_t col = ui_mix(UI_RGB(96, 90, 92), UI_RGB(34, 30, 36), night);
    int i, j;

    for (i = 0; i < 4; i++)
        for (j = 0; j < 8; j++) {
            float ph = (float)fmod(t * 0.07 + j / 8.0 + i * 0.29, 1.0);
            float x = base[i] + ph * 46.0f + 4.0f * sinf((float)t * 0.5f + j + i);
            float y = 176.0f - ph * 150.0f;
            ui_circle(c, x, y, 5.0f + ph * 16.0f, ui_alpha(col, 0.3f * (1.0f - ph)));
        }
}

/* A tattered banner on a pole, waving. */
static void banner(UiCanvas *c, float x, float y, double t, uint32_t pole, uint32_t cloth)
{
    float p[] = {x, y, x, y - 34};
    int i;

    ui_polyline(c, p, 2, 1.6f, pole);
    ui_begin(c);
    ui_move(c, x, y - 32);
    for (i = 1; i <= 6; i++) {
        float u = i / 6.0f;
        ui_line(c, x + 22 * u, y - 32 + 2.0f * sinf((float)t * 3.0f - u * 5.0f) * u);
    }
    /* the ragged fly end */
    ui_line(c, x + 18, y - 25 + 2.0f * sinf((float)t * 3.0f - 4.0f));
    ui_line(c, x + 22, y - 20 + 2.0f * sinf((float)t * 3.0f - 5.0f));
    for (i = 6; i >= 0; i--) {
        float u = i / 6.0f;
        ui_line(c, x + 22 * u, y - 16 + 2.0f * sinf((float)t * 3.0f - u * 5.0f) * u);
    }
    ui_fill(c, cloth);
}

/* The monsters holding the walls, drawn before the wall so the merlons
 * hide their feet: zombies and skeletons on the wall-walk, an orc on the
 * gatehouse, a demon on the east tower, their banners over the gate.
 * Generic monsters, all original silhouettes. */
static void garrison(UiCanvas *c, double t, uint32_t col, float night)
{
    uint32_t rot = ui_mix(col, UI_RGB(40, 60, 30), 0.25f);
    uint32_t cloth = ui_mix(UI_RGB(120, 26, 30), UI_RGB(52, 12, 18), night);

    banner(c, 492, 152, t, col, cloth);
    banner(c, 578, 152, t + 0.7, col, cloth);
    /* Each paces its stretch of wall, facing the way it walks. */
#define PACE(i, range, speed) (range) * sinf((float)t * (speed) + (i) * 1.9f)
#define FACING(i, speed) (cosf((float)t * (speed) + (i) * 1.9f) >= 0.0f ? 1 : -1)
    zombie(c, 352 + PACE(0, 16, 0.22f), 210, 24, FACING(0, 0.22f), t, 0, rot, night);
    skeleton(c, 424 + PACE(1, 20, 0.3f), 210, 26, FACING(1, 0.3f), t, night);
    orc(c, 540 + PACE(2, 10, 0.18f), 166, 34, FACING(2, 0.18f), t, col, night);
    zombie(c, 614 + PACE(3, 12, 0.25f), 210, 22, FACING(3, 0.25f), t, 1, rot, night);
    skeleton(c, 660 + PACE(4, 14, 0.34f), 210, 25, FACING(4, 0.34f), t + 1.3, night);
#undef PACE
#undef FACING
    demon(c, 707, 170, t, col, night);
}

/* The town gate: a round arch of dressed stone with a keystone, firelight
 * behind it, and an iron portcullis raised just enough for a zombie to
 * stoop out under it. */
static void gate(UiCanvas *c, double t, uint32_t stone, uint32_t zcol, float night)
{
    const float cx = 536, cy = 222, ri = 27, ro = 35, yb = 266;
    float burn = 0.45f + 0.55f * night;
    float drop = 244 + 2.0f * sinf((float)t * 0.4f); /* the portcullis's foot */
    uint32_t ring = ui_mix(stone, UI_RGB(255, 255, 255), 0.10f);
    uint32_t joint = ui_mix(stone, UI_RGB(0, 0, 0), 0.35f);
    uint32_t iron = ui_mix(UI_RGB(52, 46, 46), UI_RGB(14, 12, 14), night);
    float x, y;
    int k;

    ui_begin(c);
    arch_path(c, cx - ro, cx + ro, cy - ro, yb);
    ui_fill(c, ring);
    ui_begin(c);
    arch_path(c, cx - ri, cx + ri, cy - ri, yb);
    ui_fill_vgrad(c, cy - ri, ui_mix(UI_RGB(10, 8, 12), UI_RGB(130, 62, 28), burn), yb,
                  ui_mix(UI_RGB(18, 14, 18), UI_RGB(230, 124, 50), burn));
    zombie(c, cx + 2, yb, 38, -1, t, 4, zcol, night);
    /* The arch's joints and its keystone. */
    for (k = 1; k < 8; k++) {
        float a = PI * k / 8, ca = cosf(a), sa = sinf(a);
        float j[] = {cx - ca * ri, cy - sa * ri, cx - ca * ro, cy - sa * ro};
        ui_polyline(c, j, 2, 0.9f, joint);
    }
    ui_begin(c);
    ui_move(c, cx - 5, cy - ro - 2);
    ui_line(c, cx + 5, cy - ro - 2);
    ui_line(c, cx + 3.5f, cy - ri + 1);
    ui_line(c, cx - 3.5f, cy - ri + 1);
    ui_fill(c, ui_mix(ring, UI_RGB(255, 255, 255), 0.08f));
    /* The portcullis: a grille clipped to the arch, spiked at the foot. */
    for (x = cx - ri + 4; x < cx + ri - 1; x += 7) {
        float dx = x - cx, top = cy - sqrtf(ri * ri - dx * dx);
        float bar[] = {x, top, x, drop};
        ui_polyline(c, bar, 2, 2.2f, iron);
        ui_begin(c);
        ui_move(c, x - 1.8f, drop);
        ui_line(c, x + 1.8f, drop);
        ui_line(c, x, drop + 5);
        ui_fill(c, iron);
    }
    for (y = cy - ri + 7; y < drop - 1; y += 8) {
        float h = y < cy ? sqrtf(ri * ri - (cy - y) * (cy - y)) : ri;
        float bar[] = {cx - h + 1, y, cx + h - 1, y};
        ui_polyline(c, bar, 2, 1.8f, iron);
    }
}

void ui_scene_draw(UiCanvas *c, float bx, float by, float bw, float bh, double t)
{
    float k = fmaxf(bw / SW, bh / SH);
    float x0 = bx + (bw - SW * k) / 2, y0 = by + (bh - SH * k) * 0.55f;
    float old_scale = c->scale, old_ox = c->ox, old_oy = c->oy;
    float p, ang, e, night;
    uint32_t sky_top, sky_bot, castle_col, monster_col;

    ui_clip(c, bx, by, bw, bh);
    c->scale = old_scale * k;
    c->ox = (x0 + old_ox) / k;
    c->oy = (y0 + old_oy) / k;

    p = (float)fmod(t / UI_SCENE_DAY + 0.62, 1.0); /* +0.62 opens at dusk */
    ang = p * 2 * PI;
    e = sinf(ang);
    d_light = ui_clamp01((e + 0.12f) / 0.42f);
    dusk = ui_clamp01(1.0f - fabsf(e) / 0.28f) * 0.85f;
    night = 1.0f - d_light;

    sky_top = pal(UI_RGB(10, 10, 26), UI_RGB(70, 110, 160), UI_RGB(60, 40, 80), 0.7f);
    sky_bot = pal(UI_RGB(36, 28, 58), UI_RGB(186, 200, 210), UI_RGB(232, 120, 70), 1.0f);
    ui_vgrad_rect(c, -SW, 0, SW * 3, SH, sky_top, sky_bot);
    stars(c, t);
    {
        float sx = 376 - 330 * cosf(ang), sy = 262 - 230 * sinf(ang);
        float mx = 376 + 330 * cosf(ang), my = 262 + 230 * sinf(ang);
        ui_circle(c, sx, sy, 26, ui_mix(UI_RGB(255, 154, 74), UI_RGB(255, 243, 196), ui_clamp01(e * 2.5f)));
        ui_circle(c, mx, my, 22, UI_RGB(243, 226, 184));
        ui_circle(c, mx + 9, my - 6, 19, ui_mix(sky_top, sky_bot, my / SH));
    }
    mountains(c, pal(UI_RGB(24, 22, 40), UI_RGB(110, 118, 140), UI_RGB(80, 52, 76), 0.8f));
    band(c, 228, 236, 224, 8, pal(UI_RGB(30, 26, 36), UI_RGB(96, 104, 84), UI_RGB(110, 70, 64), 0.6f));
    castle_col = pal(UI_RGB(20, 18, 30), UI_RGB(88, 86, 98), UI_RGB(70, 46, 60), 0.7f);
    fire_glow(c, t, night);
    rooftops(c, ui_mix(castle_col, sky_bot, 0.18f));
    windows(c, ui_mix(castle_col, UI_RGB(0, 0, 0), 0.2f), 0.4f + 0.6f * night);
    roof_fire(c, 335, 168, 12, t, 0);
    roof_fire(c, 469, 156, 14, t, 1);
    roof_fire(c, 721, 152, 13, t, 2);
    smoke(c, t, night);
    monster_col = pal(UI_RGB(12, 12, 14), UI_RGB(40, 38, 34), UI_RGB(34, 22, 22), 0.4f);
    garrison(c, t, monster_col, night);
    town_wall(c, castle_col);
    {
        /* Arrow slits in the gatehouse, lit at night. */
        uint32_t dark = ui_mix(castle_col, UI_RGB(0, 0, 0), 0.3f);
        ui_rect(c, 512, 168, 4, 12, ui_mix(dark, UI_RGB(255, 176, 84), night));
        ui_rect(c, 556, 168, 4, 12, ui_mix(dark, UI_RGB(255, 176, 84), night * 0.85f));
    }
    bats(c, t, UI_RGB(8, 6, 12), night);
    gate(c, t, castle_col, ui_mix(monster_col, UI_RGB(40, 60, 30), 0.25f), night);
    band(c, 270, 262, 272, 6, pal(UI_RGB(22, 18, 28), UI_RGB(70, 78, 60), UI_RGB(80, 52, 48), 0.6f));
    /* The road to the gate. */
    ui_begin(c);
    ui_move(c, 514, 266);
    ui_line(c, 558, 266);
    ui_cubic(c, 580, 300, 610, 330, 640, SH);
    ui_line(c, 400, SH);
    ui_cubic(c, 440, 330, 480, 300, 514, 266);
    ui_fill(c, pal(UI_RGB(40, 34, 40), UI_RGB(140, 124, 100), UI_RGB(130, 90, 70), 0.5f));
    torch(c, 486, 204, t, 0, night);
    torch(c, 586, 204, t, 1, night);
    embers(c, t);
    /* The near ground on either side of the road. */
    ui_begin(c);
    ui_move(c, 0, SH);
    ui_line(c, 0, 296);
    ui_cubic(c, 120, 286, 300, 300, 410, 330);
    ui_line(c, 400, SH);
    ui_move(c, 640, SH);
    ui_line(c, 628, 330);
    ui_cubic(c, 680, 300, 720, 296, SW, 292);
    ui_line(c, SW, SH);
    ui_fill(c, pal(UI_RGB(12, 10, 18), UI_RGB(40, 44, 34), UI_RGB(50, 32, 30), 0.6f));
    ghosts(c, t, night);
    party(c, t, pal(UI_RGB(8, 7, 12), UI_RGB(24, 20, 22), UI_RGB(30, 18, 18), 0.4f), night);

    c->scale = old_scale;
    c->ox = old_ox;
    c->oy = old_oy;
    ui_unclip(c);
}
