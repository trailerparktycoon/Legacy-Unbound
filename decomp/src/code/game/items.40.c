/* code\game\items.c, 0x500C0-0x50C10 (GrabPowerup). */
#include <string.h>
#include "game/items.h"
#include "shared/player.h"
#include "shared/mb_node.h"

extern int lbl_00BD4C00;                 /* CurWorld */
extern int lbl_00BD4BBC;                 /* most keys a player holds */
extern int lbl_00BD4B9C;                 /* most potions a player holds */
extern int lbl_00BCD840;
extern struct item *lbl_00BD48DC;       /* RuneItem (game/gamemain_hud.h): a pointer, so 64-bit builds clear all of it */
extern int WorldHasGates;
extern float WaveTimer;
extern int WaveComplete;
extern struct mbnode *lbl_00BD492C;      /* item parent node */

/* Text in asm .rdata: the secret coin message, and the food descs. */
extern char lbl_0011E998[];
extern char lbl_0011E9A4[];
extern char lbl_0011E9AC[];
extern char lbl_0011E9B8[];
extern char lbl_0011E9C0[];

int NewHelp(int num, int pnum, float *pos);
void add_got_it(int pnum, int type, int amt);
void PlayerGiveGold(int pnum, int amt);
void AudioPickupGold(int pnum, int amt);
int PlayersGiveSecretCoin(void);
int AudioSecretChar(void);
int FindScrollMessageList(int sidx, char *desc);
void ScrollMessageBox(int pmask, int msg, int idx, int sidx);
void AudioPlayerStolen(int thief, int pnum);
void AudioKey(int pnum);
void AudioPickup(int pnum);
int damage_player(int pnum, float damage, int show, unsigned int flags, float *dir);
int heal_player(struct player *pp, float amt);
void AudioPlayerPoison(int pnum);
void AudioPlayerEatSFX(int pnum, int type);
void PlayerAddPowerup(struct player *pp, int type, float value, int properties, float duration);
void AudioPickupSpecial(int pnum, int type, unsigned int properties);
int PlayerHasRune(int pidx, int runeidx);
void PlayerGiveRune(int pidx, int runeidx);
void AudioPickupRune(int pnum);
void StartGemFX(float *pos, int n);
void AudioNumRunesFound(int n);
void PlayerGiveLegendItem(int pnum, int idx);
void PlayerGiveCrystal(int pnum, int idx);
void PlayerGiveGargItem(int pnum, int idx);
void MBNodeSetParent(struct mbnode *node, struct mbnode *newparent);
void UpdateObjWorldMat(struct OBJGRP *obj);

#define CurWorld lbl_00BD4C00
#define MaxKeys lbl_00BD4BBC
#define MaxPotions lbl_00BD4B9C

void GrabPowerup(struct player *pp, struct item *item)
{
    int got = 0;
    struct iteminfo_row *info;
    struct item *cont;
    unsigned int props;
    int help;
    int t;
    int i;

    if (!item)
        return;
    info = ITEMINFO(item);
    if (!info || !pp)
        return;
    switch (info->subtype) {
    case 1: {
        int gold = item->data.powerup.value;

        PlayerGiveGold(pp->index, gold);
        pp->save.stats[pp->alttype].gold_found += gold;
    }
        AudioPickupGold(pp->index, item->data.powerup.value);
        add_got_it(pp->index, info->subtype, item->data.powerup.value);
        got = 1;
        pp->specialaction = 1;
        if (CurWorld == 12) {
            if (PlayersGiveSecretCoin()) {
                int snd = AudioSecretChar();
                int msg = FindScrollMessageList(0, lbl_0011E998);

                ScrollMessageBox(-1, msg, 0, snd);
                WaveTimer = 1.0f;
                WaveComplete = 1;
            }
        } else if (item->data.powerup.value >= 25) {
            NewHelp(0x11, pp->index, pp->objgrp.attn_pos);
            if (item->opener >= 0 && item->opener != pp->index)
                AudioPlayerStolen(item->opener, pp->index);
        }
        break;
    case 2:
        if (pp->keys + item->data.powerup.value <= MaxKeys) {
            if (WorldHasGates)
                NewHelp(8, pp->index, pp->objgrp.attn_pos);
            else
                NewHelp(2, pp->index, pp->objgrp.attn_pos);
            pp->keys += item->data.powerup.value;
            if (item->opener >= 0 && item->opener != pp->index)
                AudioPlayerStolen(item->opener, pp->index);
            AudioKey(pp->index);
            add_got_it(pp->index, info->subtype, item->data.powerup.value);
            got = 1;
            pp->specialaction = 1;
        } else if (pp->keys < MaxKeys) {
            int dt = MaxKeys - pp->keys;

            if (WorldHasGates)
                NewHelp(8, pp->index, pp->objgrp.attn_pos);
            else
                NewHelp(2, pp->index, pp->objgrp.attn_pos);
            pp->keys += dt;
            item->data.powerup.value -= dt;
            AudioKey(pp->index);
            add_got_it(pp->index, info->subtype, item->data.powerup.value);
            pp->specialaction = 1;
        } else {
            NewHelp(4, pp->index, pp->objgrp.attn_pos);
        }
        break;
    case 4:
        if (pp->numpotions < MaxPotions) {
            int magic = info->magic;

            for (i = 0; i < item->data.powerup.value; i++) {
                if (pp->numpotions >= MaxPotions)
                    break;
                pp->potion_type[pp->numpotions] = magic;
                pp->numpotions++;
            }
            if (NewHelp(7, pp->index, pp->objgrp.attn_pos) < 0 &&
                NewHelp(0x5E, pp->index, pp->objgrp.attn_pos) < 0)
                NewHelp(0x5F, pp->index, pp->objgrp.attn_pos);
            if (item->opener >= 0 && item->opener != pp->index)
                AudioPlayerStolen(item->opener, pp->index);
            AudioPickup(pp->index);
            add_got_it(pp->index, info->subtype, 0);
            got = 1;
            pp->specialaction = 1;
        } else {
            NewHelp(3, pp->index, pp->objgrp.attn_pos);
        }
        break;
    case 3: {
        float dhealth = item->data.powerup.value;

        if ((pp->atts.special & 0x400) && !strcmp(info->desc, lbl_0011E9A4))
            dhealth = -100.0f;
        else if (dhealth >= 0.0f) {
            if (!heal_player(pp, dhealth)) {
                NewHelp(0x85, pp->index, pp->objgrp.attn_pos);
                break;
            }
            goto healed;
        }
        damage_player(pp->index, -dhealth, 0, 0x800, 0);
    healed:
        if (item->data.powerup.value >= 100)
            NewHelp(0xF, pp->index, pp->objgrp.attn_pos);
        else if (item->data.powerup.value >= 50)
            NewHelp(0x10, pp->index, pp->objgrp.attn_pos);
        else if (item->data.powerup.value < 0)
            NewHelp(0x1C, pp->index, pp->objgrp.attn_pos);
        if (item->opener >= 0 && item->opener != pp->index)
            AudioPlayerStolen(item->opener, pp->index);
        add_got_it(pp->index, info->subtype, (int)dhealth);
        if (dhealth < 0.0) {
            pp->specialaction = 3;
            AudioPlayerPoison(pp->index);
            got = 1;
        } else {
            int sfx = 0;

            pp->specialaction = 1;
            if (!strcmp(info->desc, lbl_0011E9AC))
                sfx = 3;
            else if (!strcmp(info->desc, lbl_0011E9B8))
                sfx = 1;
            else if (!strcmp(info->desc, lbl_0011E9C0))
                sfx = 2;
            AudioPlayerEatSFX(pp->index, sfx);
            got = 1;
        }
        break;
    }
    case 5:
    case 6:
    case 7:
    case 8:
    case 9:
        props = item->data.powerup.properties;
        if (info->subtype == 9 && (props & 0xF000) && (pp->atts.special & 0xF000))
            break;
        PlayerAddPowerup(pp, info->subtype, item->data.powerup.value, props,
                         item->data.powerup.duration);
        got = 1;
        help = 0;
        switch (info->subtype) {
        case 5:
            t = props & 0xF;
            if (props & 0x80000)
                help = 0x25;
            else if (props & 0x400000)
                help = 0x2F;
            else if (props & 0x200000)
                help = 0x26;
            else if (props & 0x100000)
                help = 0x30;
            else if (props & 0x10000000)
                help = 0x56;
            else if (props & 0x20000000)
                help = 0x57;
            else if (t == 1)
                help = 0x28;
            else if (t == 2)
                help = 0x29;
            else if (t == 3)
                help = 0x2A;
            else if (t == 4)
                help = 0x2B;
            break;
        case 6:
            if (props & 0x100000)
                help = 0x36;
            else if (props & 0x10000)
                help = 0x23;
            else if (props & 0x80000)
                help = 0x31;
            else if (props & 0x20000)
                help = 0x34;
            else if (props & 0x200000)
                help = 0x5B;
            else if (props & 0x400000)
                help = 0x5C;
            else if (props & 0x2000)
                help = 0x84;
            break;
        case 7:
            help = 0x20;
            break;
        case 8:
            help = 0x21;
            break;
        case 9:
            if (props & 4)
                help = 0x24;
            else if (props & 2)
                help = 0x27;
            else if (props & 8)
                help = 0x33;
            else if (props & 1)
                help = 0x35;
            else if (props & 0x10)
                help = 0x51;
            else if (props & 0x20)
                help = 0x52;
            else if (props & 0x40)
                help = 0x53;
            else if (props & 0x80)
                help = 0x54;
            else if (props & 0x100)
                help = 0x58;
            else if (props & 0x200)
                help = 0x59;
            else if (props & 0x400)
                help = 0x5D;
            else if (props & 0x2000)
                help = 0x62;
            else if (props & 0x1000)
                help = 0x63;
            else if (props & 0x8000)
                help = 0x64;
            else if (props & 0x4000)
                help = 0x64;
            else if (props & 0x80000)
                help = 0x71;
            else if (props & 0x100000)
                help = 0x94;
            else if (props & 0x200000)
                help = 0x95;
            else if (props & 0x400000)
                help = 0x96;
            break;
        }
        if (help)
            NewHelp(help, pp->index, pp->objgrp.attn_pos);
        AudioPickupSpecial(pp->index, info->subtype, props);
        add_got_it(pp->index, info->subtype, 0);
        pp->specialaction = got;
        break;
    case 10:
        if (PlayerHasRune(pp->index, info->value)) {
            NewHelp(0x5A, pp->index, pp->objgrp.attn_pos);
            got = 0;
            break;
        }
        for (i = 0; i < 4; i++)
            PlayerGiveRune(i, ITEMINFO(item)->value);
        AudioPickupRune(pp->index);
        add_got_it(pp->index, info->subtype, item->data.powerup.value);
        lbl_00BCD840 = 300;
        StartGemFX(item->objgrp.worldmat[3], 0x400);
        lbl_00BD48DC = 0;
        {
            unsigned int runes = 0;
            int n = 0;

            for (i = 0; i < 4; i++) {
                if (players[i].state)
                    runes |= players[i].runes;
            }
            for (i = 0; i < 13; i++) {
                if (runes & (1 << i))
                    n++;
            }
            AudioNumRunesFound(n);
        }
        got = 1;
        break;
    case 13:
        NewHelp(item->data.powerup.value + 0x71, pp->index, pp->objgrp.attn_pos);
        PlayerGiveLegendItem(pp->index, item->data.powerup.value);
        AudioPickup(pp->index);
        add_got_it(pp->index, info->subtype, item->data.powerup.value);
        got = 1;
        break;
    case 14:
        ScrollMessageBox(1 << pp->index, -1, item->data.powerup.value - 1, -1);
        got = 1;
        break;
    case 15: {
        int idx = item->data.powerup.value;

        got = 1;
        StartGemFX(item->objgrp.worldmat[3], idx);
        PlayerGiveCrystal(-1, idx);
        AudioPickup(pp->index);
        add_got_it(pp->index, info->subtype, idx);
        break;
    }
    case 16:
        PlayerGiveGargItem(-1, item->data.powerup.value);
        AudioPickup(pp->index);
        add_got_it(pp->index, info->subtype, item->data.powerup.value);
        got = 1;
        StartGemFX(item->objgrp.worldmat[3], 0x100);
        break;
    }
    t = item->opener == -1 ? 8 : 15;
    if (got) {
        if (t < 0)
            item->activetime = 16;
        else
            item->activetime = t;
        item->active |= 0x100;
        if (item->data.powerup.container) {
            if (item->objgrp.node->parent != lbl_00BD492C) {
                MBNodeSetParent(item->objgrp.node, lbl_00BD492C);
                UpdateObjWorldMat(&item->objgrp);
            }
            cont = item->data.powerup.container;
            cont->active |= 0x100;
            if (t < 0)
                cont->activetime = 16;
            else
                cont->activetime = t;
        }
    }
}
