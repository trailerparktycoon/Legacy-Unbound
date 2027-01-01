/* A character record from another console, checked field by field
 * (include/gdl_charrec.h, docs/netplay.md).
 *
 * The limits are the game's own: where the game clamps a value (gold at
 * 99,999, health at 9,999, potions and keys at 9, base stats at 999, a
 * world's crystals at 250 at most) the record is held to the same or a
 * little above, never below. One it never clamps gets a bound no play
 * reaches. Every value the game uses to index an array (the class, the
 * colour, the control scheme, the powerup count, an attack's element) is
 * held to that array. Floats that are NaN, infinite or denormal become 0.
 * Flags (shards, runes, legend items, the level progress bytes, the help
 * flags) are left as they are: the game only tests their bits.
 *
 * Everything is integer work on the bytes, little-endian, and float
 * compares, so a PC and a Switch clamp the same input to the same bytes. */
#include "gdl_charrec.h"

#include <string.h>

/* P_SAVE's layout (decomp include/shared/player.h). */
#define O_NAME 0x0
#define O_LAST_ALTTYPE 0x8
#define O_LAST_COLOR 0xA
#define O_SAVED 0xB
#define O_CLASS_UNLOCK 0xC
#define O_LEVELTOT 0xE
#define O_ATTS 0x10       /* [16] of 0x18 */
#define ATTS_SIZE 0x18
#define O_STATS 0x190     /* [16] of 0x1C */
#define STATS_SIZE 0x1C
#define O_STUFF 0x350     /* [16] of 0x254 */
#define STUFF_SIZE 0x254
#define O_WAVES 0x2890    /* [16][14] */
#define O_CONTROL_SCHEME 0x2970
#define O_CONTROL_RUMBLE 0x2971
#define O_CONTROL_AUTOATTACK 0x2972
#define O_CONTROL_AUTOAIM 0x2973
#define O_HELP_DISP 0x2974 /* [256] */

/* Within a P_SAVE_STUFF. */
#define S_POTIONS 0x0
#define S_KEYS 0x2
#define S_NPOWERUPS 0xA
#define S_GARG 0x18     /* short[3] */
#define S_CRYSTALS 0x1E /* short[8], and the game's ninth in the two bytes after */
#define S_GOLD 0x30
#define S_POWERUPS 0x34 /* [32] of 0x10: timeleft, type, attributeadd, specialflags */
#define S_POWERUP_STATES 0x234

#define CLASSES 16
#define MAX_POWERUPS 32
/* Experience and the kill counts, which the game never clamps. The tally
 * after a level can step past them by a tenth (gamemain.3.c), and that has
 * to fit an int. */
#define MAX_COUNT 999999999
#define CRYSTAL_COUNTS 9
#define MAX_WORLD_CRYSTALS 250 /* the most a world asks for (tower.c's MAX_CRYSTALS) */
#define NEVER_SAVED 0xFF       /* saved is -1 in a new character, and in its first save */
#define POWERUP_ATTACK 5       /* the powerup type with an element in its flags' low four bits */
#define ELEMENTS 5             /* none and four kinds: the game's tables hold five */

typedef char layout_check[O_STUFF + 16 * STUFF_SIZE == O_WAVES && O_HELP_DISP + 256 == GDL_CHAR_SIZE &&
                                  S_CRYSTALS + 2 * CRYSTAL_COUNTS == S_GOLD && S_POWERUP_STATES + 32 == STUFF_SIZE
                              ? 1
                              : -1];

static uint32_t get32(const unsigned char *p)
{
    return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}

static void put32(unsigned char *p, uint32_t v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
}

static unsigned clamp_s32(unsigned char *p, int32_t lo, int32_t hi)
{
    int32_t v = (int32_t)get32(p);
    if (v >= lo && v <= hi)
        return 0;
    put32(p, (uint32_t)(v < lo ? lo : hi));
    return 1;
}

static unsigned clamp_s16(unsigned char *p, int lo, int hi)
{
    int v = (int16_t)(uint16_t)(p[0] | p[1] << 8);
    if (v >= lo && v <= hi)
        return 0;
    v = v < lo ? lo : hi;
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)((unsigned)v >> 8);
    return 1;
}

static unsigned clamp_u16(unsigned char *p, unsigned hi)
{
    unsigned v = p[0] | p[1] << 8;
    if (v <= hi)
        return 0;
    p[0] = (unsigned char)hi;
    p[1] = (unsigned char)(hi >> 8);
    return 1;
}

static unsigned clamp_u8(unsigned char *p, unsigned hi)
{
    if (*p <= hi)
        return 0;
    *p = (unsigned char)hi;
    return 1;
}

/* A float: NaN, infinities, denormals and -0 become +0, then lo..hi. */
static unsigned clamp_f(unsigned char *p, float lo, float hi)
{
    uint32_t b = get32(p), e = b >> 23 & 0xFF;
    float f;
    unsigned changed = 0;

    if (e == 0xFF || (e == 0 && b != 0)) {
        b = 0;
        changed = 1;
    }
    memcpy(&f, &b, 4);
    if (f < lo || f > hi) {
        f = f < lo ? lo : hi;
        memcpy(&b, &f, 4);
        changed = 1;
    }
    if (changed)
        put32(p, b);
    return changed;
}

int gdl_char_level(int32_t exp)
{
    /* code\game\player.c ExpToLevel: the experience a level needs. */
    for (int lv = 99; lv > 0; lv--) {
        int32_t need = lv <= 60 ? (lv * 30 + 1000) * (lv - 1) : lv * 0x11F8 - 0x1B0D0;
        if (exp >= need)
            return lv;
    }
    return 1;
}

unsigned gdl_char_clamp(unsigned char s[GDL_CHAR_SIZE])
{
    unsigned n = 0;
    int i, j, alt;

    /* The name: printable ASCII or 0 in all eight bytes (the font draws
     * these; a byte from 0x80 up is a negative char to the game). Bytes
     * after the first 0 stay, as name entry leaves them. The game's names
     * have seven letters at most: without a 0 it would read on into the
     * class and the colour. */
    for (i = 0; i < 8; i++) {
        unsigned char c = s[O_NAME + i];
        if (c && (c < 0x20 || c > 0x7E)) {
            s[O_NAME + i] = '_';
            n++;
        }
    }
    if (!memchr(s + O_NAME, 0, 8)) {
        s[O_NAME + 7] = 0;
        n++;
    }

    /* The class indexes atts, stats, stuff and waves (16 each); the
     * second eight classes need their unlock bit, as character select
     * asks. */
    n += clamp_s16(s + O_LAST_ALTTYPE, 0, CLASSES - 1);
    alt = s[O_LAST_ALTTYPE];
    if (alt >= 8 && !((s[O_CLASS_UNLOCK] | s[O_CLASS_UNLOCK + 1] << 8) & 1u << (alt - 8))) {
        s[O_LAST_ALTTYPE] = (unsigned char)(alt - 8);
        n++;
    }
    /* The colour indexes four-entry palettes, light colours and names. */
    if (s[O_LAST_COLOR] > 3) {
        s[O_LAST_COLOR] = 0;
        n++;
    }
    if (s[O_SAVED] != NEVER_SAVED)
        n += clamp_u8(s + O_SAVED, 1);
    n += clamp_u16(s + O_LEVELTOT, CLASSES * 99);

    for (i = 0; i < CLASSES; i++) {
        unsigned char *a = s + O_ATTS + i * ATTS_SIZE;
        unsigned char *st = s + O_STATS + i * STATS_SIZE;
        unsigned char *u = s + O_STUFF + i * STUFF_SIZE;

        n += clamp_s32(a + 0x0, 0, MAX_COUNT);     /* exp */
        n += clamp_f(a + 0x4, 0.0f, 9999.0f);      /* health, as the HUD clamps it */
        for (j = 0; j < 4; j++)                    /* fight, armor, magic, speed added */
            n += clamp_f(a + 0x8 + 4 * j, -999.0f, 999.0f);

        for (j = 0; j < 6; j++)                    /* kills, generators, gold found */
            n += clamp_s32(st + 4 * j, 0, MAX_COUNT);
        n += clamp_f(st + 0x18, 0.0f, 1.0e9f);     /* total play time */

        n += clamp_s16(u + S_POTIONS, 0, 9);
        n += clamp_s16(u + S_KEYS, 0, 9);
        n += clamp_s16(u + S_NPOWERUPS, 0, MAX_POWERUPS);
        for (j = 0; j < 3; j++)                    /* -1 once handed in */
            n += clamp_s16(u + S_GARG + 2 * j, -1, 99);
        for (j = 0; j < CRYSTAL_COUNTS; j++)       /* -1 here too */
            n += clamp_s16(u + S_CRYSTALS + 2 * j, -1, MAX_WORLD_CRYSTALS);
        n += clamp_s32(u + S_GOLD, 0, 99999);
        for (j = 0; j < MAX_POWERUPS; j++) {
            unsigned char *pu = u + S_POWERUPS + 16 * j;
            n += clamp_f(pu + 0x0, -1.0e6f, 1.0e6f);  /* time left; below 0 lasts */
            n += clamp_s32(pu + 0x4, 0, 31);          /* type */
            n += clamp_f(pu + 0x8, -1.0e6f, 1.0e6f);  /* amount: each one picked up adds to it */
            /* An attack in use gives the player its element, which indexes
             * the weapon's, the walls' and the enemies' effects. */
            if (get32(pu + 0x4) == POWERUP_ATTACK && (pu[0xC] & 0xF) >= ELEMENTS) {
                pu[0xC] &= 0xF0;
                n++;
            }
            n += clamp_u8(u + S_POWERUP_STATES + j, 3);
        }
    }

    /* The scheme indexes the four button layouts; vibration is Off, Low,
     * Medium (a new character's) or High; the rest are switches. */
    n += clamp_u8(s + O_CONTROL_SCHEME, 3);
    n += clamp_u8(s + O_CONTROL_RUMBLE, 3);
    n += clamp_u8(s + O_CONTROL_AUTOATTACK, 1);
    n += clamp_u8(s + O_CONTROL_AUTOAIM, 1);
    return n;
}

void gdl_char_cut_098(unsigned char s[GDL_CHAR_SIZE])
{
    int i, j;

    gdl_char_clamp(s);
    clamp_u8(s + O_SAVED, 1);
    for (i = 0; i < CLASSES; i++) {
        unsigned char *u = s + O_STUFF + i * STUFF_SIZE;

        clamp_s32(s + O_ATTS + i * ATTS_SIZE, 0, 99999999);
        for (j = 0; j < 6; j++)
            clamp_s32(s + O_STATS + i * STATS_SIZE + 4 * j, 0, 99999999);
        for (j = 0; j < 8; j++) /* the ninth was left alone */
            clamp_s16(u + S_CRYSTALS + 2 * j, -1, 99);
        for (j = 0; j < MAX_POWERUPS; j++)
            clamp_f(u + S_POWERUPS + 16 * j + 0x8, -999.0f, 999.0f);
    }
    clamp_u8(s + O_CONTROL_RUMBLE, 1);
}

unsigned gdl_prefs_clamp(unsigned char p[GDL_PREFS_SIZE])
{
    unsigned n = 0;

    n += clamp_s32(p + 0x00, 0, 255);   /* sound volume (the game starts at 128) */
    n += clamp_s32(p + 0x04, 0, 255);   /* music volume */
    n += clamp_s32(p + 0x08, 0, 1);     /* mono or stereo */
    n += clamp_s32(p + 0x0C, -256, 256); /* screen position */
    n += clamp_s32(p + 0x10, -256, 256);
    n += clamp_s32(p + 0x14, 0, 2);     /* difficulty: indexes three scales */
    n += clamp_s32(p + 0x18, 0, 1);     /* compass */
    n += clamp_s32(p + 0x1C, 0, 2);     /* multiplayer rules */
    return n;
}

static uint32_t fnv32(const unsigned char *p, size_t n)
{
    uint32_t h = 0x811C9DC5u;
    while (n--)
        h = (h ^ *p++) * 0x01000193u;
    return h;
}

void gdl_char_pack(unsigned char out[GDL_CHAR_RECORD], const unsigned char save[GDL_CHAR_SIZE],
                   unsigned seat, unsigned slot)
{
    unsigned char *body = out + GDL_CHAR_HEADER;

    memcpy(body, save, GDL_CHAR_SIZE);
    gdl_char_clamp(body);
    memcpy(out, "GDLC", 4);
    out[4] = (unsigned char)GDL_CHAR_VERSION;
    out[5] = (unsigned char)(GDL_CHAR_VERSION >> 8);
    out[6] = (unsigned char)seat;
    out[7] = (unsigned char)slot;
    put32(out + 8, GDL_CHAR_SIZE);
    put32(out + 12, fnv32(body, GDL_CHAR_SIZE));
}

int gdl_char_unpack(const unsigned char *rec, size_t len, unsigned char save[GDL_CHAR_SIZE],
                    unsigned *seat, unsigned *slot)
{
    if (!rec || len != GDL_CHAR_RECORD)
        return -1;
    if (memcmp(rec, "GDLC", 4) != 0)
        return -2;
    if ((unsigned)(rec[4] | rec[5] << 8) != GDL_CHAR_VERSION || get32(rec + 8) != GDL_CHAR_SIZE)
        return -3;
    if (get32(rec + 12) != fnv32(rec + GDL_CHAR_HEADER, GDL_CHAR_SIZE))
        return -4;
    if (rec[6] > 3 || rec[7] >= GDL_CHAR_SLOTS)
        return -5;
    memcpy(save, rec + GDL_CHAR_HEADER, GDL_CHAR_SIZE);
    gdl_char_clamp(save);
    if (seat)
        *seat = rec[6];
    if (slot)
        *slot = rec[7];
    return 0;
}

void gdl_char_name(const unsigned char save[GDL_CHAR_SIZE], char out[9])
{
    int i;
    for (i = 0; i < 8 && save[O_NAME + i]; i++) {
        unsigned char c = save[O_NAME + i];
        out[i] = c >= 0x20 && c <= 0x7E ? (char)c : '_';
    }
    out[i] = 0;
}
