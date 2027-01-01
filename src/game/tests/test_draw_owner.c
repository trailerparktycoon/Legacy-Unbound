/* Whose the draws are (draw_owner.c), as the 60 fps pictures need it: a
 * node used again is another object, one the game goes back to is the same
 * again, a state that comes whole is all new, a flame born where one went
 * out isn't that one, and a menu's words stay on
 * their lines. */
#include <stdio.h>
#include <string.h>

#include "../draw_owner.c"

float CameraMatrix[4][4];
static struct PBGLOBAL globals;
PBGLOBAL *pbg = &globals;
struct WORLDINFO WorldInfo;
struct mbnode *WorldRoot;
static const struct mbnode *held;
int gdl_wide_held(const struct mbnode *node) { return node == held; }

static unsigned frame = 1;
static unsigned long long id_now;
static int failures;

unsigned gdl_draw_owners(void) { return frame; }
void gdl_draw_flat(unsigned long long id) { id_now = id; }
void gdl_draw_particle(unsigned long long id, unsigned long long parent, const float cam[3][4])
{
    (void)parent, (void)cam;
    id_now = id;
}
void gdl_draw_joint(unsigned long long id, unsigned long long parent, const float on[3][4])
{
    (void)id, (void)parent, (void)on;
}
void gdl_draw_owner(unsigned long long id, unsigned long long parent, unsigned long long model,
                    const float world[3][4], const float cam[3][4])
{
    (void)parent, (void)model, (void)world, (void)cam;
    id_now = id;
}

static unsigned long long left_id, left_model;
static int nleft;
void gdl_draw_left(unsigned long long id, unsigned long long model, const float world[3][4])
{
    left_id = id, left_model = model;
    nleft += world[0][3] == 3.0f && world[2][3] == 5.0f;
}

#define SEEN(x) ((x) ? (void)0 : (void)(failures++, fprintf(stderr, "%s:%d: not so: %s\n", __FILE__, __LINE__, #x)))

static unsigned long long whose(const struct mbnode *n)
{
    static float at[4][4];

    gdl_owner_draw(at, n, n);
    return id_now;
}

static unsigned long long word(char *s, int x, int y, int letter)
{
    static struct FontMessage m[64];
    static int k;
    struct FontMessage *p = &m[k++ % 64];

    memset(p, 0, sizeof(*p));
    p->String = s;
    p->X = x;
    p->Y = y;
    gdl_owner_letter(p, letter);
    return id_now;
}

static void nodes(void)
{
    static struct mbnode a, b;
    unsigned long long a1, a2, b1;
    int i;

    a.id = 5, b.id = 6;
    gdl_owner_new_node(&a);
    gdl_owner_new_node(&b);
    a1 = whose(&a), b1 = whose(&b);
    SEEN(a1 && b1 && a1 != b1 && whose(&a) == a1);

    gdl_owner_keep(3);
    gdl_owner_new_node(&a); /* it dies, and another gets its node */
    a2 = whose(&a);
    SEEN(a2 != a1 && whose(&b) == b1);

    gdl_owner_back(3); /* it never died */
    SEEN(whose(&a) == a1 && whose(&b) == b1);
    gdl_owner_new_node(&a); /* and does again: not the one there was */
    SEEN(whose(&a) != a1 && whose(&a) != a2);
    gdl_owner_back(3);
    SEEN(whose(&a) == a1);

    for (i = 0; i <= NOTES; i++) /* a level's setup: more than is noted */
        gdl_owner_new_node(&b);
    a2 = whose(&a);
    gdl_owner_back(3);
    SEEN(whose(&a) != a2 && whose(&b) != b1);

    a1 = whose(&a);
    gdl_owner_keep(4);
    gdl_owner_forget(); /* the host's game put in */
    SEEN(whose(&a) != a1);
    a1 = whose(&a);
    gdl_owner_back(4);
    SEEN(whose(&a) != a1);
}

/* Told of when the view leaves something behind: what the frame before drew
 * and this one doesn't, once, and no more than a few dozen. */
static void left(void)
{
    static struct mbnode root, wall, other, enemy, many[LEFT_MOST + 9];
    static struct worldobj pieces[LEFT_MOST + 20];
    static float at[4][4] = {{1}, {0, 1}, {0, 0, 1}, {3, 4, 5, 1}};
    unsigned long long id;
    int i;

    wall.id = 40, wall.data.p = (void *)&at;
    WorldRoot = &root;
    WorldInfo.wobjs = pieces;
    WorldInfo.nwobjs = LEFT_MOST + 20;
    pieces[3].nodeptr = &wall;
    wall.parent = &root;
    gdl_owner_new_node(&wall);
    frame += 5;
    gdl_owner_left(at, &wall); /* never drawn */
    SEEN(nleft == 0);
    id = whose(&wall);
    frame++;
    gdl_owner_left(at, &wall);
    SEEN(nleft == 1 && left_id == id && left_model == (uintptr_t)&at);
    frame++;
    gdl_owner_left(at, &wall); /* long out of view */
    SEEN(nleft == 1);
    whose(&wall);
    frame++;
    held = &wall; /* hidden on purpose, not out of view */
    gdl_owner_left(at, &wall);
    SEEN(nleft == 1);
    held = NULL;
    enemy.id = 41, enemy.data.p = (void *)&at; /* anywhere, then riding on a piece of the level */
    for (i = 0; i < 2; i++) {
        enemy.parent = i ? &wall : NULL;
        whose(&enemy);
        frame++;
        gdl_owner_left(at, &enemy);
        SEEN(nleft == 1);
    }
    pieces[3].nodeptr = &other; /* the list has moved on, and so has the piece's place in it */
    whose(&wall);
    frame++;
    gdl_owner_left(at, &wall);
    SEEN(nleft == 1);
    pieces[7].nodeptr = &wall;
    gdl_owner_left(at, &wall);
    SEEN(nleft == 2);
    whose(&wall);
    frame++;
    gdl_owner_new_node(&wall); /* another has its node: not what was drawn */
    gdl_owner_left(at, &wall);
    SEEN(left_id != id);
    nleft = 0;
    for (i = 0; i < LEFT_MOST + 9; i++) {
        many[i].id = 100 + i;
        many[i].parent = &root;
        pieces[10 + i].nodeptr = &many[i];
        whose(&many[i]);
    }
    frame++;
    for (i = 0; i < LEFT_MOST + 9; i++)
        gdl_owner_left(at, &many[i]);
    SEEN(nleft == LEFT_MOST);
    frame = frame + 10;
}

static unsigned long long spark(const struct mbnode *n, unsigned slot, unsigned what, unsigned born)
{
    gdl_owner_particle(n, slot, what, born);
    return id_now;
}

/* A particle's slot is used again at once, its emitter's node too: whatever
 * is another particle has another number, and one that lives keeps its. */
static void sparks(void)
{
    static struct mbnode torch, other;
    unsigned long long s;

    torch.id = 8, other.id = 9;
    gdl_owner_new_node(&torch);
    gdl_owner_new_node(&other);
    s = spark(&torch, 3, 77, 1000);
    SEEN(s && spark(&torch, 3, 77, 1000) == s);
    SEEN(spark(&torch, 3, 77, 1002) != s); /* it died, and the same slot gives off the same again */
    SEEN(spark(&torch, 3, 78, 1000) != s); /* a go-back, and the game drew another way for it */
    SEEN(spark(&torch, 4, 77, 1000) != s);
    SEEN(spark(&other, 3, 77, 1000) != s);
    SEEN(whose(&torch) != s);
    gdl_owner_keep(5);
    gdl_owner_new_node(&torch); /* the torch goes, and another gets its node */
    SEEN(spark(&torch, 3, 77, 1000) != s);
    gdl_owner_back(5);
    SEEN(spark(&torch, 3, 77, 1000) == s);
    gdl_owner_forget(); /* a level loaded, the host's game put in */
    SEEN(spark(&torch, 3, 77, 1000) != s);
}

static void words(void)
{
    unsigned long long one, two, title, o;
    int i;

    one = word("Off", 100, 100, 0);
    o = word("Off", 100, 100, 1);
    two = word("Off", 100, 120, 0);
    title = word("Options", 50, 20, 0);
    SEEN(one != two && one != o && title != one);
    frame++; /* still, told in another order */
    SEEN(word("Off", 100, 120, 0) == two);
    SEEN(word("Off", 100, 100, 0) == one);
    SEEN(word("Options", 50, 24, 0) == title);
    frame++; /* the first went to be lit: the second isn't it */
    SEEN(word("Off", 100, 120, 0) == two);
    SEEN(word("Options", 50, 28, 0) == title);
    frame++; /* back, and a page's title far from where it was */
    SEEN(word("Off", 100, 100, 0) != one);
    SEEN(word("Off", 100, 120, 0) == two);
    SEEN(word("Options", 50, 200, 0) != title);

    for (i = 0; i < 6; i++) { /* sliding in, 30 a frame: one step to know its speed */
        frame++;
        o = word("Tower", 300 - 30 * i, 60, 0);
        if (i == 2)
            title = o;
        SEEN(i < 3 || o == title);
    }
}

/* A picture's record: which picture it is, and where and how large. */
static unsigned long long picture(struct blitinst *b, unsigned tex, int part, int x, int w)
{
    b->tex_idx = tex;
    b->s_left = (unsigned short)part, b->s_right = (unsigned short)(part + 64);
    b->x = (short)x, b->width = (unsigned short)w, b->height = 100;
    gdl_owner_blit(b, 0);
    return id_now;
}

static void pictures(void)
{
    static struct PBGLOBAL_BLIT blits;
    static struct blitinst a;
    unsigned long long id;

    blits.scale_x = blits.scale_y = 1.0f;
    globals.blit_p = &blits;

    frame += 2;
    id = picture(&a, 1, 0, 10, 200);
    frame++;
    SEEN(picture(&a, 1, 0, 14, 200) == id); /* moved */
    frame++;
    SEEN(picture(&a, 1, 0, 14, 210) == id); /* zooming in */
    frame++;
    SEEN(picture(&a, 1, 0, 14, 320) != id); /* a panel's back, now a screen's */
    frame++;
    id = picture(&a, 1, 0, 14, 320);
    frame++;
    SEEN(picture(&a, 2, 0, 14, 320) != id); /* the record used again: the loading picture */
    frame++;
    id = picture(&a, 2, 0, 14, 320);
    frame++;
    SEEN(picture(&a, 2, 64, 14, 320) != id); /* another part of the sheet */
}

int main(void)
{
    nodes();
    left();
    sparks();
    words();
    pictures();
    if (failures) {
        fprintf(stderr, "draw_owner: %d check(s) failed\n", failures);
        return 1;
    }
    printf("draw_owner: ok\n");
    return 0;
}
