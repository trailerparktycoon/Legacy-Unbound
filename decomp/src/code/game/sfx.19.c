/* code\game\sfx.c: _StartFamiliarFireBall (0x7B460-0x7B560).
 * Matches with fx declared before vel and the damage store before the
 * damagetype one (the other orders reuse ecx for the damage argument). */
#include "shared/player.h"

struct atreeheader;

/* Effects[] entry. */
#include "game/effect.h"

extern struct effect Effects[];
extern struct atreeheader *lbl_00BEB220[5];
extern int fam_dmg_type[5];
extern float light_color[];
extern int pclr_idx[4];

int StartFXTree(struct atreeheader *hdr, float *pos, float maxlen, int flags,
                int mbflags);
void SfxSetPhysics(int idx, float *dir, float *vel, float size, float speed);
void SfxSetLight(int idx, float light, float *v);

int StartFamiliarFireBall(int type, int plyr, float *pos, float *dir,
                          float speed, float damage, float size)
{
    int fx;
    float vel[3];
    struct effect *e;
    int dmgtype;

    fx = StartFXTree(lbl_00BEB220[type], pos, 3.0f, 0x101000E, 0x880);
    if (fx < 0)
        return -1;
    vel[0] = speed * dir[0];
    vel[1] = speed * dir[1];
    vel[2] = speed * dir[2];
    SfxSetPhysics(fx, vel, 0, size, 1.0f);
    dmgtype = fam_dmg_type[type];
    e = &Effects[fx];
    if ((dmgtype & 0xF) >= 5)
        dmgtype &= ~0xC;
    e->damage = damage;
    e->damagetype = dmgtype;
    e->owner = plyr + 1;
    e->damageradius = 0;
    e->damagedelay = 0;
    SfxSetLight(type, 3.0f, &light_color[pclr_idx[players[plyr].plyr_color] * 3]);
    return fx;
}
