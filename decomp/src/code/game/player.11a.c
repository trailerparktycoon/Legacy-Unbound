/* code\game\player.c, 0x67740-0x679A0 (_start_magic). Not matching (28
 * bytes shorter): cl gives num and the colour other registers, and pushes
 * StartMagicFX's arguments in another order. */
#include "game/player.h"
#include "game/effect.h"

extern int randpottype;
extern struct effect Effects[];

int DamageColor(int dmgtype);
int StartMagicFX(float *pos, float amt, float rad, int dmgtype, int owner);
int StartThrowMagicFX(float *pos, float *vel, float weight, float amt, float rad, int dmgtype,
                      int owner, int aud);
int StartShieldFX(float *pos, float amt, float rad, int dmgtype, int owner);
int StartMagicHealFX(float *pos, float size);
void PlaceEffectOnFloor(int idx, float (*mat)[4]);
void AudioPotion(int color, float *pos, int shield);
void SfxSetParent(int sfx, struct mbnode *node);
void MBNodeSetParent(struct mbnode *node, struct mbnode *newparent);

/* A potion's magic: type 0 the blast at pos, 1 a shield on the player, 2 and
 * up thrown from the player's hand. num is the player, or -1 for none. */
void start_magic(int num, float *pos, float rangemod, int dmgtype, int type)
{
    struct player *pp = 0;
    float range;
    float handpos[3];
    float dmgmul = 1.0f;
    float vel[3];
    float speed;
    int color;
    int fx;

    if (num >= 0) {
        pp = &players[num];
        range = rangemod * pp->atts.magic;
        if (num == DamageColor(dmgtype)) {
            range *= 1.1;
            dmgmul = 1.1f;
        }
        if (pp->lv >= 25)
            dmgtype |= 0x800000;
    } else {
        range = rangemod * 20.0;
        dmgmul = 0.8f;
    }
    color = dmgtype & 0xF;
    if (!color) {
        color = randpottype++ % 4 + 1;
        dmgtype |= color;
    }
    dmgtype |= 0x200;
    if (num < 0)
        type = 0;
    if (type >= 2) {
        speed = pp->magic_hold_frames * 1.5 + 5.0;
        handpos[0] = pos[0] + pp->objgrp.worldmat[2][0] * 2;
        handpos[1] = pp->objgrp.worldmat[2][1] * 2 + pos[1] + 4.0;
        handpos[2] = pp->objgrp.worldmat[2][2] * 2 + pos[2];
        vel[0] = pp->objgrp.worldmat[2][0] * 0.707 * speed;
        vel[1] = 0.707f * speed;
        vel[2] = pp->objgrp.worldmat[2][2] * 0.707 * speed;
        StartThrowMagicFX(handpos, vel, 100.0f, dmgmul * 40.0, range * 0.75, dmgtype, num,
                          color + 7);
    } else if (type == 1) {
        fx = StartShieldFX(0, dmgmul * 25.0, range * 0.25, dmgtype, num);
        /* Effects[-1] is only the Xbox's neighbour, so other builds skip it
         * when there is no slot. */
#if !defined(_M_IX86) && !defined(__i386__)
        if (fx >= 0)
#endif
            MBNodeSetParent(Effects[fx].node, pp->objgrp.node);
        AudioPotion(color, pos, 1);
    } else {
        PlaceEffectOnFloor(StartMagicFX(pos, dmgmul * 40.0, range, dmgtype, num), 0);
        if (num >= 0)
            AudioPotion(color, pos, 0);
    }
    if (pp && pp->lv >= 75 && type != 1)
        SfxSetParent(StartMagicHealFX(0, range), pp->objgrp.node);
}
