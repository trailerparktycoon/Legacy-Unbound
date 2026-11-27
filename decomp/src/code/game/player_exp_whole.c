/* code\game\player.c, thirty-first part continued: whole-file source for
 * player.31b.c (ModifyExp, 0x67A30) and player.31c.c (AddExp and IncLevel,
 * 0x67B60-0x67D7A). ModifyExp is a register-argument static (player in esi,
 * experience in eax), which cl gives that convention only when its callers
 * are in the same file; cc.py drops what lies outside each unit, and
 * statics.txt exports ModifyExp from player.31b.c. Its level-down loop has
 * to be a while loop (test at the top): as a do-while inside an if, cl
 * keeps the level in ebx instead of the constant 1.
 * SetPlayerLevel after IncLevel stays asm on the Xbox; player.35.c has its C. */
#include "game/player.h"
#include "shared/gauntworld.h"

extern unsigned __int64 AuxLevels;

void PlayerUpdateAtts(struct player *pp, int alttype, struct P_SAVE_ATTS *sa);
void set_player_default_atts(struct player *pp);
void NewHelp(int num, int pnum, float *pos);
int StartLevelUpFX(float *pos, int color);
void SfxSetParent(int idx, struct mbnode *parent);
void AudioGainedLevel(int player, int gained);

/* LevelDeltaExp and LevelToExp are in the PDB but not in the retail XBE:
 * every call was inlined. */
static int LevelDeltaExp(int lv)
{
    if (lv <= 60)
        return lv * 60 + 940;
    return 0x11f8;
}

/* Experience needed for a level. */
static int LevelToExp(int lv)
{
    if (lv <= 60)
        return (lv * 30 + 1000) * (lv - 1);
    return lv * 0x11f8 - 0x1b0d0;
}

/* Adds xp and moves the level to match: 1 if it went up, -1 if down. */
static int ModifyExp(struct player *pp, int xp)
{
    int ret = 0;

    pp->exp += xp;
    if (pp->exp < 0)
        pp->exp = 0;
    if (xp > 0) {
        if (pp->exp >= LevelToExp(pp->lv + 1)) {
            do {
                if (pp->lv >= 99)
                    break;
                pp->lv++;
                ret = 1;
                PlayerUpdateAtts(pp, pp->alttype, 0);
            } while (pp->exp >= LevelToExp(pp->lv + 1));
        }
    } else if (xp < 0) {
        while (pp->lv > 1) {
            if (pp->exp >= LevelToExp(pp->lv))
                break;
            pp->lv--;
            ret = -1;
            PlayerUpdateAtts(pp, pp->alttype, 0);
        }
    }
    return ret;
}

/* close: 1 for a close attack (which also builds turbo power), 0 for a
 * weapon, -1 for the partner's share, -2 for a share of a level's worth. */
int AddExp(int player, int xp, int close)
{
    struct player *pp = &players[player];
    int ret;

    if (close == -2) {
        if (xp < 0 && pp->lv == 99)
            return 0;
        xp = (int)(LevelDeltaExp(pp->lv) * 0.01) * xp;
    } else {
        float mul = level_data->xpmul;

        if (level_data->plevel > 0 && pp->lv > level_data->plevel)
            mul = mul / ((pp->lv - level_data->plevel) * 0.1 + 1.0);
        xp = (int)(xp * mul);
        if (AuxLevels & 0x10)
            xp = (int)(xp * 5.0);
    }
    ret = ModifyExp(pp, xp);
    if (close == 1) {
        if (pp->attack_type < 11)
            pp->power += xp * 0.025;
        if (pp->power > 100.0)
            pp->power = 100.0f;
    }
    if (ret) {
        if (xp < 0) {
            AudioGainedLevel(player, -1);
        } else if (xp > 0) {
            int fx;

            NewHelp(0x22, player, pp->objgrp.attn_pos);
            fx = StartLevelUpFX(0, pp->plyr_color);
            SfxSetParent(fx, pp->objgrp.node);
            pp->health += 100.0;
        }
    }
    if (close >= 0 && pp->partner)
        AddExp(pp->partner->index, xp, -1);
    return ret;
}

int IncLevel(int idx, int n)
{
    struct player *pp = &players[idx];

    ModifyExp(pp, LevelToExp(pp->lv + n) - pp->exp + 1);
    pp->health += n * 100.0;
    return pp->lv;
}
