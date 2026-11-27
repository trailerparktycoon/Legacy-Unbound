/* code\game\enemy.c, enemy_fix_ai (0x3D820-0x3D930): the ai an enemy of a
 * type and level gets when the generator gives none. Non-matching
 * (nonmatching.txt): written from the asm for the port. */
int RandInt(int range);

int enemy_fix_ai(int type, int level, int ai)
{
    switch (type) {
    case 0: case 3: case 6: case 9: case 12: case 15: case 18: case 21: case 22:
        if (ai == 2 || ai == 4)
            return ai;
        return RandInt(1) ? 4 : 2;
    case 2: case 7: case 14: case 17: case 24:
        if (ai)
            return ai;
        switch (level) {
        case 3:
            return 0x1e;
        case 4:
            return 0x17;
        case 5:
            return 0x11;
        case 6:
            return 0x12;
        }
        return 7;
    case 1: case 4: case 5: case 8: case 10: case 11: case 13: case 16: case 19:
    case 20: case 25: case 32: case 33:
        if (ai)
            return ai;
        switch (level) {
        case 6:
            return 0x12;
        case 5:
            return 0x11;
        case 4:
            return 0x17;
        }
        return 7;
    case 27:
        return 0x1f;
    case 29:
        return 0x13;
    case 30:
        return 3;
    case 31:
        return 0x1b;
    }
    return ai;
}
