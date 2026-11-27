/* code\game\message.c, sixth part: 0x58C60-0x58EC0 (StartFireScroll).
 * Non-matching: the original tests *desc before storing fscrollmask_base
 * and loading MBBlitLastNode, then branches; ours stores first. Same
 * instructions otherwise (compiler version scheduling, docs/matching.md). */
#include "game/message.h"

struct mbnode;

/* char *[4][2]: each scroll type's image and z mask texture names. */
extern char *fscroll_descs[4][2];
extern int last_fscroll_type;
extern struct mbnode *MBBlitLastNode;

void AudioMenuBurn(void);
int MBOX_FindTexture(char *name, void *tex);
struct blitinst *MBNewBlit(struct mbnode *node, int texidx, int x, int y, int width, int height);
void MBBlitSetZ(struct blitinst *blit, float z);
void MBBlitSetFlags(struct blitinst *blit, int mask, int flags);

struct blitinst *StartFireScroll(char *desc, int type, int x, int y, int w, int h, float z,
                                 int mirror)
{
    float imagez, maskz, descz;
    int ofs, sy, sw, sh, tex;
    struct mbnode *node;

    AudioMenuBurn();
    if (fire_zmask[0]) {
        if (mirror == 1)
            return fire_zmask[1];
        return fire_zmask[0];
    }
    if (type < 0) {
        if (++last_fscroll_type >= 4)
            last_fscroll_type = 0;
        type = last_fscroll_type;
    }
    if (z < 1.0)
        z = 1.0f;
    z -= 1.0;
    maskz = z + 0.1875;
    imagez = z + 0.125;
    descz = z + 0.0625;
    ofs = 0;
    sy = y;
    if (sy < 0) {
        ofs = sy + 32;
        sy = 0;
    }
    sh = ofs + h;
    if (mirror == 1)
        sw = w / 2;
    else
        sw = w;
    tex = MBOX_FindTexture(fscroll_descs[type][1], 0) + 1;
    fire_zmask[0] = MBNewBlit(0, tex, x, sy, sw, sh);
    MBBlitSetZ(fire_zmask[0], maskz);
    MBBlitSetFlags(fire_zmask[0], -1, 0x10000);
    if (mirror == 1) {
        fire_zmask[1] = MBNewBlit(0, tex, x + sw, sy, sw, sh);
        MBBlitSetZ(fire_zmask[1], maskz);
        MBBlitSetFlags(fire_zmask[1], -1, 0x10020);
    }
    fscrollmask_base = tex;
    node = MBBlitLastNode;
    if (*desc) {
        tex = MBOX_FindTexture(desc, 0);
        scroll_zmask = MBNewBlit(node, tex, x, y, w, h);
        MBBlitSetZ(scroll_zmask, descz);
        MBBlitSetFlags(scroll_zmask, -1, 0x10000);
    }
    tex = MBOX_FindTexture(fscroll_descs[type][0], 0) + 1;
    fire_image[0] = MBNewBlit(node, tex, x, sy, sw, sh);
    MBBlitSetZ(fire_image[0], imagez);
    if (mirror == 1) {
        fire_image[1] = MBNewBlit(node, tex, x + sw, sy, sw, sh);
        MBBlitSetZ(fire_image[1], imagez);
        MBBlitSetFlags(fire_image[1], -1, 0x20);
    }
    fscroll_base = tex;
    fscroll_vb = 0;
    if (mirror == 1)
        return fire_zmask[1];
    return fire_zmask[0];
}
