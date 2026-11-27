/* code\game\gamemain.c: UpdateCompass (0x47F20-0x47FA0), a non-matching unit
 * (nonmatching.txt): the original stores CompassScale from one register
 * three times, cl reloads it or reorders the stores (docs/matching.md). */
#include "game/gamemain.h"
#include "shared/mb_node.h"
#include "mb/mb_window.h"
#include "shared/gdl_int.h"
#include "game/memcard.h"

extern struct mbnode *Compass;
extern short CompassPos[2];
extern float CompassScale;
extern float CompassZ;
extern int CompassAlpha;
extern int optmenu_active;
extern window *lbl_00B891C4;             /* the current window */
#define lbl_00BCDC38 (GamePrefs.compass) /* GamePrefs.compass (0xBCDC38): compass shown */

void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBTreeSetAlpha(struct mbnode *node, int alpha, int subtree);
void MBWindowTo3D(short *screen, float (*mat)[4], float zdist, float *point);

void UpdateCompass(void)
{
    if (!Compass)
        return;
    if (!optmenu_active && lbl_00BCDC38) {
        MBTreeClearFlags(Compass, 1, 0);
        MBWindowTo3D(CompassPos, lbl_00B891C4->worldcammat, CompassZ, Compass->mat[3]);
#if GDL_PTR32
        {
            /* The original copies the scale as a 4-byte word; so does this,
             * which keeps the unit inside its range. */
            struct mbnode *c = Compass;
            int sc = *(int *)&CompassScale;
            int alpha = CompassAlpha;

            *(int *)&c->scale[0] = sc;
            *(int *)&c->scale[1] = sc;
            *(int *)&c->scale[2] = sc;
            MBTreeSetAlpha(c, alpha, 0);
        }
#else
        Compass->scale[0] = Compass->scale[1] = Compass->scale[2] = CompassScale;
        MBTreeSetAlpha(Compass, CompassAlpha, 0);
#endif
    } else {
        MBTreeSetFlags(Compass, 1, 0);
    }
}
