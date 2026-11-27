/* code\game\bosscam.c, part 2: 0x1E570-0x1E6CE (PointViewDist). The
 * file statics stay external (asm bss) while the rest of the file is asm. */

/* The view window fields PointViewDist reads. */
struct bosscam_view {
    char pad0[0x24];
    float xscale;                            /* 0x24 */
    float yscale;                            /* 0x28 */
    char pad1[0x8];
    float xclip;                             /* 0x34 */
    float yclip;                             /* 0x38 */
    char pad2[0x20];
    float znear;                             /* 0x5C */
};

extern struct bosscam_view *lbl_00B891C4;
extern int pvd_minplane;
extern int pvd_mask;

float PointViewDist(float *pos, float rad)
{
    struct bosscam_view *w = lbl_00B891C4;
    float best = 1e20f;
    float d, xs, ys;
    int flags = 0;
    int side = 0;

    d = pos[2] - w->znear - rad;
    if (d < best) {
        best = d;
        side = 1;
        if (d < 0.0)
            flags |= side;
    }
    xs = w->xscale * pos[2];
    ys = w->yscale * pos[2];
    d = (pos[0] - -xs) * w->xclip - rad;
    if (d < best) {
        best = d;
        side = 0x10;
        if (d < 0.0)
            flags |= side;
    }
    d = (xs - pos[0]) * w->xclip - rad;
    if (d < best) {
        best = d;
        side = 0x20;
        if (d < 0.0)
            flags |= side;
    }
    d = (pos[1] - -ys) * w->yclip - rad;
    if (d < best) {
        best = d;
        side = 0x200;
        if (d < 0.0)
            flags |= side;
    }
    d = (ys - pos[1]) * w->yclip - rad;
    if (d < best) {
        best = d;
        side = 0x100;
        if (d < 0.0)
            flags |= side;
    }
    pvd_minplane = side;
    pvd_mask = flags;
    return best;
}
