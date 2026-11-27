/* code\game\sfx.c: 0x7B8C0-0x7BB00 (_SuicideExplosion), on game/effect.h's
 * struct effect. Not matching yet (written for 64-bit builds first). */
#include "sfx_24_whole.h"
#include "game/gamemain.h"

extern float light_color[];

int StartFXMissile(int type, float *pos, float *dir, float maxlen, int flags,
                   short hit, int hita, int hitb);
void ScaleFX(int idx, float x, float y, float z);
void SfxSetLight(int idx, float light, float *v);

int SuicideExplosion(float *pos, float damage)
{
    struct fxhdr *h = &EffectHeaders[80];
    struct effect *e;
    int fx;
    int i;

    if (CurWorld != 11 && CurWorld != 7) {
        fx = StartFXSub(0x16, pos, 0, 0x29, 0x880);
        if (fx < 0)
            return -1;
        e = &Effects[fx];
        e->hit_audio = 4;
        e->damage = damage;
        e->damagetype = 0x421;
        e->damageradius = 6.0f;
        e->damagedelay = 0;
        e->owner = 0;
        ScaleFX(fx, 1.0f, 1.0f, 1.0f);
        ScaleFX(StartFXMissile(0x1c, pos, 0, 0, 0, 0, 0, 0), 1.2f, 1.2f, 1.2f);
        SfxSetLight(fx, 20.0f, light_color);
    } else {
        fx = StartFXMissile(0x19, pos, 0, 0, 0x2b, 0, 4, 0);
        if (fx >= 0) {
            e = &Effects[fx];
            e->damage = damage;
            e->damagetype = 0x800;
            e->damageradius = 7.5f;
            e->damagedelay = 0;
            e->owner = 0;
        }
        e = &Effects[fx];
        /* The Xbox reads Effects[-1] here when there is no slot; other
         * builds stop instead. */
#if !defined(_M_IX86) && !defined(__i386__)
        if (fx < 0)
            return fx;
#endif
        e->node->mat[3][1] -= 1.0;
        if (fx >= 0) {
            e->flags |= 0x4000;
            e->fxmorph = 0x1a;
            e->fxmorph2 = 0x1b;
            e->morphtime = 2.0f;
        }
        if (e->node) {
            MBTreeSetFlags(e->node, 8, 0);
            e->node->scale[0] = 2.5f;
            e->node->scale[1] = 1.0f;
            e->node->scale[2] = 2.5f;
        }
    }
    if (h->hdr) {
        i = StartFXTree(h->hdr, pos, 0, 0, 0x800);
        if (i >= 0) {
            e = &Effects[i];
            MBTreeSetZMod(e->node, h->zmod, 1);
            MBTreeSetAlpha(e->node, h->alpha, 1);
            e->type = 0x50;
            e->weight = 0;
            e->colrad = 0;
            e->fxhit = 0;
            e->hit_audio = 0;
            e->wall_sound = 0;
            e->fxfade = 0.5f;
        }
    }
    return fx;
}
