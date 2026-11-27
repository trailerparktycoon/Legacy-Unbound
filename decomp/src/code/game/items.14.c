/* code\game\items.c, fourteenth part: 0x51720-0x51BC0 (print_closest_item,
 * get_info_type and print_item_info, the item debug display). */
#include <math.h>
#include <string.h>
#include "game/items.h"
#include "shared/world.h"

/* An item info row as these read it (0x50 bytes). A type of -1 is a
 * group: subtype holds the count and idx the rows it picks from. */
struct iteminfo_dbg {
    int type;                                /* 0x00 */
    int subtype;                             /* 0x04 */
    short idx[0x10];                         /* 0x08 */
    char desc[0x14];                         /* 0x28 */
    int property;                            /* 0x3C */
    short value;                             /* 0x40 */
    char pad42[0x0A];
    struct atreeheader *header;              /* 0x4C, as iteminfo_row's */
}; /* 0x50 */

extern char *item_type_desc[];
extern char *item_subtype_desc[];
extern char tbuf_00136210[0x20];

/* Communal globals, by address (the .bss past the file statics is
 * reordered against the PDB). */
#define lbl_00BAC2A8 ((struct iteminfo_dbg *)WorldInfo.iteminfo) /* WorldInfo.iteminfo (0xBAC2A8): the item info table */
extern char lbl_0011EC54[];                  /* key and potion line */
extern char lbl_0011EC64[];
extern char lbl_0011EC6C[];
extern char lbl_0011EC74[];
extern char lbl_0011EC7C[];
extern char lbl_0011EC84[];
extern char lbl_0011EC8C[];
extern char lbl_0011EC94[];                  /* container line */
extern char lbl_0011ECA0[];                  /* other items line */

void StartItemGrid(float *pos, float rad);
int NextGridItem(void);
float NormalVector(float *v);
void get_screen_text_pos(int num, int *XXX, int *YYY, float *attnpos);
#include "game/fontmsg.h"
int sprintf(char *buf, const char *fmt, ...);

static float print_closest_item(float *pos, struct item **colitem, float maxdist)
{
    struct item *best = 0;
    float mindist = -1.0f;
    float dpos[3];
    float dist;
    struct item *ip;
    int i;

    StartItemGrid(pos, maxdist);
    while ((i = NextGridItem()) >= 0) {
        ip = &Items[i];
        if (ip->active == -1 || ip->minoff)
            continue;
        dpos[0] = ip->objgrp.coll_pos[0] - pos[0];
        dpos[1] = ip->objgrp.coll_pos[1] - pos[1];
        dpos[2] = ip->objgrp.coll_pos[2] - pos[2];
        dist = NormalVector(dpos);
        if (mindist < 0.0f || dist < mindist) {
            mindist = dist;
            best = ip;
        }
    }
    *colitem = best;
    return mindist;
}

void get_info_type(struct iteminfo_dbg *info, int *typep, int *subtypep, int *valuep,
                   int *propertyp, char **desc)
{
    int type;
    int subtype;
    int value;
    int property;
    char *tname;
    int ttype;
    int tsubtype;
    int tvalue;
    int tproperty;
    char *name;
    int n;
    int i;

    if (info->type == -1) {
        n = info->subtype;
        get_info_type(&lbl_00BAC2A8[info->idx[0]], &type, &subtype, &value, &property,
                      &name);
        for (i = 1; i < n; i++) {
            get_info_type(&lbl_00BAC2A8[info->idx[i]], &ttype, &tsubtype, &tvalue,
                          &tproperty, &tname);
            if (ttype != type)
                type = 0;
            if (tsubtype != subtype)
                subtype = 0;
            if (tvalue != value)
                value = 0;
            if (tproperty != property)
                property = 0;
            if (!name || !tname) {
                tname = 0;
                name = 0;
            } else if (strcmp(name, tname)) {
                name = 0;
            }
        }
        *typep = type;
        *subtypep = subtype;
        *valuep = value;
        *propertyp = property;
        *desc = name;
        return;
    }
    *typep = info->type;
    *subtypep = info->subtype;
    *valuep = info->value;
    if (info->type != 1 || info->subtype != 3)
        *valuep = fabs(*valuep);
    *propertyp = info->property;
    *desc = info->desc;
}

void print_item_info(float *pos)
{
    int type;
    int subtype;
    int y;
    int x;
    struct item *item;
    char *desc;
    int property;
    int value;

    print_closest_item(pos, &item, 20.0f);
    if (!item)
        return;
    get_info_type((struct iteminfo_dbg *)item->info, &type, &subtype, &value, &property,
                  &desc);
    get_screen_text_pos(0, &x, &y, item->objgrp.worldmat[3]);
    if (type == 2 && ITEM_DATA_KIND(item) >= 0)
        get_info_type(&lbl_00BAC2A8[ITEM_DATA_KIND(item)], &type, &subtype, &value,
                      &property, &desc);
    if (x <= 0x20 || x >= 0x1E0 || y < 0 || y >= 0x180)
        return;
    switch (type) {
    case 1:
        if ((unsigned int)subtype >= 0x11)
            return;
        DrawText(-x, y, 0, 0xFFFFFF, lbl_0011EC54, item_type_desc[1],
                 item_subtype_desc[subtype], value, item->minplayers);
        return;
    case 5:
    case 12:
        if (!ITEM_DATA_PTR(item))
            return;
        if (type == 12)
            sprintf(tbuf_00136210, lbl_0011EC64);
        else if (subtype == 0x14 || subtype == 0x16)
            sprintf(tbuf_00136210, lbl_0011EC6C);
        else if (subtype == 0x15 || subtype == 0x17)
            sprintf(tbuf_00136210, lbl_0011EC74);
        else if (subtype == 0x19 || subtype == 0x1A)
            sprintf(tbuf_00136210, lbl_0011EC7C);
        else if (subtype >= 0x1B && subtype <= 0x1D)
            sprintf(tbuf_00136210, lbl_0011EC84);
        else
            sprintf(tbuf_00136210, lbl_0011EC8C);
        DrawText(-x, y, 0, 0xFFFFFF, lbl_0011EC94, tbuf_00136210, ITEM_DATA_PTR(item),
                 item->minplayers);
        return;
    default:
        DrawText(-x, y, 0, 0xFFFFFF, lbl_0011ECA0, item_type_desc[type], item->minplayers);
        return;
    }
}
