/* The order see-through things are drawn in (blend_order.c): the farthest
 * first, those at one distance as the walk of the scene listed them, and
 * the same whatever else is in the list. Of two flat pieces at one distance
 * the one wholly behind the other goes first. */
#include <stdio.h>
#include <string.h>

#include "../blend_order.c"

static int failures, told;

void gdl_draw_through(void) { told++; }

#define SEEN(x) ((x) ? (void)0 : (void)(failures++, fprintf(stderr, "%s:%d: not so: %s\n", __FILE__, __LINE__, #x)))

static ViewObject list[MOST + 1];
static int n;

/* clipmask: which thing it is; the matrix is told apart by it too. */
static void add(float distsq, int what)
{
    memset(&list[n], 0, sizeof(list[n]));
    list[n].distsq = distsq;
    list[n].clipmask = what;
    list[n++].mat[3][0] = (float)what;
}

static PBGLOBAL global;
PBGLOBAL *pbg = &global;
static MBV_MODEL models;
static MBV_WINDOW view;
static window camera;
window *lbl_00B891C4 = &camera;

static struct mbnode node[40];
static ROMOBJECT model[40];
static unsigned geom[40][256];
unsigned int lbl_0012F964[3] = {1, 0x900, 0x901};

/* The camera at a place, looking along (-s, 0, -c). */
static void look(float x, float y, float z, float s, float c)
{
    float eye[3] = {x, y, z};
    float axis[4][3] = {{c, 0, -s}, {0, -1, 0}, {0, 0, 0}, {-s, 0, -c}};
    int i, k;

    global.model_p = (void *)&models;
    global.cwin_p = (void *)&view;
    for (i = 0; i < 3; i++)
        camera.worldcammat[3][i] = eye[i];
    for (k = 0; k < 4; k++) {
        for (i = 0; i < 3; i++)
            view.world_screen[i][k] = axis[k][i];
        view.world_screen[3][k] = -dot(eye, axis[k]);
    }
}

/* Strips of n corners each as the game's models store them, whole numbers;
 * side: 0 seen from both, a strip for each; 1 from where the first three go
 * clockwise, 2 from the other. cuts: corners a strip ends at. */
static int strips, ends;

static void strip(int what, int n_, const float (*at)[3], int side, unsigned cuts)
{
    unsigned *g = geom[what], *w;
    int i, k, off = strips++ ? ends : 2;
    float far_ = model[what].BndRad / 1.75f, one = 1.0f;

    if (off == 2)
        far_ = 0.0f, memset(g, 0, sizeof(geom[what]));
    w = &g[off];
    w[0] = 1, w[1] = (unsigned)n_;
    if (side == 2)
        memcpy(&w[3], &one, 4);
    w[5] = 0x68000000u;
    for (i = 0; i < n_; i++)
        for (k = 0; k < 3; k++) {
            ((int *)w)[6 + i * 3 + k] = (int)floor(at[i][k] * 128 + 0.5f);
            if (fabs(at[i][k]) > far_)
                far_ = (float)fabs(at[i][k]);
        }
    off += 5 + n_ * 3 + 4; /* corners */
    for (i = 0; i < n_; i++)
        ((unsigned short *)&g[off + 1])[i] = cuts >> i & 1 ? 0x8000 : 0;
    off += ((n_ * 16 + 0x1f) >> 5) + 1; /* normals */
    off += n_ + 1 + 1;                 /* texture */
    ends = off;
    g[0] = (unsigned)(off - 1) / 4; /* in fours, and the rest is 0 */
    model[what].SubObjCnt = 1;
    model[what].DataPtr = g;
    model[what].BndRad = far_ * 1.75f;
}

static void shape(int what, int n_, const float (*at)[3])
{
    strips = 0;
    strip(what, n_, at, 1, 0);
    strip(what, n_, at, 2, 0);
}

static void put(int what)
{
    int k;

    add(37.5f, what);
    list[n - 1].mat[3][0] = 0.0f;
    for (k = 0; k < 4; k++)
        list[n - 1].mat[k][k] = 1.0f;
    list[n - 1].node = &node[what];
    node[what].type = 2;
    node[what].data.p = &model[what];
}

/* Two rails of a bridge as one model has them: one's side to the front and
 * the other's to the back (in: 0), or the other two sides (1). */
static void rails(int what, int in)
{
    static const float near_[4][3] = {{-2, -1, 1}, {-2, 1, 1}, {2, -1, 1}, {2, 1, 1}};
    static const float far_[4][3] = {{-2, -1, -1}, {-2, 1, -1}, {2, -1, -1}, {2, 1, -1}};

    strips = 0;
    strip(what, 4, near_, in ? 2 : 1, 0);
    strip(what, 4, far_, in ? 1 : 2, 0);
    put(what);
}

/* An upright board facing the camera. */
static void board(int what, float x, float z, float half)
{
    float at[4][3] = {{x - half, -1, z}, {x - half, 1, z}, {x + half, -1, z}, {x + half, 1, z}};

    shape(what, 4, at);
    put(what);
}

/* The things of the list as one number, after it is put in order. */
static long order(void)
{
    long all = 0;
    int i;

    gdl_blend_order(list, n);
    for (i = 0; i < n; i++)
        all = all * 10 + list[i].clipmask;
    return all;
}

static void behind(void)
{
    static const float gate[4][3] = {{-1, -1, -1}, {-1, 1, -1}, {1, -1, 1}, {1, 1, 1}};
    static const float bent[4][3] = {{-1, -1, -2}, {-1, 1, -2}, {1, -1, -2}, {1, 1, -3}};
    /* each bar lies over the next at one end and under the last at the other */
    static const float ring[3][4][3] = {
        {{-2, 0.297f, -0.4f}, {-2, 0.703f, -0.6f}, {2, 0.297f, 0.6f}, {2, 0.703f, 0.4f}},
        {{0.742f, -1.883f, -0.4f}, {0.391f, -2.086f, -0.6f}, {-1.258f, 1.586f, 0.6f}, {-1.61f, 1.383f, 0.4f}},
        {{1.258f, 1.586f, -0.4f}, {1.61f, 1.383f, -0.6f}, {-0.742f, -1.883f, 0.6f}, {-0.391f, -2.086f, 0.4f}},
    };
    static const float flat_[4][3] = {{-1, -1, 0}, {-1, 1, 0}, {1, -1, 0}, {1, 1, 0}};
    static const float step[6][3] = {{-1, -1, 0}, {-1, 1, 0}, {1, -1, 0}, {1, 1, 0}, {1, -1, -2}, {1, 1, -2}};
    static const float wide[4][3] = {{-5, -1, 0}, {-5, 1, 0}, {5, -1, 0}, {5, 1, 0}};
    static const float long_[6][3] = {{-1, -1, 0}, {-1, 1, 0}, {0, -1, 0}, {0, 1, 0}, {1, -1, 0}, {1, 1, 0}};
    float at[2] = {0, 1};
    int i, k, turns;
    long was;

    look(0, 0, 10, 0, 1);
    n = 0, board(1, 0, 0, 1), board(2, 0.5f, -1, 1); /* the front one first */
    SEEN(order() == 21);
    n = 0, board(1, 0, -1, 1), board(2, 0.5f, 0, 1); /* right as it was */
    SEEN(order() == 12);
    n = 0, board(1, 0, 0, 1), board(2, 0.5f, -1, 1); /* not at one distance */
    list[1].distsq = 37.4f;
    SEEN(order() == 12);
    n = 0, board(1, 0, 0, 1), board(2, 0.5f, 0, 1); /* one plane */
    SEEN(order() == 12);
    n = 0, board(1, 0, 0, 1), board(2, 0.5f, 0, 1);
    list[1].mat[3][2] = -0.003f; /* nearly */
    SEEN(order() == 12);
    n = 0, board(1, 0, 0, 1), board(2, 0.5f, 0, 1);
    list[1].mat[3][2] = -1 / 64.0f; /* the splash's */
    SEEN(order() == 21);
    n = 0, board(1, -2, 0, 1), board(2, 2, -1, 1); /* apart on the screen */
    SEEN(order() == 12);
    n = 0, board(1, 0, 0, 1), shape(2, 4, gate), put(2); /* they cross */
    SEEN(order() == 12);
    n = 0, board(1, 0, 0, 1), shape(2, 4, bent), put(2); /* not flat */
    SEEN(order() == 12);
    n = 0, shape(1, 4, bent), put(1), board(2, 0, -5, 1);
    SEEN(order() == 12);

    /* The front one leans, its plane through the other, all of it before it. */
    n = 0, shape(1, 4, gate), put(1), board(2, 0, -1.5f, 3);
    SEEN(order() == 21);
    n = 0, board(1, 0, -1.5f, 3), shape(2, 4, gate), put(2);
    SEEN(order() == 12);
    /* Seen along both, and a little less so. */
    look(10, 0, 0.1f, 1, 0);
    n = 0, board(1, 0, 0, 5), board(2, 0, -0.05f, 5);
    SEEN(order() == 12);
    look(10, 0, 1, 1, 0);
    n = 0, board(1, 0, 0, 5), board(2, 0, -0.05f, 5);
    SEEN(order() == 21);
    for (i = 0; i < 2; i++) /* with one side only too */
        for (k = 0; k < 2; k++) {
            look(10, 0, i ? 1 : 0.1f, 1, 0);
            n = 0, strips = 0, strip(1, 4, wide, 1, 0), put(1);
            strips = 0, strip(2, 4, wide, 1, 0), put(2);
            list[k].mat[3][2] = -0.05f;
            SEEN(order() == (i && k ? 21 : 12));
        }
    look(0, 0, 10, 0, 1);

    /* Three, the nearest first: turned right round, whatever they start as. */
    n = 0, board(1, 0, 0, 1), board(2, 0, -1, 1), board(3, 0, -2, 1);
    SEEN(order() == 321);
    n = 0, board(1, 0, -1, 1), board(2, 0, 0, 1), board(3, 0, -2, 1);
    SEEN(order() == 312);
    /* Only the pair that needs it: a fourth, elsewhere, does not stop it. */
    n = 0, board(1, 0, 0, 1), shape(4, 4, bent), put(4), board(2, 0, -1, 1);
    list[1].mat[3][0] = 9.0f;
    SEEN(order() == 421 || order() == 214);
    /* One that has no side stands between them, over both: as it was. */
    n = 0, board(1, 0, 0, 1), shape(4, 4, bent), put(4), board(2, 0, -1, 1);
    SEEN(order() == 142);

    /* Two rails, as two models that each hold a side of both: what is seen
     * of the first is the near one, from either end. */
    n = 0, rails(1, 0), rails(2, 1);
    SEEN(order() == 21);
    n = 0, rails(2, 1), rails(1, 0);
    SEEN(order() == 21);
    look(0, 0, -10, 0, -1);
    n = 0, rails(1, 0), rails(2, 1);
    SEEN(order() == 21);
    n = 0, rails(2, 1), rails(1, 0);
    SEEN(order() == 21);
    look(0.5f, 0, 0, 0, 1); /* between the two: one is all behind the camera */
    n = 0, rails(1, 0), rails(2, 1);
    SEEN(order() == 12);
    look(10, 0, 1.05f, 1, 0); /* along one of them */
    n = 0, rails(1, 0), rails(2, 1);
    SEEN(order() == 12);
    look(0, 0, 10, 0, 1);

    /* A mirrored one shows its other side: of the first nothing, then. */
    n = 0, strips = 0, strip(1, 4, flat_, 1, 0), put(1), board(2, 0, -1, 1);
    SEEN(order() == 21);
    n = 0, strips = 0, strip(1, 4, flat_, 2, 0), put(1), board(2, 0, -1, 1);
    SEEN(order() == 12);
    n = 0, strips = 0, strip(1, 4, flat_, 2, 0), put(1), board(2, 0, -1, 1);
    list[0].mat[0][0] = -1.0f;
    SEEN(order() == 21);

    /* A strip that turns a corner is two sheets; seen from the front it is
     * the front one. One cut in the middle goes on with the side it had. */
    n = 0, strips = 0, strip(1, 6, step, 1, 0), put(1), board(2, 0, -5, 1);
    SEEN(flat_model(&model[1]) && flat_model(&model[1])->n == 2);
    n = 0, strips = 0, strip(1, 6, long_, 1, 0), put(1), board(2, 0, -1, 1);
    SEEN(flat_model(&model[1])->n == 1 && flat_model(&model[1])->sheet[0].n == 6);
    SEEN(order() == 21);
    n = 0, strips = 0, strip(1, 6, long_, 1, 1 << 3), put(1), board(2, 0, -1, 1);
    SEEN(flat_model(&model[1])->n == 1);
    SEEN(order() == 21);
    n = 0, strips = 0, strip(1, 6, long_, 1, 1 << 4), put(1), board(2, 0, -1, 1);
    SEEN(flat_model(&model[1])->n == 1);
    SEEN(order() == 21);
    n = 0, strips = 0, strip(1, 6, step, 1, 3 << 4), put(1); /* cut off before the corner */
    SEEN(flat_model(&model[1])->n == 1 && flat_model(&model[1])->sheet[0].n == 4);

    /* In a ring each is behind the next: as it was, from each start and both
     * ways round. */
    for (i = 0; i < 6; i++) {
        int way = i < 3 ? 1 : 2;

        n = 0;
        for (was = k = 0; k < 3; k++) {
            int what = 1 + (i + k * way) % 3;

            shape(what, 4, ring[what - 1]), put(what);
            was = was * 10 + what;
        }
        {
            static Piece p[3];
            int over = 0;

            for (k = 0; k < 3; k++)
                place_piece(&p[k], &list[k]);
            for (k = 0; k < 3; k++)
                over += is_behind(&p[k], &p[(k + 1) % 3]) ? 1 : is_behind(&p[(k + 1) % 3], &p[k]) ? -1 : 0;
            SEEN(over == 3 || over == -3);
        }
        SEEN(order() == was);
        board(4, 20, 0, 1); /* and with one more beside it */
        n = 0;
        for (k = 0; k < 3; k++)
            put(1 + (i + k * way) % 3);
        put(4);
        SEEN(order() == was * 10 + 4);
    }

    /* The camera between two walls, and behind both: the far one is the
     * other one then. */
    n = 0, board(1, 0, 0, 1), board(2, 0, -4, 1);
    look(0, 0, -2, 0, 1);
    SEEN(order() == 12);
    n = 0, board(1, 0, 0, 1), board(2, 0, -4, 1);
    look(0, 0, -12, 0, -1);
    SEEN(order() == 12);
    n = 0, board(1, 0, -4, 1), board(2, 0, 0, 1);
    SEEN(order() == 21);

    /* Slowly round two boards, past their edges, twice: the order turns
     * once at each edge and never back and forth. */
    for (turns = 0, was = 0, i = 0; i < 20000; i++) {
        float s = at[0] + at[1] * 0.000628f, c = at[1] - at[0] * 0.000628f, len = (float)sqrt(s * s + c * c);
        long now;

        at[0] = s / len, at[1] = c / len;
        look(10 * at[0], 0, 10 * at[1], at[0], at[1]);
        n = 0, board(1, 0, 0.25f, 1), board(2, 0, -0.25f, 1);
        now = order();
        turns += was && now != was;
        was = now;
    }
    SEEN(turns == 4);

    /* Another model read in where one was; one still being read; a spark. */
    look(0, 0, 10, 0, 1);
    n = 0, board(1, 0, 0, 1), board(2, 0, -1, 1);
    SEEN(order() == 21);
    n = 0, board(1, 0, -1, 1), board(2, 0, 0, 1);
    SEEN(order() == 12);
    n = 0, board(1, 0, 0, 1), board(2, 0, -1, 1);
    models.info[0].unready = 2;
    SEEN(order() == 12);
    models.info[0].unready = 0;
    n = 0, board(1, 0, 0, 1), board(2, 0, -1, 1), node[2].type = 14;
    SEEN(order() == 12);

    /* As many as are looked at, and one more. */
    for (k = GROUP; k <= GROUP + 1; k++) {
        n = 0;
        for (i = 0; i < k; i++)
            board(i, 0, (float)-i, 1);
        gdl_blend_order(list, n);
        for (i = 0; i < k; i++)
            SEEN(list[i].clipmask == (k == GROUP ? k - 1 - i : i));
    }
}

static int place(int what)
{
    int i;

    for (i = 0; i < n; i++)
        if (list[i].clipmask == what)
            return list[i].mat[3][0] == (float)what ? i : -1;
    return -1;
}

static unsigned roll(void)
{
    static unsigned s = 1;

    return (s = s * 1103515245u + 12345u) >> 16;
}

int main(void)
{
    int run, i;

    n = 0;
    add(1.0f, 1), add(9.0f, 2), add(-20000.0f, 3), add(4.0f, 4);
    gdl_blend_order(list, n);
    SEEN(told == 1);
    SEEN(place(2) == 0 && place(4) == 1 && place(1) == 2 && place(3) == 3);

    /* A gate of three pieces at one distance among sparks that come, go and
     * move: its pieces keep their order. */
    for (run = 0; run < 2000; run++) {
        int around = (int)(roll() % 90), before = (int)(roll() % 40);

        n = 0;
        for (i = 0; i < before; i++)
            add((float)(roll() % 50), 100 + i);
        add(37.5f, 1), add(37.5f, 2), add(37.5f, 3);
        for (i = 0; i < around; i++)
            add((float)(roll() % 50), 200 + i);
        gdl_blend_order(list, n);
        SEEN(place(2) == place(1) + 1 && place(3) == place(2) + 1);
        for (i = 1; i < n; i++) {
            SEEN(list[i - 1].distsq >= list[i].distsq);
            SEEN(list[i - 1].distsq != list[i].distsq || list[i - 1].clipmask < list[i].clipmask);
        }
    }

    /* The longest list, all at one distance: as it was. */
    n = 0;
    for (i = 0; i < MOST; i++)
        add(2.0f, i);
    gdl_blend_order(list, n);
    for (i = 0; i < MOST; i++)
        SEEN(list[i].clipmask == i);
    told = 0;
    gdl_blend_order(list, 0); /* told of all the same: the solid things are done */
    SEEN(told == 1);
    gdl_blend_order(list, 1);
    SEEN(list[0].clipmask == 0);

    behind();

    if (failures)
        return 1;
    printf("blend_order: ok\n");
    return 0;
}
