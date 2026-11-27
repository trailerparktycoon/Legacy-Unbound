/* code\game\dyngrid.c: the 64x64 grid of enemies and items used for
 * proximity queries. The whole retail file (0x3B140-0x3B6D0). */
#include "shared/enemy.h"
#include "shared/item.h"
#include "shared/world.h"
#include "game/dyngrid.h"

extern DYNGRID DynGrid[DYNGRID_N][DYNGRID_N];
extern float InvDynGridSize;
extern float MaxEnemyRad;
extern float DynGridMinX;
extern float DynGridSize;
extern float DynGridMinZ;
extern float MaxItemRad;

void PlaceItemInGrid(int i);
void PlaceEnemyInGrid(int e);

/* File statics, in the original's .bss order. */
static int ene_min_z = 0;
static int itm_z = 0;
static int itm_min_x = 0;
static int ene_x = 0;
static int ene_max_z = 0;
static int ene_max_x = 0;
static int ene_min_x = 0;
static int itm_x = 0;
static int ene_idx = 0;
static int ene_z = 0;
static int itm_min_z = 0;
static int itm_idx = 0;
static int itm_max_x = 0;
static int itm_max_z = 0;

/* Grid cell of a world coordinate, clamped to 0..63. Inlined at every
 * call; objfix.py drops the unreferenced out-of-line copies. */
static int DynGridX(float x)
{
    int g = (int)((x - DynGridMinX) * InvDynGridSize);
    if (g < 0)
        g = 0;
    else if (g >= DYNGRID_N)
        g = DYNGRID_N - 1;
    return g;
}

static int DynGridZ(float z)
{
    int g = (int)((z - DynGridMinZ) * InvDynGridSize);
    if (g < 0)
        g = 0;
    else if (g >= DYNGRID_N)
        g = DYNGRID_N - 1;
    return g;
}

void InitDynGrid(float maxerad, float maxirad)
{
    float dz, size;
    DynGridMinX = WorldInfo.worldmin[0];
    DynGridMinZ = WorldInfo.worldmin[2];
    DynGridSize = WorldInfo.worldmax[0] - WorldInfo.worldmin[0];
    dz = WorldInfo.worldmax[2] - WorldInfo.worldmin[2];
    size = (DynGridSize > dz ? DynGridSize : dz) / 64.0f;
    MaxEnemyRad = maxerad;
    DynGridSize = size;
    MaxItemRad = maxirad;
    InvDynGridSize = 1.0 / size;
}

void PlaceItemInGrid(int i)
{
    int x, z, next;
    x = DynGridX(Items[i].objgrp.worldmat[3][0]);
    z = DynGridZ(Items[i].objgrp.worldmat[3][2]);
    next = DynGrid[z][x].itemidx;
    DynGrid[z][x].itemidx = i;
    Items[i].gridnext = next;
}

void PlaceEnemyInGrid(int e)
{
    int x, z, next;
    x = DynGridX(enemies[e].objgrp.worldmat[3][0]);
    z = DynGridZ(enemies[e].objgrp.worldmat[3][2]);
    next = DynGrid[z][x].enemyidx;
    DynGrid[z][x].enemyidx = e;
    enemies[e].gridnext = next;
}

void SetupDynGrid(void)
{
    int x, z, i, n;
    for (z = 0; z < DYNGRID_N; z++)
        for (x = 0; x < DYNGRID_N; x++) {
            DynGrid[z][x].enemyidx = -1;
            DynGrid[z][x].itemidx = -1;
        }
    for (i = 0; i < NumItems; i++)
        if (Items[i].active != -1 && Items[i].info->type != -1)
            PlaceItemInGrid(i);
    n = NumEnemies;
    for (i = 0; i < n; i++)
        if (enemies[i].state)
            PlaceEnemyInGrid(i);
}

void StartEnemyGrid(float *pos, float rad)
{
    if (rad > 0.0f)
        rad = MaxEnemyRad + rad;
    else
        rad = -rad;
    ene_min_x = DynGridX(pos[0] - rad);
    ene_min_z = DynGridZ(pos[2] - rad);
    ene_max_x = DynGridX(rad + pos[0]);
    ene_max_z = DynGridZ(rad + pos[2]);
    ene_x = ene_min_x;
    ene_z = ene_min_z;
    ene_idx = DynGrid[ene_z][ene_x].enemyidx;
}

int NextGridEnemy(void)
{
    int e;
    while (ene_idx < 0) {
        ene_x++;
        if (ene_x > ene_max_x) {
            ene_z++;
            if (ene_z > ene_max_z)
                return -1;
            ene_x = ene_min_x;
        }
        ene_idx = DynGrid[ene_z][ene_x].enemyidx;
    }
    e = ene_idx;
    ene_idx = enemies[e].gridnext;
    return e;
}

void StartItemGrid(float *pos, float rad)
{
    if (rad > 0.0f)
        rad = MaxItemRad + rad;
    else
        rad = -rad;
    itm_min_x = DynGridX(pos[0] - rad);
    itm_min_z = DynGridZ(pos[2] - rad);
    itm_max_x = DynGridX(rad + pos[0]);
    itm_max_z = DynGridZ(rad + pos[2]);
    itm_x = itm_min_x;
    itm_z = itm_min_z;
    itm_idx = DynGrid[itm_z][itm_x].itemidx;
}

int NextGridItem(void)
{
    int i;
    while (itm_idx < 0) {
        itm_x++;
        if (itm_x > itm_max_x) {
            itm_z++;
            if (itm_z > itm_max_z)
                return -1;
            itm_x = itm_min_x;
        }
        itm_idx = DynGrid[itm_z][itm_x].itemidx;
    }
    i = itm_idx;
    itm_idx = Items[i].gridnext;
    return i;
}
