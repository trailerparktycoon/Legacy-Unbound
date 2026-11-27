/* code\game\sfx.c, ninth part: 0x7A4C0-0x7A670 (_DmgFxAdd). */
#include "game/sfx.h"

struct fxnode {
    float mat[4][4];
    float scale[3];             /* 0x40 */
};

extern char lbl_0012781C[];
extern char lbl_00127824[];
extern char lbl_0012782C[];
extern char lbl_00127834[];

double acos(double x);
int Round(float x);
void YawMat3(float angle, float (*uv)[4]);
struct fxnode *MBOX_NewObject(char *name, float (*mat)[4], struct fxnode *parent,
                              unsigned int flags);

void DmgFxAdd(int idx)
{
    struct effect *e = &Effects[idx];
    struct fxnode *node;
    float sc, ang;
    double deg;
    int n;

    if ((e->flags & 0x20) && e->size > -1.0) {
        deg = acos(e->size) * 180.0;
        deg = deg * (1.0 / 3.141592654);
        n = Round(deg * 0.06666666666666667) << 1;
        sc = e->speed * 0.01;
        if (n & 1) {
            ang = (3.141592654 / 12.0);
            e->dmgnode = MBOX_NewObject(lbl_0012781C, 0, e->node, 0x401808);
            n--;
        } else {
            ang = (3.141592654 / 24.0);
            e->dmgnode = MBOX_NewObject(0, 0, e->node, 0x401808);
        }
        e->dmgnode->scale[0] = sc;
        e->dmgnode->scale[1] = sc * 0.5;
        e->dmgnode->scale[2] = sc;
        while (n) {
            YawMat3(ang, MBOX_NewObject(lbl_00127824, 0, e->dmgnode, 0x401808)->mat);
            YawMat3(-ang, MBOX_NewObject(lbl_0012782C, 0, e->dmgnode, 0x401808)->mat);
            ang += 3.141592654 / 12.0;
            n -= 2;
        }
    } else {
        if (e->flags & 0x20)
            sc = 0.0001f;
        else
            sc = e->speed * 0.01;
        node = MBOX_NewObject(lbl_00127834, 0, e->node, 0x401808);
        node->scale[0] = sc;
        node->scale[1] = sc;
        node->scale[2] = sc;
        e->dmgnode = node;
    }
}
