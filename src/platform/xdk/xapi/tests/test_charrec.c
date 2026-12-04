/* charrec: a character record from another console (charrec.c). A record
 * the game could write passes unchanged; each index, count and float out of
 * range is brought back; random bytes always come out within the limits and
 * a second clamp changes nothing; the wire record round-trips and a damaged,
 * foreign or mis-sized one is refused. */
#include "gdl_charrec.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "check.h"

static uint32_t rng = 0x12345678u;

static uint32_t next(void)
{
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
}

static uint32_t g32(const unsigned char *p)
{
    return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}

static void p32(unsigned char *p, uint32_t v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
}

static int g16(const unsigned char *p)
{
    return (int16_t)(uint16_t)(p[0] | p[1] << 8);
}

static void p16(unsigned char *p, int v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)((unsigned)v >> 8);
}

static float gf(const unsigned char *p)
{
    uint32_t b = g32(p);
    float f;
    memcpy(&f, &b, 4);
    return f;
}

static void pf(unsigned char *p, float f)
{
    uint32_t b;
    memcpy(&b, &f, 4);
    p32(p, b);
}

#define ATT(s, i) ((s) + 0x10 + (i) * 0x18)
#define STAT(s, i) ((s) + 0x190 + (i) * 0x1C)
#define STUFF(s, i) ((s) + 0x350 + (i) * 0x254)

/* A character the game could have written: a level 40 warrior in class 3,
 * class 9 unlocked, with a powerup and the help flags. */
static void sample(unsigned char *s)
{
    memset(s, 0, GDL_CHAR_SIZE);
    memcpy(s, "HERO\0\0\0\0", 8);
    p16(s + 0x8, 3);
    s[0xA] = 2;
    s[0xB] = 1;
    p16(s + 0xC, 1 << 1);
    p16(s + 0xE, 55);
    for (int i = 0; i < 16; i++) {
        p32(ATT(s, i), i == 3 ? 85800 : 0);
        pf(ATT(s, i) + 4, i == 3 ? 1450.0f : 0.0f);
        pf(ATT(s, i) + 8, 12.0f);
        p32(STAT(s, i), 5000);
        pf(STAT(s, i) + 0x18, 36000.5f);
        p16(STUFF(s, i), 9);
        p16(STUFF(s, i) + 2, 3);
        p16(STUFF(s, i) + 4, 0x7FE);
        p16(STUFF(s, i) + 6, 0x1FFF);
        p16(STUFF(s, i) + 8, 0xFFFF);
        p16(STUFF(s, i) + 0xA, 1);
        p16(STUFF(s, i) + 0x18, -1);
        p16(STUFF(s, i) + 0x1E, 4);
        p32(STUFF(s, i) + 0x30, 99999);
        pf(STUFF(s, i) + 0x34, -1.0f);
        p32(STUFF(s, i) + 0x38, 9);
        p32(STUFF(s, i) + 0x40, 0x80000);
        STUFF(s, i)[0x234] = 2;
    }
    memset(s + 0x2890, 0xFF, 16 * 14);
    s[0x2970] = 2;
    s[0x2971] = 1;
    memset(s + 0x2974, 0x11, 256);
}

static void game_values_pass(void)
{
    unsigned char s[GDL_CHAR_SIZE], c[GDL_CHAR_SIZE];
    char name[9];

    sample(s);
    memcpy(c, s, sizeof(c));
    CHECK_EQ(gdl_char_clamp(c), 0);
    CHECK(memcmp(c, s, sizeof(c)) == 0);
    gdl_char_name(s, name);
    CHECK(strcmp(name, "HERO") == 0);

    /* The second eight classes with their unlock bit. */
    p16(s + 0x8, 9);
    CHECK_EQ(gdl_char_clamp(s), 0);
    CHECK_EQ(gdl_char_level(0), 1);
    CHECK_EQ(gdl_char_level(85800), 40);
    CHECK_EQ(gdl_char_level(0x54218), 99);
    CHECK_EQ(gdl_char_level(0x7FFFFFFF), 99);
}

static void out_of_range(void)
{
    unsigned char s[GDL_CHAR_SIZE];
    uint32_t nan = 0x7FC00000u, inf = 0x7F800000u, denorm = 0x00000001u;

    sample(s);
    s[2] = 0xE9;                    /* a byte past ASCII */
    s[6] = 0x07;                    /* a control character after the 0 */
    p16(s + 0x8, 200);              /* class past the 16 */
    s[0xA] = 7;                     /* colour past the 4 */
    p32(ATT(s, 3), (uint32_t)-5);   /* experience below 0 */
    p32(ATT(s, 3) + 4, nan);        /* health NaN */
    p32(ATT(s, 4) + 4, inf);        /* health infinite */
    p32(ATT(s, 5) + 8, denorm);     /* a denormal stat */
    pf(ATT(s, 6) + 0xC, 1.0e30f);   /* armor far past 999 */
    p16(STUFF(s, 3), 500);          /* potions */
    p16(STUFF(s, 3) + 2, -4);       /* keys */
    p16(STUFF(s, 3) + 0xA, 1000);   /* powerups past the 32 */
    p32(STUFF(s, 3) + 0x30, 0x7FFFFFFF);
    p32(STUFF(s, 3) + 0x38, 0x41414141u); /* powerup type */
    STUFF(s, 3)[0x234] = 200;       /* powerup state */
    s[0x2970] = 0xFF;               /* control scheme */

    CHECK(gdl_char_clamp(s) >= 16);
    CHECK_EQ(s[2], '_');
    CHECK_EQ(s[6], '_');
    CHECK_EQ(g16(s + 0x8), 7);      /* 15, locked: its base class */
    CHECK_EQ(s[0xA], 0);
    CHECK_EQ((int32_t)g32(ATT(s, 3)), 0);
    CHECK(g32(ATT(s, 3) + 4) == 0);
    CHECK(g32(ATT(s, 4) + 4) == 0);
    CHECK(g32(ATT(s, 5) + 8) == 0);
    CHECK(gf(ATT(s, 6) + 0xC) == 999.0f);
    CHECK_EQ(g16(STUFF(s, 3)), 9);
    CHECK_EQ(g16(STUFF(s, 3) + 2), 0);
    CHECK_EQ(g16(STUFF(s, 3) + 0xA), 32);
    CHECK_EQ((int32_t)g32(STUFF(s, 3) + 0x30), 99999);
    CHECK_EQ((int32_t)g32(STUFF(s, 3) + 0x38), 31);
    CHECK_EQ(STUFF(s, 3)[0x234], 3);
    CHECK_EQ(s[0x2970], 3);
    CHECK_EQ(gdl_char_clamp(s), 0);
}

/* Everything the game reads as an index, count or float is in range. */
static int within_limits(const unsigned char *s)
{
    int ok = 1, alt = g16(s + 0x8);

    for (int i = 0; i < 8; i++)
        ok &= s[i] == 0 || (s[i] >= 0x20 && s[i] <= 0x7E);
    ok &= alt >= 0 && alt < 16 && s[0xA] <= 3;
    if (alt >= 8)
        ok &= (g16(s + 0xC) >> (alt - 8) & 1) != 0;
    for (int i = 0; i < 16; i++) {
        float h = gf(ATT(s, i) + 4);
        ok &= (int32_t)g32(ATT(s, i)) >= 0 && h >= 0.0f && h <= 9999.0f;
        for (int j = 0; j < 4; j++) {
            float f = gf(ATT(s, i) + 8 + 4 * j);
            ok &= isfinite(f) && f >= -999.0f && f <= 999.0f;
        }
        ok &= g16(STUFF(s, i)) >= 0 && g16(STUFF(s, i)) <= 9;
        ok &= g16(STUFF(s, i) + 0xA) >= 0 && g16(STUFF(s, i) + 0xA) <= 32;
        for (int j = 0; j < 32; j++) {
            ok &= isfinite(gf(STUFF(s, i) + 0x34 + 16 * j));
            ok &= g32(STUFF(s, i) + 0x38 + 16 * j) < 32;
            ok &= STUFF(s, i)[0x234 + j] <= 3;
        }
    }
    ok &= s[0x2970] <= 3;
    return ok;
}

static void fuzz(void)
{
    static unsigned char s[GDL_CHAR_SIZE], c[GDL_CHAR_SIZE];
    int bad = 0, again = 0;

    for (int round = 0; round < 3000; round++) {
        if (round & 1) {
            /* All random. */
            for (unsigned i = 0; i < GDL_CHAR_SIZE; i++)
                s[i] = (unsigned char)next();
        } else {
            /* A good record with a few hundred random bytes. */
            sample(s);
            for (int k = 0; k < 300; k++)
                s[next() % GDL_CHAR_SIZE] = (unsigned char)next();
        }
        gdl_char_clamp(s);
        bad += !within_limits(s);
        memcpy(c, s, sizeof(c));
        again += gdl_char_clamp(c) != 0 || memcmp(c, s, sizeof(c)) != 0;
    }
    CHECK_EQ(bad, 0);
    CHECK_EQ(again, 0);
}

static void wire(void)
{
    static unsigned char s[GDL_CHAR_SIZE], back[GDL_CHAR_SIZE], rec[GDL_CHAR_RECORD];
    unsigned seat = 9, slot = 9;

    sample(s);
    s[0xA] = 9; /* clamped on the way out */
    gdl_char_pack(rec, s, 2, 5);
    CHECK(memcmp(rec, "GDLC", 4) == 0);
    CHECK_EQ(rec[4] | rec[5] << 8, GDL_CHAR_VERSION);
    CHECK_EQ(gdl_char_unpack(rec, sizeof(rec), back, &seat, &slot), 0);
    CHECK_EQ(seat, 2);
    CHECK_EQ(slot, 5);
    CHECK_EQ(back[0xA], 0);
    s[0xA] = 0;
    CHECK(memcmp(back, s, sizeof(s)) == 0);

    memset(back, 0xAB, sizeof(back));
    CHECK_EQ(gdl_char_unpack(rec, sizeof(rec) - 1, back, &seat, &slot), -1);
    CHECK_EQ(gdl_char_unpack(NULL, sizeof(rec), back, &seat, &slot), -1);
    rec[0] = 'X';
    CHECK_EQ(gdl_char_unpack(rec, sizeof(rec), back, &seat, &slot), -2);
    rec[0] = 'G';
    rec[4] = 2;
    CHECK_EQ(gdl_char_unpack(rec, sizeof(rec), back, &seat, &slot), -3);
    rec[4] = 1;
    rec[GDL_CHAR_HEADER + 100] ^= 1;
    CHECK_EQ(gdl_char_unpack(rec, sizeof(rec), back, &seat, &slot), -4);
    rec[GDL_CHAR_HEADER + 100] ^= 1;
    rec[7] = 8;
    CHECK_EQ(gdl_char_unpack(rec, sizeof(rec), back, &seat, &slot), -5);
    CHECK_EQ(back[0], 0xAB); /* nothing written on a refusal */
}

int main(void)
{
    game_values_pass();
    out_of_range();
    fuzz();
    wire();
    return check_result("charrec");
}
