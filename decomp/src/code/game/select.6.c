typedef struct WorldSel {
    int world;
    int pad[3];
    int boss_beat_flag;
    int boss_runes;
    int pad2[3];
} WorldSel;

extern WorldSel worldseltab[12];

/* The original scans 13 entries of the 12-entry table (0x1B0 bytes); the
 * 13th is fw_color and the start of light_color, whose 0xFFFF0000 never
 * matches a world. cl 13 (the Xbox build) keeps the original's loop; other
 * builds stop at the table's end, with the same results. */
#if defined(_MSC_VER) && defined(_M_IX86)
#define WORLDSEL_SCAN 13
#else
#define WORLDSEL_SCAN 12
#endif

int GetBossBeatFlag(int world)
{
    int i;
    for (i = 0; i < WORLDSEL_SCAN; i++) {
        if (worldseltab[i].world == world)
            return worldseltab[i].boss_beat_flag;
    }
    return 0;
}

int GetBossRunes(int world)
{
    int i;
    for (i = 0; i < WORLDSEL_SCAN; i++) {
        if (worldseltab[i].world == world)
            return worldseltab[i].boss_runes;
    }
    return 0;
}
