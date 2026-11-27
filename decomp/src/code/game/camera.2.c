/* code\game\camera.c, second part: CopyCam. */

void CopyMat4(float (*src)[4], float (*dst)[4]);

#if defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ > 4
/* 64-bit builds: struct CAMERA's pointer fields are 8 bytes and move what
 * follows them, so the same fields by name. */
#include "game/camera.h"

#define CP3(f) (c2->f[0] = c1->f[0], c2->f[1] = c1->f[1], c2->f[2] = c1->f[2])

void CopyCam(struct CAMERA *c1, struct CAMERA *c2)
{
    CopyMat4(c1->mat, c2->mat);
    CP3(wpos);
    CP3(old_wpos);
    CP3(vel);
    CP3(avel);
    CP3(pyr);
    CP3(pyr_delta);
    c2->unvib = c1->unvib;
    c2->radius = c1->radius;
    c2->trans_mode = c1->trans_mode;
    c2->timer = c1->timer;
    c2->mode = c1->mode;
    c2->flags = c1->flags;
    c2->value = c1->value;
    c2->num1 = c1->num1;
    c2->num2 = c1->num2;
    c2->num3 = c1->num3;
    c2->c_mode = c1->c_mode;
    c2->pc_mode = c1->pc_mode;
    c2->camobj = c1->camobj;
    c2->a_mode = c1->a_mode;
    c2->pa_mode = c1->pa_mode;
    c2->pn = c1->pn;
    c2->en = c1->en;
    c2->gn = c1->gn;
    c2->mn = c1->mn;
    c2->ln = c1->ln;
    c2->cn = c1->cn;
    c2->attnobj = c1->attnobj;
    CP3(offset);
    CP3(attn);
    CP3(old_attn);
    CP3(delta);
    CP3(attn_dest);
    CP3(attn_dest_no_offset);
    CP3(cam_dest);
}
#else
/* camera slot (0x18C bytes); only the words CopyCam moves are indexed */
struct camcopy {
    int w[0x63];
};

void CopyCam(struct camcopy *c1, struct camcopy *c2)
{
    CopyMat4((float (*)[4])((char *)c1 + 4), (float (*)[4])((char *)c2 + 4));
    c2->w[0x64 / 4] = c1->w[0x64 / 4];
    c2->w[0x68 / 4] = c1->w[0x68 / 4];
    c2->w[0x6c / 4] = c1->w[0x6c / 4];
    c2->w[0x74 / 4] = c1->w[0x74 / 4];
    c2->w[0x78 / 4] = c1->w[0x78 / 4];
    c2->w[0x7c / 4] = c1->w[0x7c / 4];
    c2->w[0x84 / 4] = c1->w[0x84 / 4];
    c2->w[0x88 / 4] = c1->w[0x88 / 4];
    c2->w[0x8c / 4] = c1->w[0x8c / 4];
    c2->w[0x94 / 4] = c1->w[0x94 / 4];
    c2->w[0x98 / 4] = c1->w[0x98 / 4];
    c2->w[0x9c / 4] = c1->w[0x9c / 4];
    c2->w[0xa4 / 4] = c1->w[0xa4 / 4];
    c2->w[0xa8 / 4] = c1->w[0xa8 / 4];
    c2->w[0xac / 4] = c1->w[0xac / 4];
    c2->w[0xb4 / 4] = c1->w[0xb4 / 4];
    c2->w[0xb8 / 4] = c1->w[0xb8 / 4];
    c2->w[0xbc / 4] = c1->w[0xbc / 4];
    c2->w[0xd8 / 4] = c1->w[0xd8 / 4];
    c2->w[0xc4 / 4] = c1->w[0xc4 / 4];
    c2->w[0xc8 / 4] = c1->w[0xc8 / 4];
    c2->w[0xcc / 4] = c1->w[0xcc / 4];
    c2->w[0xd0 / 4] = c1->w[0xd0 / 4];
    c2->w[0xd4 / 4] = c1->w[0xd4 / 4];
    c2->w[0xdc / 4] = c1->w[0xdc / 4];
    c2->w[0xe0 / 4] = c1->w[0xe0 / 4];
    c2->w[0xe4 / 4] = c1->w[0xe4 / 4];
    c2->w[0xe8 / 4] = c1->w[0xe8 / 4];
    c2->w[0xec / 4] = c1->w[0xec / 4];
    c2->w[0xf0 / 4] = c1->w[0xf0 / 4];
    c2->w[0xf4 / 4] = c1->w[0xf4 / 4];
    c2->w[0xf8 / 4] = c1->w[0xf8 / 4];
    c2->w[0xfc / 4] = c1->w[0xfc / 4];
    c2->w[0x100 / 4] = c1->w[0x100 / 4];
    c2->w[0x104 / 4] = c1->w[0x104 / 4];
    c2->w[0x108 / 4] = c1->w[0x108 / 4];
    c2->w[0x10c / 4] = c1->w[0x10c / 4];
    c2->w[0x110 / 4] = c1->w[0x110 / 4];
    c2->w[0x114 / 4] = c1->w[0x114 / 4];
    c2->w[0x118 / 4] = c1->w[0x118 / 4];
    c2->w[0x11c / 4] = c1->w[0x11c / 4];
    c2->w[0x120 / 4] = c1->w[0x120 / 4];
    c2->w[0x124 / 4] = c1->w[0x124 / 4];
    c2->w[0x12c / 4] = c1->w[0x12c / 4];
    c2->w[0x130 / 4] = c1->w[0x130 / 4];
    c2->w[0x134 / 4] = c1->w[0x134 / 4];
    c2->w[0x13c / 4] = c1->w[0x13c / 4];
    c2->w[0x140 / 4] = c1->w[0x140 / 4];
    c2->w[0x144 / 4] = c1->w[0x144 / 4];
    c2->w[0x14c / 4] = c1->w[0x14c / 4];
    c2->w[0x150 / 4] = c1->w[0x150 / 4];
    c2->w[0x154 / 4] = c1->w[0x154 / 4];
    c2->w[0x15c / 4] = c1->w[0x15c / 4];
    c2->w[0x160 / 4] = c1->w[0x160 / 4];
    c2->w[0x164 / 4] = c1->w[0x164 / 4];
    c2->w[0x16c / 4] = c1->w[0x16c / 4];
    c2->w[0x170 / 4] = c1->w[0x170 / 4];
    c2->w[0x174 / 4] = c1->w[0x174 / 4];
    c2->w[0x17c / 4] = c1->w[0x17c / 4];
    c2->w[0x180 / 4] = c1->w[0x180 / 4];
    c2->w[0x184 / 4] = c1->w[0x184 / 4];
}
#endif

/* ChangeWindow: camera.2b.c */
