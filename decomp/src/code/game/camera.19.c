/* code\game\camera.c: debug_camera_pos (0x22670-0x22DD0), non-matching.
 *
 * Every byte but the inner item-type switch of the a_mode 7 case, where
 * the original loads info->subtype into edi and does `add esi, -6` inside
 * the default arm; cl hoists the -6 above the dec/sub chain and compares
 * the subtype in memory. A local for the subtype didn't help.
 *
 * The camera slots, items and enemies are read through their shared
 * layouts so the unit agrees with the rest of the game on 64-bit builds. */

#include "shared/world.h"
#include "shared/enemy.h"
#include "game/camera.h"
#include "game/items.h"

int MBScreenHeight(void);
int MBScreenWidth(void);
float FixAngle(float a);
void text_set_color(int color);
void xyprintf(int x, int y, const char *fmt, ...);
int EnemyDescType(void *desc);

extern unsigned __int64 AuxLevels;
extern char *itemname[];
extern char *itemsubname[];
extern char *enemy_names[];

extern struct CAMERA lbl_00BEB5E0[NUM_CAMERAS];  /* Cam */
extern int lbl_00BEC05C;                         /* cam_no */
#define lbl_00BAC2A8 ((struct iteminfo_row *)WorldInfo.iteminfo) /* WorldInfo.iteminfo (0xBAC2A8) */
extern char *lbl_00119574[3];                    /* item action names */

extern char lbl_00119580[], lbl_00119598[], lbl_001195B0[], lbl_001195C4[],
    lbl_001195D4[], lbl_001195E8[], lbl_001195F0[], lbl_001195F8[],
    lbl_00119600[], lbl_00119608[], lbl_00119610[], lbl_00119618[],
    lbl_00119620[], lbl_00119628[], lbl_00119630[], lbl_00119638[],
    lbl_00119640[], lbl_00119648[], lbl_00119650[], lbl_00119658[],
    lbl_00119660[], lbl_00119668[], lbl_00119678[], lbl_00119698[],
    lbl_001196A8[], lbl_001196C8[], lbl_001196D8[], lbl_001196F8[],
    lbl_00119708[], lbl_00119728[], lbl_00119738[], lbl_00119758[],
    lbl_00119768[], lbl_00119788[], lbl_00119798[], lbl_001197B8[],
    lbl_001197C8[], lbl_001197E8[], lbl_001197F8[], lbl_00119818[],
    lbl_00119828[], lbl_00119848[], lbl_00119858[], lbl_00119878[],
    lbl_00119898[], lbl_001198B8[], lbl_001198D8[], lbl_001198F4[],
    lbl_00119914[], lbl_00119934[], lbl_00119954[], lbl_00119974[],
    lbl_00119988[], lbl_001199A8[], lbl_001199C8[], lbl_001199E8[],
    lbl_00119A08[], lbl_00119A18[], lbl_00119A38[];

#define PI 3.141592654
#define RAD2DEG(a) ((float)((a) * 180.0) / PI)

void debug_camera_pos(void)
{
    struct CAMERA *c;
    struct item *it;
    struct iteminfo_row *info;
    struct iteminfo_row *tt;
    struct enemy *e;
    int y, line, t, st, idx;
    float ang;

    if (!(AuxLevels & 1))
        return;

    c = &lbl_00BEB5E0[lbl_00BEC05C];
    y = MBScreenHeight();
    MBScreenWidth();
    y /= 8;
    if (y != 32)
        y -= 2;

    ang = RAD2DEG(FixAngle(2.0 * PI - c->pyr[1]));
    if (ang < 0)
        ang += 360.0;
    if (ang > 359.95)
        ang = 0;

    text_set_color(0xFF00);
    xyprintf(1, y - 12, lbl_00119580, c->wpos[0], c->wpos[1], c->wpos[2]);
    xyprintf(1, y - 11, lbl_00119598, c->attn[0], c->attn[1], c->attn[2]);
    xyprintf(1, y - 10, lbl_001195B0, ang, c->pyr[1]);
    xyprintf(1, y - 9, lbl_001195C4, (int)RAD2DEG(c->pyr[0]));
    xyprintf(1, y - 8, lbl_001195D4, c->radius);
    line = y - 7;
    xyprintf(1, line, lbl_001195E8);

    switch (c->c_mode) {
    case 0: xyprintf(5, line, lbl_001195F0); break;
    case 1: xyprintf(5, line, lbl_001195F8); break;
    case 2: xyprintf(5, line, lbl_00119600); break;
    case 3: xyprintf(5, line, lbl_00119608); break;
    case 4: xyprintf(5, line, lbl_00119610); break;
    case 5: xyprintf(5, line, lbl_00119618); break;
    case 6: xyprintf(5, line, lbl_00119620); break;
    case 7: xyprintf(5, line, lbl_00119628); break;
    case 8: xyprintf(5, line, lbl_00119630); break;
    case 9: xyprintf(5, line, lbl_00119638); break;
    case 10: xyprintf(5, line, lbl_00119640); break;
    case 11: xyprintf(5, line, lbl_00119648); break;
    case 12: xyprintf(5, line, lbl_00119650); break;
    default: xyprintf(5, line, lbl_00119658); break;
    }
    xyprintf(14, line, lbl_00119660);

    switch (c->a_mode) {
    case 0:
        xyprintf(18, line, lbl_00119668);
        xyprintf(14, y - 6, lbl_00119678);
        break;
    case 1:
        xyprintf(18, line, lbl_00119698);
        xyprintf(14, y - 6, lbl_001196A8);
        break;
    case 3:
        xyprintf(18, line, lbl_001196C8);
        xyprintf(14, y - 6, lbl_001196D8);
        break;
    case 2:
        xyprintf(18, line, lbl_001196F8);
        xyprintf(14, y - 6, lbl_00119708);
        break;
    case 4:
        xyprintf(18, line, lbl_00119728);
        xyprintf(14, y - 6, lbl_00119738);
        break;
    case 5:
        xyprintf(18, line, lbl_00119758, c->pn);
        xyprintf(14, y - 6, lbl_00119768);
        break;
    case 6:
        idx = c->en;
        e = &enemies[idx];
        xyprintf(18, line, lbl_00119788, idx);
        xyprintf(14, y - 6, lbl_00119798, enemy_names[e->type], e->algorithm);
        break;
    case 8:
        xyprintf(18, line, lbl_001197B8, c->mn);
        xyprintf(14, y - 6, lbl_001197C8);
        break;
    case 9:
        xyprintf(18, line, lbl_001197E8, c->ln);
        xyprintf(14, y - 6, lbl_001197F8);
        break;
    case 10:
        xyprintf(18, line, lbl_00119818, c->cn);
        xyprintf(14, y - 6, lbl_00119828);
        break;
    case 7:
        idx = c->gn;
        it = &Items[idx];
        xyprintf(18, line, lbl_00119848, idx, it->minplayers);
        info = ITEMINFO(it);
        t = info->type;
        if (t < 0)
            t = 0;
        switch (t) {
        case 2:
            tt = &lbl_00BAC2A8[it->data.container.index];
            st = tt->type;
            if (st < 0)
                st = 0;
            switch (st) {
            case 1:
                xyprintf(14, y - 6, lbl_00119878, itemname[t],
                         itemsubname[tt->subtype]);
                break;
            case 4:
                xyprintf(14, y - 6, lbl_00119858, itemname[t],
                         enemy_names[EnemyDescType(tt->desc)]);
                break;
            default:
                idx = info->subtype;
                if (idx == 0x30)
                    xyprintf(14, y - 6, lbl_00119898, itemname[t],
                             itemname[st]);
                else
                    xyprintf(14, y - 6, lbl_001198B8, itemname[t],
                             itemsubname[lbl_00BAC2A8[tt->visible].subtype]);
                break;
            }
            break;
        case 3:
            xyprintf(14, y - 6, lbl_001198D8, itemname[t],
                     enemy_names[it->data.gen.etype], it->data.gen.ai,
                     it->data.gen.strength, it->data.gen.maxenemies);
            break;
        case 7:
            xyprintf(14, y - 6, lbl_001198F4, itemname[t],
                     lbl_00119574[it->action]);
            break;
        case 11:
            xyprintf(14, y - 6, lbl_00119914, itemname[t], it->data.trans.id);
            break;
        case 8:
        case 9:
            xyprintf(14, y - 6, lbl_00119934, itemname[t]);
            break;
        case 10:
            if (it->armor >= 0)
                xyprintf(14, y - 6, lbl_00119954, itemname[t], it->health);
            else
                xyprintf(14, y - 6, lbl_00119974, itemname[t], info->desc);
            break;
        case 12:
            xyprintf(14, y - 6, lbl_00119988, itemname[t], info->subtype);
            break;
        case 13:
            xyprintf(14, y - 6, lbl_001199A8, itemname[t], info->desc,
                     (int)it->data.sound.radius);
            break;
        case -1:
            st = info->subtype;
            if (st < 0)
                st = 0;
            xyprintf(14, y - 6, lbl_001199C8, itemname[t], itemsubname[st]);
            break;
        default:
            st = info->subtype;
            if (st < 0)
                st = 0;
            xyprintf(14, y - 6, lbl_001199E8, itemname[t], itemsubname[st]);
            break;
        }
        break;
    default:
        xyprintf(18, line, lbl_00119A08);
        xyprintf(14, y - 6, lbl_00119A18);
        break;
    }

    xyprintf(1, y - 6, lbl_00119A38, c->mode);
    text_set_color(-1);
}
