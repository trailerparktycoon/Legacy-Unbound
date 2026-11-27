/* code\game\tower.c, second unit: TowerNeedCrystalsMsg to
 * PlayerUseLegendItem (0x85BE0-0x860D0). The item helpers take pidx < 0
 * for all four players. */
#include "shared/player.h"

extern float tower_door_mtime[8];
extern float tower_garg_mtime[3];
extern float Time;
extern int lbl_00136240;                /* all exits open */
extern char lbl_00129E0C[];             /* door messages */
extern char lbl_00129E18[];
extern char lbl_00129E28[];

int FindScrollMessageList(int sidx, char *desc);
void ScrollMessageBox(int pmask, int msg, int idx, int sidx);

/* Door idx wants more crystals; says so at most every ten seconds. */
void TowerNeedCrystalsMsg(int pmask, int idx)
{
    if (Time > tower_door_mtime[idx]) {
        int msg;
        if (lbl_00136240) {
            msg = FindScrollMessageList(0, lbl_00129E0C);
            ScrollMessageBox(pmask, msg, 0, -1);
        } else {
            msg = FindScrollMessageList(0, lbl_00129E18);
            ScrollMessageBox(pmask, msg, idx, -1);
        }
        tower_door_mtime[idx] = Time + 10.0;
    }
}

void TowerNeedGargItemsMsg(int pmask, int garg)
{
    if (Time > tower_garg_mtime[garg]) {
        int msg = FindScrollMessageList(0, lbl_00129E28);
        ScrollMessageBox(pmask, msg, garg, -1);
        tower_garg_mtime[garg] = Time + 10.0;
    }
}


/* The runes player pidx holds (saved for the class or picked up), all of
 * them for runeidx < 0, else whether it has rune runeidx (a mask for
 * runeidx above 13). */
int PlayerHasRune(int pidx, int runeidx)
{
    unsigned short runes;
    unsigned short mask;
    int i;
    int first;
    int last;

    runes = 0;
    if (pidx < 0) {
        first = 0;
        last = 3;
    } else {
        first = pidx;
        last = pidx;
    }
    for (i = first; i <= last; i++) {
        struct player *pl = &players[i];
        if (pl->state)
            runes |= pl->save.stuff[pl->alttype].runes | pl->runes;
    }
    if (runeidx < 0)
        return runes;
    if (runeidx > 13)
        mask = runeidx;
    else
        mask = 1 << runeidx;
    return (runes & mask) == mask;
}

void PlayerGiveRune(int pidx, int runeidx)
{
    int i;
    int first;
    int last;

    if (pidx < 0) {
        first = 0;
        last = 3;
    } else {
        first = pidx;
        last = pidx;
    }
    for (i = first; i <= last; i++) {
        struct player *pl = &players[i];
        if (pl->state == 1 || pl->state == 4)
            pl->runes |= 1 << runeidx;
    }
}

/* Flips rune runeidx; one given up goes from the class's saved runes too. */
void PlayerToggleRune(int pidx, int runeidx)
{
    int i;
    int first;
    int last;

    if (pidx < 0) {
        first = 0;
        last = 3;
    } else {
        first = pidx;
        last = pidx;
    }
    for (i = first; i <= last; i++) {
        struct player *pl = &players[i];
        if (pl->state == 1 || pl->state == 4) {
            pl->runes ^= 1 << runeidx;
            if (!(pl->runes & (1 << runeidx)))
                pl->save.stuff[pl->alttype].runes = pl->runes;
        }
    }
}

int PlayerHasShard(int pidx, int wldidx)
{
    unsigned short shards;
    unsigned short mask;
    int i;
    int first;
    int last;

    shards = 0;
    if (pidx < 0) {
        first = 0;
        last = 3;
    } else {
        first = pidx;
        last = pidx;
    }
    for (i = first; i <= last; i++) {
        struct player *pl = &players[i];
        if (pl->state)
            shards |= pl->save.stuff[pl->alttype].shards | pl->shards;
    }
    if (wldidx < 0)
        return shards;
    if (wldidx > 14)
        mask = wldidx;
    else
        mask = 1 << wldidx;
    return (shards & mask) == mask;
}

void PlayerGiveShard(int pidx, int wldidx)
{
    int i;
    int first;
    int last;

    if (pidx < 0) {
        first = 0;
        last = 3;
    } else {
        first = pidx;
        last = pidx;
    }
    for (i = first; i <= last; i++) {
        struct player *pl = &players[i];
        if (pl->state == 1)
            pl->shards |= 1 << wldidx;
    }
}

void PlayerToggleShard(int pidx, int wldidx)
{
    int i;
    int first;
    int last;

    if (pidx < 0) {
        first = 0;
        last = 3;
    } else {
        first = pidx;
        last = pidx;
    }
    for (i = first; i <= last; i++) {
        struct player *pl = &players[i];
        if (pl->state == 1) {
            pl->shards ^= 1 << wldidx;
            if (!(pl->shards & (1 << wldidx)))
                pl->save.stuff[pl->alttype].shards = pl->shards;
        }
    }
}

int PlayerHasLegendItem(int pidx, int wldidx)
{
    int i;
    int first;
    int last;

    if (pidx < 0) {
        first = 0;
        last = 3;
    } else {
        first = pidx;
        last = pidx;
    }
    for (i = first; i <= last; i++) {
        struct player *pl = &players[i];
        if (pl->state && (pl->save.stuff[pl->alttype].legend_items & (1 << wldidx)))
            return 1;
    }
    return 0;
}

void PlayerGiveLegendItem(int pidx, int wldidx)
{
    int i;
    int first;
    int last;

    if (pidx < 0) {
        first = 0;
        last = 3;
    } else {
        first = pidx;
        last = pidx;
    }
    for (i = first; i <= last; i++) {
        struct player *pl = &players[i];
        if (pl->state == 1 || pl->state == 4)
            pl->save.stuff[pl->alttype].legend_items |= 1 << wldidx;
    }
}

void PlayerUseLegendItem(int pidx, int wldidx)
{
    int i;
    int first;
    int last;

    if (pidx < 0) {
        first = 0;
        last = 3;
    } else {
        first = pidx;
        last = pidx;
    }
    for (i = first; i <= last; i++) {
        struct player *pl = &players[i];
        pl->save.stuff[pl->alttype].legend_items &= ~(1 << wldidx);
    }
}
