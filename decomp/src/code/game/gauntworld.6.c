/* code\game\gauntworld.c, sixth part: 0x4AFC0-0x4B040 (GauntLoadWorld).
 * Loads a wave's world data and, unless a model is preloaded, its world
 * and enemies in the foreground; returns a count from the world headers'
 * item instances, locators and objects. */
#include "shared/world.h"

void LoadWorldData(int wave);
int LoadGauntWorldStart(int level);
int LoadGauntWorldDone(int p, int abort);
void DefunctThreads(unsigned int Flags);

int GauntLoadWorld(int wld, int preload_model)
{
    int n = 0;

    LoadWorldData(wld);
    if (preload_model < 0) {
        LoadGauntWorldStart(wld);
        while (!LoadGauntWorldDone(0, 0))
            DefunctThreads(-1);
    }
    if (WorldHeader)
        n = WorldHeader->niteminsts * 3 + WorldHeader->nlocators + WorldHeader->nwobjs;
    if (ColWorldHeader)
        n += ColWorldHeader->niteminsts * 2 + ColWorldHeader->nlocators + ColWorldHeader->nwobjs;
    return n;
}
