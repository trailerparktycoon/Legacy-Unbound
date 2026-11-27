/* code\game\shop.c from player_has_powerup to shop_setup (0x7EAE0-0x804F3),
 * the source for shop.c to shop_3.c: each unit includes it and cc.py keeps
 * only the functions in its range. The shopping statics take register
 * arguments (player_has_powerup: player in eax, the type in edi, the flags
 * in esi; item_is_powerup: the item in eax; player_can_buy_item: player in
 * eax, the item in ecx), which cl gives them only with their callers in the
 * translation unit, so write_shop_menu, do_shopping and shop_setup are here
 * as drafts that make the same calls (still asm, docs/matching.md, Parked).
 * symbols_manual.txt names the statics by their C names, so objfix drops
 * the copies outside each unit, and statics.txt exports the ones that land
 * for their asm callers. */
#ifndef SHOP_ALL_H
#define SHOP_ALL_H
#include "shared/gdl_static.h"
#include "game/btext.h"
#include "shared/player.h"
#include "shared/playercontrol.h"
#include "shared/gauntworld.h"

/* struct shop_item, one entry of the shop's item table (PDB layout). */
struct shop_item {
    char blit[0x20];            /* 0x00 */
    char desc[0x20];            /* 0x20 */
    float scale;                /* 0x40 */
    int type;                   /* 0x44 */
    int price;                  /* 0x48 */
    int amount;                 /* 0x4C */
}; /* 0x50 */

/* For each shop item type, the powerup type and flags it gives (0 for an
 * item that is no powerup): powerup_item_attrib_masks (.data, unnamed). */
struct pup_mask {
    int type;
    int flags;
};
#define powerup_item_attrib_masks lbl_00127988
extern struct pup_mask powerup_item_attrib_masks[];

/* Communal globals, unnamed (their PDB names, at the -0x63460 delta of
 * player_shop_states). MaxKeysPerPlayer and MaxPotionsPerPlayer are the
 * likely names of the two limits. */
#define shop_itemtab lbl_00BADB50
#define ITEMTAB_NUM lbl_00BADAE0
#define skip_shop lbl_00BACAC0
#define skipitem_flag lbl_00BACAE0
#define shopitem_ypos lbl_00BADB60
#define shop_item_blits lbl_00BADF60
#define shop_misc_blits lbl_00BACA60
#define MaxKeysPerPlayer lbl_00BD4BBC
#define MaxPotionsPerPlayer lbl_00BD4B9C
extern struct shop_item *shop_itemtab;
extern int ITEMTAB_NUM;
extern int skip_shop;
extern int skipitem_flag[4][64];
extern int shopitem_ypos[4][64];
extern struct blitinst *shop_item_blits[4][64];
extern struct blitinst *shop_misc_blits[4][6];
extern int MaxKeysPerPlayer;
extern int MaxPotionsPerPlayer;

extern int player_shop_states[4][192];
extern int last_available[4];
extern int shop_minprice;
extern int game_mode;
extern int paused;
extern int auto_exit_timer;
extern int auto_exit_flag;
extern int skip_wave;
extern int shop_did_setup;
extern int shop_from_menu;

/* The menu window and panel layout (.data, unnamed; PDB names at the
 * +0x5A4F8 delta of powerup_item_attrib_masks). */
struct SHOP_MISC {
    char *blit;
    int xoff;
    int yoff;
    int zoff;
};
#define shop_lx lbl_00127900
#define shop_cx lbl_00127910
#define shop_rx lbl_00127920
#define pcol lbl_00127940
#define shop_dim_dy lbl_00127BBC
#define shop_topy lbl_00127BC0
#define shop_boty lbl_00127BC4
extern struct SHOP_MISC shop_misctab[6];
extern int shop_lx[4];
extern int shop_cx[4];
extern int shop_rx[4];
extern char *pcol[4];
extern int shop_dim_dy;
extern int shop_topy;
extern int shop_boty;
/* Communal: shop_bg is named (symbols_manual.txt), highlight_timer not. */
#define highlight_timer lbl_00BAE360
extern struct blitinst *shop_bg[4][5];
extern int highlight_timer[4][64];

extern int scroll_flag[4];
extern int top_y[4];
extern int cursor_y[4];
extern int curfreeze[4];
extern int buyvoice;
extern unsigned int vb_elapsed;

extern char lbl_00127BC8[];         /* "B:%d" */
extern char lbl_00127BD0[];         /* "S:%d" */
extern char lbl_00127BD8[];         /* "MORE_UP" */
extern char lbl_00127BE0[];         /* "MORE_DOWN" */
extern char lbl_00127BEC[];         /* "Shop" */
extern char lbl_00127BF4[];         /* "S1_PLYR%d" */
extern char lbl_00127C00[];         /* "S2_PLYR%d" */
extern char lbl_00127C0C[];         /* "S1_BORDER" */
extern char lbl_00127C18[];         /* "S2_BORDER" */
extern char lbl_00127C24[];         /* "SHOP_TOP_%s" */

struct FontMessage;
int sprintf(char *buf, const char *fmt, ...);
int new_ctrl(int mask, int hc);
int new_up(int hc);
int new_down(int hc);
int new_menu_back(int hc);
void AudioClick2(int player, int num);
void AudioBuzzer(void);
void AudioPickup(int player);
int RandInt(int max);
void PlayerIncFight(struct player *pp, int n);
void PlayerIncArmor(struct player *pp, int n);
void PlayerIncMagic(struct player *pp, int n);
void PlayerIncSpeed(struct player *pp, int n);
void PlayerAddPowerup(struct player *pp, int type, float value, int properties, float duration);
void PlayerProcessPowerups(struct player *pp);
void heal_player(struct player *pp, float amt);
#include "game/fontmsg.h"
int DrawTextMLines(int x, int y, int font, int color, float scale, char *str);
void DrawGlowText(int x, int y, float scale, char *text);
int DrawGlowTextMLines(int x, int y, float scale, char *text);
unsigned int MBSetFontAlpha(unsigned int alpha);
int MBOX_FindTexture(char *name, struct TEXDEF **tex);
void MBNewTempBlit(int texidx, int x, int y, int w, int h);
struct blitinst *MBOX_NewBlit(char *name, int x, int y);
struct blitinst *MBOX_NewBlitSized(char *name, int x, int y, int w, int h);
void MBBlitGetPos(struct blitinst *blit, int *xp, int *yp, float *zp);
void MBBlitSetY(struct blitinst *blit, int y);
void MBBlitSetZ(struct blitinst *blit, float z);
void MBBlitSetPos(struct blitinst *blit, int x, int y, float z);
void MBBlitSetHide(struct blitinst *blit, int hide);
void MBBlitSetAlpha(struct blitinst *blit, unsigned int alpha);
void MBBlitSetFlags(struct blitinst *blit, unsigned int mask, unsigned int add);
void MBBlitSetColor4(struct blitinst *blit, unsigned int c0, unsigned int c1,
                     unsigned int c2, unsigned int c3);
void LoadTowerAndSelect(void);
void WritePlayerInfo(int num);
void MBBlitSetSize(struct blitinst *blit, int width, int height);
void MBBlitSetCrop(struct blitinst *blit, float left, float right, float top, float bot);
void LoadWorldData(int wave);
int SelectLoadDone(void);
void TransitionBlitHide(void);
void LoadPlyrData(int index, int alttype, int doresolve);
void AudioCursorSelect(void);
void init_inventory_panel(int plr);
int draw_inventory_panel(int plr);
void end_inventory_panel(int plr);
void remove_inventory_panel(int plr);
void AudioTowerFX(int n);
void DoAudioTallySFX(int flag);
int LoadTowerDone(void);
int AudioStillPlaying(int dtime);
void ShopMusicEnd(void);
int ExpToLevel(int exp);

/* The piles: per player, three of gold, kills and experience. */
extern int pile_cury[4][3];
extern int pile_maxy[4][3];
extern int pile_type[4][3];
extern int pile_val[4][3];
#define pile_descs lbl_00127968
#define pile_ypos lbl_00127974
#define PILE_TOPY lbl_00127C30
#define PILE_BOTY lbl_00127C34
#define PILE_MINY lbl_00127C38
extern char *pile_descs[3];
extern int pile_ypos[4];
extern int PILE_TOPY;
extern int PILE_BOTY;
extern int PILE_MINY;
extern char lbl_00127C3C[];         /* "%s: %d" */
extern char lbl_00127C44[];         /* " Continue" */
extern char lbl_00127C50[];         /* "Stats" */
extern char lbl_00127DD4[];         /* "Loading..." */
extern char lbl_00127DE0[];         /* "Loading..." */
extern int lbl_00BD4BA0;
extern int lbl_00BD4BAC;
extern int lbl_00BCDEE4;
extern int TowerWave;
extern int button_x_tex;
extern struct level_data *level_data;

extern char lbl_00127B88[];         /* "shop.wad" */
extern char lbl_00127B94[];         /* "shpdata" */

char MBSetupWad(struct WAD *wad, void *base);
void *MBGetFromWad(struct WAD *wad, unsigned int tag, int *length);
float player_max_health(struct player *pp);
int MBBlitGetTex(struct blitinst *blit);
struct blitinst *MBRemoveBlit(struct blitinst *blit);
void TowerSetStartPos(void);
void PlayersRestoreHealth(void);
void BGMusicStop(void);
void AudioStopAll(void);
void AudioReset(int all);
void AudioEndGame(void);
void ShopMusicStart(void);
void InitErrors(int a, int b);
void ResetModels(int a, int b, int c);
void TransitionBlitShow(int a);
void setup_player_display(int pnum);
void SelectLoadStart(void);
void AllocMBMem(void);

/* The index of player's running powerup of pup_type with pup_flags, or -1.
 * The slot pointer only moves on past running slots, as in the original. */
GDL_STATIC int player_has_powerup(int player, int pup_type, int pup_flags)
{
    struct P_POWERUP *pu = players[player].powerups;
    int i;

    for (i = 0; i < 32; i++) {
        if (pu->timeleft <= 0.0f)
            continue;
        if (pu->specialflags == pup_flags && pu->type == pup_type)
            return i;
        pu++;
    }
    return -1;
}

/* Whether item is a powerup (its type has powerup bits). */
GDL_STATIC int item_is_powerup(struct shop_item *item)
{
    if (powerup_item_attrib_masks[item->type].type
        && powerup_item_attrib_masks[item->type].flags)
        return 1;
    return 0;
}

/* The slot of the powerup item gives that player is running, or -1. */
GDL_STATIC int player_owns_powerup(int player, struct shop_item *item)
{
    if (item_is_powerup(item))
        return player_has_powerup(player, powerup_item_attrib_masks[item->type].type,
                                  powerup_item_attrib_masks[item->type].flags);
    return -1;
}

/* Whether player already has item: its powerup running, or keys (type 1)
 * or potions (type 3) on hand. */
static __forceinline int player_owns_item(int player, struct shop_item *item)
{
    struct player *pp;

    if (item_is_powerup(item)
        && player_has_powerup(player, powerup_item_attrib_masks[item->type].type,
                              powerup_item_attrib_masks[item->type].flags) >= 0)
        return 1;
    pp = &players[player];
    switch (item->type) {
    case 1:
        if (pp->keys)
            return 1;
        break;
    case 3:
        if (pp->numpotions)
            return 1;
        break;
    }
    return 0;
}

/* Whether player can afford item and is not at its limit. */
GDL_STATIC int player_can_buy_item(int player, struct shop_item *item)
{
    struct player *pp = &players[player];

    if (pp->gold < item->price)
        return 0;
    switch (item->type) {
    case 1:
        if (pp->keys >= MaxKeysPerPlayer)
            return 0;
        break;
    case 3:
        if (pp->numpotions >= MaxPotionsPerPlayer)
            return 0;
        break;
    case 5:
        if (pp->atts.base_fight >= 999.0)
            return 0;
        break;
    case 6:
        if (pp->atts.base_speed >= 999.0)
            return 0;
        break;
    case 7:
        if (pp->atts.base_armor >= 999.0)
            return 0;
        break;
    case 8:
        if (pp->atts.base_magic >= 999.0)
            return 0;
        break;
    case 17:
        if (player_max_health(pp) <= pp->health)
            return 0;
        break;
    }
    return 1;
}

/* Each item's state for player: 4 owned, 2 can be bought. */
GDL_STATIC void calculate_player_shopping_parameters(int player)
{
    int *states = player_shop_states[player];
    struct shop_item *si = shop_itemtab + 1;
    int i;

    for (i = 1; i < ITEMTAB_NUM; si++, i++) {
        states[i] = 0;
        if (player_owns_item(player, si))
            states[i] = 4;
        if (player_can_buy_item(player, si))
            states[i] |= 2;
    }
}

/* A WAD tag from the four characters of its name, one copy of the
 * literal for each (the original's macro). */
#define TAGC(a) ((char)lbl_##a[0])
#define TAG(a, b, c, d) ((((TAGC(a) << 8) | TAGC(b)) << 8 | TAGC(c)) << 8 | TAGC(d))
extern char lbl_00127B9C[], lbl_00127BA5[], lbl_00127BAE[], lbl_00127BB7[];

/* Loads the shop's item table from shop.wad; the cheapest price is the
 * first real item's. */
void ShopLoadData(void)
{
    struct WAD wad;

    MBSetupWad(&wad, AllocFile(lbl_00127B94, lbl_00127B88));
    shop_itemtab = MBGetFromWad(&wad, TAG(00127B9C, 00127BA5, 00127BAE, 00127BB7),
                                &ITEMTAB_NUM);
    shop_minprice = shop_itemtab[1].price;
}

/* Lays out player's menu: each item's y below the last (its blit and its
 * description), relative to the selected item's, clamped to +-0x400. */
GDL_STATIC void calc_shop_ypos(int player)
{
    struct shop_item *sp;
    int y;
    struct player *pp = &players[player];
    int i;

    y = 0;
    for (i = 0; i < ITEMTAB_NUM; i++) {
        sp = &shop_itemtab[i];
        shopitem_ypos[player][i] = y;
        if (MBBlitGetTex(shop_item_blits[player][i]) > 0)
            y += 0x18;
        if (sp->desc[0])
            y += TextHeightMLines(6, sp->scale * 0.5, sp->desc) + 0x10;
    }
    y = shopitem_ypos[player][pp->shop_y];
    for (i = 0; i < ITEMTAB_NUM; i++) {
        shopitem_ypos[player][i] -= y;
        if (shopitem_ypos[player][i] > 0x400)
            shopitem_ypos[player][i] = 0x400;
        else if (shopitem_ypos[player][i] < -0x400)
            shopitem_ypos[player][i] = -0x400;
    }
}

/* Draws player's menu: each item's blit scrolled speed pixels a tick
 * towards its place (at once for a negative speed), faded out at the
 * window's top and bottom, its buy and sell prices and its description;
 * the arrows when items are off the window. The speed to go on scrolling
 * with, or 0 once all are in place. */
GDL_STATIC int write_shop_menu(int player, int speed)
{
    int show_down;
    char tbuf[0x20];
    int texidx;
    int scrolling;
    int show_up;
    struct player *pp = &players[player];
    struct shop_item *sp;
    int i;
    int ty;
    int midy;
    int glow;
    int color;
    int alpha;
    int price;

    scrolling = 0;
    show_up = 0;
    show_down = 0;
    if (speed > 0 && speed < 2)
        speed = 2;
    if (shopitem_ypos[player][0] == -1)
        speed = -1;
    calc_shop_ypos(player);
    curfreeze[player] = 0;
    midy = (shop_boty - shop_topy) / 2 + shop_topy;
    if (shopitem_ypos[player][0] + midy > shop_topy)
        midy = shop_topy - shopitem_ypos[player][0];
    if (shopitem_ypos[player][ITEMTAB_NUM - 1] + midy < shop_boty)
        midy = shop_boty - shopitem_ypos[player][ITEMTAB_NUM - 1];
    for (i = 0; i < ITEMTAB_NUM; i++) {
        struct blitinst *blit;
        int y;

        sp = &shop_itemtab[i];
        y = shopitem_ypos[player][i] + midy;
        blit = shop_item_blits[player][i];
        if (highlight_timer[player][i] > 0) {
            highlight_timer[player][i] -= vb_elapsed;
            if (highlight_timer[player][i] < 0)
                highlight_timer[player][i] = 0;
            color = 0xFF0000;
        } else {
            color = 0;
        }
        glow = i == pp->shop_y;
        MBBlitGetPos(blit, 0, &ty, 0);
        if (ty - y < -1 || ty - y > 1) {
            if (speed < 0) {
                ty = y;
            } else {
                curfreeze[player] = 1;
                if (ty > y) {
                    ty -= vb_elapsed * speed;
                    if (ty < y)
                        ty = y;
                    scrolling = 1;
                } else if (ty < y) {
                    ty += vb_elapsed * speed;
                    if (ty > y)
                        ty = y;
                    scrolling = 1;
                }
            }
            MBBlitSetY(blit, ty);
        }
        if (ty < shop_topy - shop_dim_dy) {
            if (!skipitem_flag[player][i])
                show_up = 1;
            alpha = 0x100;
        } else if (ty < shop_topy) {
            alpha = (shop_topy - ty) * 0x1FE / shop_dim_dy;
            if (alpha > 0xFF)
                alpha = 0xFF;
            if (!skipitem_flag[player][i])
                show_up = 1;
        } else if (ty > shop_boty + shop_dim_dy) {
            if (!skipitem_flag[player][i])
                show_down = 1;
            alpha = 0x100;
        } else if (ty > shop_boty) {
            alpha = (ty - shop_boty) * 0x1FE / shop_dim_dy;
            if (alpha > 0xFF)
                alpha = 0xFF;
            if (!skipitem_flag[player][i])
                show_down = 1;
        } else {
            alpha = 0;
        }
        if (alpha >= 0x100) {
            MBBlitSetHide(blit, 1);
            continue;
        }
        if (!alpha && skipitem_flag[player][i])
            alpha = 0xA0;
        texidx = MBBlitGetTex(blit);
        if (!texidx) {
            MBBlitSetHide(blit, 1);
        } else {
            MBBlitSetHide(blit, 0);
            MBBlitSetAlpha(blit, alpha);
        }
        price = sp->price;
        if (price > 0) {
            int x = shop_rx[player] - 0x40;
            int *state = &player_shop_states[player][i];
            int by = ty;
            if (*state & 4)
                by -= 6;
            else
                by += 0xC;
            sprintf(tbuf, lbl_00127BC8, price);
            if (glow) {
                DrawGlowText(x, by, 0.5f, tbuf);
            } else {
                struct FontMessage *msg = DrawTextScaled(x, by, 6, color, 0.5f, tbuf);
                if (msg)
                    MBFontMsgSetAlpha(msg, alpha);
            }
            if (*state & 4) {
                sprintf(tbuf, lbl_00127BD0, price * 3 / 4);
                if (glow) {
                    DrawGlowText(x, ty + 0xC, 0.5f, tbuf);
                } else {
                    struct FontMessage *msg = DrawTextScaled(x, ty + 0xC, 6, color, 0.5f, tbuf);
                    if (msg)
                        MBFontMsgSetAlpha(msg, alpha);
                }
            }
        }
        if (texidx > 0)
            ty += 0x20;
        else
            ty += 0xC;
        if (sp->desc[0]) {
            int cx = -shop_cx[player];
            int h;
            if (glow) {
                h = DrawGlowTextMLines(cx, ty, sp->scale * 0.5, sp->desc);
            } else {
                unsigned int old = MBSetFontAlpha(alpha);
                h = DrawTextMLines(cx, ty, 6, color, sp->scale * 0.5, sp->desc);
                MBSetFontAlpha(old);
            }
            ty += h;
        }
    }
    if (show_up) {
        int tex = MBOX_FindTexture(lbl_00127BD8, 0);
        MBNewTempBlit(tex, shop_cx[player] - 0x20, shop_topy - 0x28, -1, -1);
    }
    if (show_down) {
        int tex = MBOX_FindTexture(lbl_00127BE0, 0);
        MBNewTempBlit(tex, shop_cx[player] - 0x20, shop_boty + 0x38, -1, -1);
    }
    if (speed > 0 && scrolling)
        return speed;
    return 0;
}

/* Marks the items player can neither buy nor owns, which the cursor skips. */
GDL_STATIC void make_skiplist(int player)
{
    int i;

    for (i = 1; i < ITEMTAB_NUM; i++) {
        if (player_can_buy_item(player, &shop_itemtab[i])
            || player_owns_item(player, &shop_itemtab[i]))
            skipitem_flag[player][i] = 0;
        else
            skipitem_flag[player][i] = 1;
    }
}

/* One past the last item player can afford or already owns. */
GDL_STATIC void recalc_last_available_idx(int i)
{
    struct player *pp = &players[i];
    int j;

    last_available[i] = 0;
    for (j = 0; j < ITEMTAB_NUM; j++) {
        if (pp->gold >= shop_itemtab[j].price
            || (player_owns_item(i, &shop_itemtab[j]) && shop_itemtab[j].type >= 0))
            last_available[i] = j;
    }
    last_available[i]++;
}

/* One tick of player's shopping: up and down move the cursor (wrapping,
 * past the skipped items), sell gives back three quarters of an owned
 * item's price, select buys the item. Whether the item bought ends the
 * shopping (a type the switch does not know). */
GDL_STATIC int do_shopping(int player)
{
    int price;
    int speed;
    int direct;
    int done;
    struct player *pp = &players[player];
    int clicked = 0;
    int sel;
    int bought = 0;

    done = 0;
    direct = 0;
    speed = 1;
    if (scroll_flag[player])
        speed = scroll_flag[player];
    cursor_y[player] = pp->shop_y - top_y[player];
    do {
        if (new_down(player)) {
            if (!clicked) {
                AudioClick2(player, 0);
                clicked = 1;
            }
            if (scroll_flag[player])
                speed = scroll_flag[player] + 1;
            if (++pp->shop_y >= last_available[player]) {
                pp->shop_y = 0;
                cursor_y[player] = 0;
                top_y[player] = 0;
                direct = 1;
            }
        }
        if (new_up(player)) {
            if (!clicked) {
                AudioClick2(player, 1);
                clicked = 1;
            }
            if (scroll_flag[player])
                speed = scroll_flag[player] + 1;
            if (--pp->shop_y < 0) {
                recalc_last_available_idx(player);
                pp->shop_y = last_available[player] - 1;
                cursor_y[player] = pp->shop_y;
                top_y[player] = pp->shop_y - 6;
                if (top_y[player] < 0) {
                    cursor_y[player] = pp->shop_y - top_y[player];
                    top_y[player] = 0;
                }
                direct = 1;
            }
        }
        price = shop_itemtab[pp->shop_y].price;
    } while (skipitem_flag[player][pp->shop_y]);

    if (!scroll_flag[player]) {
        sel = new_ctrl(0x2040000, player);
        if (new_ctrl(0x1000000, player) && (player_shop_states[player][pp->shop_y] & 4)) {
            switch (shop_itemtab[pp->shop_y].type) {
            case 1:
                if (pp->keys > 0) {
                    pp->keys--;
                    break;
                }
                goto buzz;
            case 3:
                if (pp->numpotions > 0) {
                    pp->numpotions--;
                    break;
                }
                goto buzz;
            default:
                if (!item_is_powerup(&shop_itemtab[pp->shop_y]))
                    goto buzz;
                {
                    int slot = player_owns_powerup(player, &shop_itemtab[pp->shop_y]);
                    pp->powerups[slot].timeleft = 0;
                    pp->powerups[slot].type = 0;
                    pp->powerups[slot].specialflags = 0;
                    pp->powerups[slot].attributeadd = 0;
                }
                break;
            }
            pp->gold += shop_itemtab[pp->shop_y].price * 3 / 4;
            bought = 1;
            AudioPickup(player);
            PlayerProcessPowerups(pp);
            goto sold;
        buzz:
            AudioBuzzer();
        }
    sold:
        if (sel) {
            if (pp->gold >= shop_itemtab[pp->shop_y].price) {
                switch (shop_itemtab[pp->shop_y].type) {
                case 1:
                    if (pp->keys < MaxKeysPerPlayer) {
                        pp->keys++;
                        break;
                    }
                    goto cant;
                case 2:
                    PlayerAddPowerup(pp, 5, 0, 0x200000, 90.0f);
                    break;
                case 3:
                    if (pp->numpotions < MaxPotionsPerPlayer) {
                        pp->potion_type[pp->numpotions] = RandInt(4) + 1;
                        pp->numpotions++;
                        break;
                    }
                    goto cant;
                case 4:
                case 19:
                    PlayerAddPowerup(pp, 9, 0, 0x100, 30.0f);
                    break;
                case 5:
                    PlayerIncFight(pp, 10);
                    pp->shop_dfight += 10.0;
                    break;
                case 6:
                    PlayerIncSpeed(pp, 10);
                    pp->shop_dspeed += 10.0;
                    break;
                case 7:
                    PlayerIncArmor(pp, 10);
                    pp->shop_darmor += 10.0;
                    break;
                case 8:
                    PlayerIncMagic(pp, 10);
                    pp->shop_dmagic += 10.0;
                    break;
                case 9:
                    PlayerAddPowerup(pp, 6, 0, 0x20000, 30.0f);
                    break;
                case 10:
                    PlayerAddPowerup(pp, 9, 0, 0x80, 45.0f);
                    break;
                case 11:
                    PlayerAddPowerup(pp, 5, 0, 0x20000000, 30.0f);
                    break;
                case 12:
                    PlayerAddPowerup(pp, 5, 0, 0x80000, 45.0f);
                    break;
                case 13:
                    PlayerAddPowerup(pp, 5, 3.0f, 0x10000000, -1.0f);
                    break;
                case 14:
                    PlayerAddPowerup(pp, 6, 0, 0x400000, 15.0f);
                    break;
                case 15:
                    PlayerAddPowerup(pp, 6, 0, 0x200000, 15.0f);
                    break;
                case 16:
                    PlayerAddPowerup(pp, 6, 0, 0x110000, 20.0f);
                    break;
                case 17:
                    heal_player(pp, (float)shop_itemtab[pp->shop_y].amount);
                    break;
                case 18:
                    PlayerAddPowerup(pp, 9, 0, 1, 60.0f);
                    break;
                case 20:
                    PlayerAddPowerup(pp, 5, 0, 1, 90.0f);
                    break;
                case 21:
                    PlayerAddPowerup(pp, 5, 0, 2, 90.0f);
                    break;
                case 22:
                    PlayerAddPowerup(pp, 5, 0, 3, 90.0f);
                    break;
                case 23:
                    PlayerAddPowerup(pp, 5, 0, 4, 90.0f);
                    break;
                case 24:
                    PlayerAddPowerup(pp, 5, 5.0f, 0x100000, -1.0f);
                    break;
                case 25:
                    PlayerAddPowerup(pp, 9, 5.0f, 0x10, -1.0f);
                    break;
                case 26:
                    PlayerAddPowerup(pp, 9, 5.0f, 0x40, -1.0f);
                    break;
                case 27:
                    PlayerAddPowerup(pp, 9, 5.0f, 0x20, -1.0f);
                    break;
                case 28:
                    PlayerAddPowerup(pp, 9, 4.0f, 0x10000, 40.0f);
                    break;
                case 29:
                    PlayerAddPowerup(pp, 9, 0, 0x200, 15.0f);
                    break;
                case 30:
                    PlayerAddPowerup(pp, 9, 0, 4, 15.0f);
                    break;
                case 31:
                    PlayerAddPowerup(pp, 6, 0, 0x10000, 30.0f);
                    break;
                case 32:
                    PlayerAddPowerup(pp, 9, 0, 2, 120.0f);
                    break;
                case 33:
                    PlayerAddPowerup(pp, 6, 0, 0x2008, 15.0f);
                    break;
                case 34:
                    PlayerAddPowerup(pp, 5, 0, 0x400000, 45.0f);
                    break;
                case 35:
                    PlayerAddPowerup(pp, 6, 0, 0x80000, 120.0f);
                    break;
                case 36:
                    PlayerAddPowerup(pp, 9, 0, 0x200000, 120.0f);
                    break;
                case 37:
                    PlayerAddPowerup(pp, 9, 0, 0x400000, 120.0f);
                    break;
                case 38:
                    PlayerAddPowerup(pp, 9, 0, 0x100000, 120.0f);
                    break;
                case 39:
                    PlayerAddPowerup(pp, 9, 0, 8, 25.0f);
                    break;
                default:
                    done = 1;
                    break;
                }
                pp->gold -= price;
                if (pp->shop_y) {
                    AudioPickup(player);
                    PlayerProcessPowerups(pp);
                }
                bought = 1;
            } else {
            cant:
                AudioBuzzer();
            }
            goto check;
        }
    }
    if (new_menu_back(player) && pp->shop_y) {
        pp->shop_y = 0;
        direct = 1;
    }
check:
    if (bought) {
        int i;

        calculate_player_shopping_parameters(player);
        make_skiplist(player);
        highlight_timer[player][pp->shop_y] = 0x1E;
        while (pp->gold < shop_itemtab[pp->shop_y].price
               || skipitem_flag[player][pp->shop_y])
            pp->shop_y--;
        if (pp->shop_y < top_y[player]) {
            top_y[player] = pp->shop_y;
            recalc_last_available_idx(player);
            direct = 1;
        }
        for (i = pp->shop_y + 1; i < ITEMTAB_NUM; i++) {
            if (!shop_item_blits[player][i])
                break;
        }
    }
    if (!direct) {
        int d = pp->shop_y - top_y[player];
        if (d > 6) {
            top_y[player] = pp->shop_y - 6;
        } else if (d < 0) {
            top_y[player] = pp->shop_y;
        } else if (cursor_y[player] < d) {
            if (cursor_y[player] >= 3 && last_available[player] - top_y[player] - 7 > 0)
                top_y[player]++;
        } else if (cursor_y[player] > d) {
            if (cursor_y[player] <= 3 && top_y[player] > 0)
                top_y[player]--;
        }
    } else {
        speed = -1;
    }
    scroll_flag[player] = write_shop_menu(player, speed);
    DrawTextScaled(-shop_cx[player], 8, 6, 0, 0.45f, lbl_00127BEC);
    return done;
}

/* Removes player's shop blits: the six fixed ones and each item's. */
GDL_STATIC void remove_shop_player_blits(int i)
{
    int j;

    for (j = 0; j < 6; j++) {
        if (shop_misc_blits[i][j]) {
            MBRemoveBlit(shop_misc_blits[i][j]);
            shop_misc_blits[i][j] = 0;
        }
    }
    for (j = 0; j < ITEMTAB_NUM; j++) {
        if (shop_item_blits[i][j]) {
            MBRemoveBlit(shop_item_blits[i][j]);
            shop_item_blits[i][j] = 0;
        }
    }
}

/* Enters the shop between waves (frommenu: from the menu, after putting
 * the players at the start with full health). The shop is skipped for a
 * skipped wave and when no player is in play. */
void init_shop(int frommenu)
{
    int i;

    game_mode = 0x4012;
    paused = 0;
    auto_exit_timer = 0;
    auto_exit_flag = 0;
    skip_shop = 0;
    shop_did_setup = 0;
    shop_from_menu = frommenu;
    if (frommenu) {
        TowerSetStartPos();
        PlayersRestoreHealth();
    }
    if (skip_wave >= 2 && skip_wave != 12) {
        skip_shop = 1;
        return;
    }
    {
        struct player *pp = players;
        for (i = 0; i < 4; i++, pp++) {
            if (pp->state == 5 || pp->state == 1)
                break;
        }
    }
    if (i == 4)
        skip_shop = 1;
    skip_wave = 0;
    BGMusicStop();
    AudioStopAll();
    AudioReset(0);
    AudioEndGame();
    if (!skip_shop)
        ShopMusicStart();
    InitErrors(2, -1);
    ResetModels(-1, 0, -1);
    TransitionBlitShow(0);
    for (i = 0; i < 4; i++)
        setup_player_display(i);
    SelectLoadStart();
    if (skip_shop)
        TransitionBlitShow(0);
    AllocMBMem();
}

/* Builds the shop screen once its files are in: each player's panel
 * (backgrounds, borders and the colour's title) and, for each player in
 * play, the six fixed blits and one per item, all hidden until drawn. */
GDL_STATIC void shop_setup(void)
{
    char buf[0x14];
    int i;
    int pclr;
    struct player *pp;

    LoadTowerAndSelect();
    if (skip_shop)
        TransitionBlitShow(0);
    if (!skip_shop) {
        for (i = 0; i < 4; i++) {
            pclr = players[i].plyr_color;
            sprintf(buf, lbl_00127BF4, i + 1);
            shop_bg[i][0] = MBOX_NewBlitSized(buf, shop_lx[i], 0, 0x80, -1);
            sprintf(buf, lbl_00127C00, i + 1);
            shop_bg[i][1] = MBOX_NewBlitSized(buf, shop_lx[i], 0x100, 0x80, -1);
            sprintf(buf, lbl_00127C0C);
            shop_bg[i][2] = MBOX_NewBlitSized(buf, shop_lx[i], 0, 0x80, -1);
            sprintf(buf, lbl_00127C18);
            shop_bg[i][3] = MBOX_NewBlitSized(buf, shop_lx[i], 0x100, 0x80, -1);
            sprintf(buf, lbl_00127C24, pcol[pclr]);
            shop_bg[i][4] = MBOX_NewBlit(buf, shop_lx[i] + 0x20, 0);
            if (!players[i].state)
                MBBlitSetHide(shop_bg[i][4], 1);
            MBBlitSetZ(shop_bg[i][0], 64000.0f);
            MBBlitSetZ(shop_bg[i][1], 64000.0f);
            MBBlitSetZ(shop_bg[i][2], 63900.0f);
            MBBlitSetZ(shop_bg[i][3], 63900.0f);
            MBBlitSetZ(shop_bg[i][4], 63800.0f);
            MBBlitSetFlags(shop_bg[i][2], -1, 0x4000);
            MBBlitSetColor4(shop_bg[i][2], 0x80808080, 0x80808080, 0x80808080, 0x80808080);
            MBBlitSetFlags(shop_bg[i][3], -1, 0x4000);
            MBBlitSetColor4(shop_bg[i][3], 0x80808080, 0x80808080, 0x80808080, 0x80808080);
        }
    }
    for (i = 0, pp = players; i < 4; i++, pp++) {
        int j;
        int x;
        struct SHOP_MISC *mt;
        struct shop_item *it;

        pp->shop_y = 0;
        pp->shop_x = 0;
        pp->shop_sub = 0;
        setup_player_display(i);
        if (skip_shop)
            continue;
        for (j = 0; j < 6; j++)
            shop_misc_blits[i][j] = 0;
        for (j = 0; j < ITEMTAB_NUM; j++) {
            shop_item_blits[i][j] = 0;
            skipitem_flag[i][j] = 0;
            highlight_timer[i][j] = 0;
        }
        if (pp->state != 1 && pp->state != 5)
            continue;
        x = shop_lx[i] + 0x14;
        for (j = 0, mt = shop_misctab; j < 6; j++, mt++) {
            shop_misc_blits[i][j] = MBOX_NewBlitSized(mt->blit, shop_lx[i],
                                                      mt->yoff, -1, -1);
            MBBlitSetPos(shop_misc_blits[i][j], mt->xoff + shop_lx[i],
                         mt->yoff, (float)(mt->zoff + 64000));
            MBBlitSetHide(shop_misc_blits[i][j], 1);
        }
        last_available[i] = 0;
        for (j = 0, it = shop_itemtab; j < ITEMTAB_NUM; j++, it++) {
            if (pp->gold >= it->price)
                last_available[i]++;
            shop_item_blits[i][j] = MBOX_NewBlit(it->blit, x, 0);
            MBBlitSetHide(shop_item_blits[i][j], 1);
        }
        shopitem_ypos[i][0] = -1;
        calculate_player_shopping_parameters(i);
        make_skiplist(i);
    }
    WritePlayerInfo(-1);
    buyvoice = 0;
    shop_did_setup = 1;
}

/* Shows the menu's two fixed blits and hides the item blits, for a player
 * in play, before the menu draws them. */
GDL_STATIC void draw_shop_screen(struct player *pp)
{
    int i;

    if (pp->state == 1 || pp->state == 5) {
        MBBlitSetHide(shop_misc_blits[pp->index][3], 0);
        MBBlitSetHide(shop_misc_blits[pp->index][4], 0);
        for (i = 0; i < ITEMTAB_NUM; i++) {
            if (shop_item_blits[pp->index][i])
                MBBlitSetHide(shop_item_blits[pp->index][i], 1);
        }
    }
}

/* Sets up player's three piles (gold, kills, experience gained on the wave
 * against the level's maxima), tallest first. */
GDL_STATIC void init_piles(int player)
{
    int kill_maxy;
    int gold_maxy;
    int exp_delta;
    int gold_delta;
    struct player *pp = &players[player];
    int range = PILE_BOTY - PILE_TOPY;
    int kills;
    int exp_maxy;
    int gpos, kpos, epos;
    int i;

    LoadWorldData((lbl_00BD4BA0 & 0xFF) | (lbl_00BD4BAC << 8));
    gold_delta = pp->gold - pp->save_backup.stuff[pp->alttype].gold;
    kills = pp->save.stats[pp->alttype].enemies_killed
            - pp->save_backup.stats[pp->alttype].enemies_killed
            - pp->save_backup.stats[pp->alttype].generators_destroyed
            + pp->save.stats[pp->alttype].generators_destroyed;
    exp_delta = pp->exp - pp->save_backup.atts[pp->alttype].exp;
    gold_maxy = gold_delta * range / (level_data->shop_maxgold + 1);
    if (gold_maxy < 0x40)
        gold_maxy = 0x40;
    else if (gold_maxy > range)
        gold_maxy = range;
    kill_maxy = kills * range / (level_data->shop_maxkills + 1);
    if (kill_maxy < 0x40)
        kill_maxy = 0x40;
    else if (kill_maxy > range)
        kill_maxy = range;
    exp_maxy = exp_delta * range / (level_data->shop_maxexp + 1);
    if (exp_maxy < 0x40)
        exp_maxy = 0x40;
    else if (exp_maxy > range)
        exp_maxy = range;
    if (gold_maxy >= exp_maxy && gold_maxy >= kill_maxy) {
        gpos = 0;
        if (exp_maxy >= kill_maxy) {
            kpos = 2;
            epos = 1;
        } else {
            kpos = 1;
            epos = 2;
        }
    } else if (exp_maxy >= gold_maxy && exp_maxy >= kill_maxy) {
        epos = 0;
        if (gold_maxy >= kill_maxy) {
            gpos = 1;
            kpos = 2;
        } else {
            kpos = 1;
            gpos = 2;
        }
    } else if (gold_maxy >= exp_maxy) {
        kpos = 0;
        gpos = 1;
        epos = 2;
    } else {
        kpos = 0;
        gpos = 2;
        epos = 1;
    }
    for (i = 0; i < 3; i++)
        pile_cury[player][i] = PILE_MINY;
    pile_maxy[player][gpos] = gold_maxy;
    pile_maxy[player][epos] = exp_maxy;
    pile_maxy[player][kpos] = kill_maxy;
    pile_type[player][gpos] = 0;
    pile_val[player][gpos] = gold_delta;
    pile_type[player][epos] = 2;
    pile_val[player][epos] = exp_delta;
    pile_type[player][kpos] = 1;
    pile_val[player][kpos] = kills;
    LoadWorldData(TowerWave);
}

/* Grows player's piles one at a time with their totals; the pile still
 * growing (one past its index), or 0 once all are up and the continue
 * button shows. */
GDL_STATIC int show_piles(int player)
{
    int hide;
    char tbuf[0x20];
    int lx;
    int step;
    int i;
    int cx;
    int cury;
    int hilite;
    int y;
    int by;

    step = vb_elapsed + (vb_elapsed >> 1);
    lx = shop_lx[player];
    cx = shop_cx[player];
    hide = 0;
    for (i = 0; i < 3; i++) {
        struct blitinst *blit = shop_misc_blits[player][pile_type[player][i]];
        int maxy = pile_maxy[player][i];

        hilite = 0;
        cury = pile_cury[player][i];
        if (hide) {
            MBBlitSetHide(blit, 1);
        } else {
            MBBlitSetHide(blit, 0);
            if (cury < maxy) {
                cury += step;
                if (cury > maxy)
                    cury = maxy;
                hide = i + 1;
                hilite = 1;
            } else {
                cury = maxy;
            }
            MBBlitSetY(blit, PILE_BOTY - cury);
            MBBlitSetSize(blit, 0, cury);
            MBBlitSetCrop(blit, 0, 1.0f, 0, cury * (1.0 / 256));
            pile_cury[player][i] = cury;
        }
        y = pile_ypos[pile_type[player][i]];
        sprintf(tbuf, lbl_00127C3C, pile_descs[pile_type[player][i]], pile_val[player][i]);
        if (hilite)
            DrawGlowText(lx + 0x10, y, 0.5f, tbuf);
        else
            DrawTextScaled(lx + 0x10, y, 6, 0xFFFFFF, 0.5f, tbuf);
    }
    by = pile_ypos[3];
    if (!hide) {
        DrawGlowText(lx + 0x20, pile_ypos[3], 0.5f, lbl_00127C44);
        MBNewTempBlit(button_x_tex, lx + 0x10, by - 3, 0x14, 0x14);
    }
    DrawTextScaled(-cx, 8, 6, 0, 0.45f, lbl_00127C50);
    return hide;
}

/* Turns player's gold pile into the gold on hand, from its height now. */
GDL_STATIC void init_show_gold(int player)
{
    struct player *pp = &players[player];
    int i;

    for (i = 0; i < 3; i++) {
        if (pile_type[player][i] == 0)
            break;
    }
    pile_cury[player][i] = pile_maxy[player][i];
    pile_maxy[player][i] = pp->gold;
}

/* Shrinks or sets player's gold pile to the gold on hand; whether it is
 * done. One return of res after the hide, so cl keeps res in its slot. */
GDL_STATIC int show_gold(int player)
{
    struct blitinst *blit;
    int cury;
    int res;
    struct player *pp = &players[player];
    int step = vb_elapsed + (vb_elapsed >> 1);
    int topy = PILE_TOPY;
    int range = PILE_BOTY - PILE_MINY - topy;
    int i;
    int y;

    res = 1;
    for (i = 0; i < 3; i++) {
        if (pile_type[player][i] == 0)
            break;
    }
    blit = shop_misc_blits[player][0];
    if (!blit)
        return 1;
    y = pp->gold * range / (pile_maxy[player][i] + 1) + PILE_MINY;
    cury = pile_cury[player][i];
    if (!pp->gold) {
        MBBlitSetHide(blit, 1);
    } else {
        MBBlitSetHide(blit, 0);
        if (y < cury) {
            res = 0;
            cury -= step;
            if (cury < y)
                cury = y;
        } else {
            cury = y;
        }
        MBBlitSetY(blit, PILE_BOTY - cury);
        MBBlitSetSize(blit, 0, cury);
        MBBlitSetCrop(blit, 0, 1.0f, 0, cury * (1.0 / 256));
        pile_cury[player][i] = cury;
    }
    return res;
}

/* Hides player's three piles. */
GDL_STATIC void hide_piles(int player)
{
    if (shop_misc_blits[player][0])
        MBBlitSetHide(shop_misc_blits[player][0], 1);
    if (shop_misc_blits[player][1])
        MBBlitSetHide(shop_misc_blits[player][1], 1);
    if (shop_misc_blits[player][2])
        MBBlitSetHide(shop_misc_blits[player][2], 1);
}

extern char lbl_00127C58[];
extern char lbl_00127C64[];
extern char lbl_00127C70[];
extern char lbl_00127C7C[];
extern char lbl_00127C80[];
extern char lbl_00127C84[];
extern char lbl_00127C8C[];
extern char lbl_00127C94[];
extern char lbl_00127C98[];
extern char lbl_00127C9C[];
extern char lbl_00127CA4[];
extern char lbl_00127CAC[];
extern char lbl_00127CB0[];
extern char lbl_00127CB4[];
extern char lbl_00127CBC[];
extern char lbl_00127CC4[];
extern char lbl_00127CC8[];
extern char lbl_00127CCC[];
extern char lbl_00127CD0[];
extern char lbl_00127CD8[];
extern char lbl_00127CDC[];
extern char lbl_00127CE4[];
extern char lbl_00127CE8[];
extern char lbl_00127CEC[];
extern char lbl_00127CF8[];
void PlayerUpdateAtts(struct player *pp, int type, struct P_SAVE_ATTS *sa);
void AudioGainedLevel(int player, int flag);
struct FontMessage *DrawStringText(int x, int y, int font, int color, int msg, int idx, ...);
char *GetStringListText(int list, int idx1, int idx2, int *font);

#pragma auto_inline(off)
/* The level-up screen: arg 0 shows the stats going up to the level the
 * experience gives (shop_sub counts the ticks, the glow marks each
 * stat that changes), else the current ones. 1 once the player presses on.
 * pp in eax, as in the original. */
GDL_STATIC int shop_show_lv(struct player *pp, int arg)
{
    char tbuf[0x20];
    float d0, d1, d2, d3;
    struct P_SAVE_ATTS *sa;
    char *s;
    int lx, x2, cx, sx;
    int t, thr, level, old, glow, up, tens;

    sa = &pp->save_backup.atts[pp->alttype];
    sx = shop_lx[pp->index];
    cx = shop_cx[pp->index];
    lx = sx + 8;
    t = pp->shop_sub & 0xFFFF;
    x2 = sx + 0x58;
    level = ExpToLevel(sa->exp);
    if (!arg) {
        if (level == pp->lv)
            return 1;
        glow = 1;
        thr = 0x5A;
    } else {
        glow = 0;
        thr = 0x1E;
        level = pp->lv;
    }
    if (pp->shop_sub == 0) {
        if (!arg)
            AudioGainedLevel(pp->index, 1);
        pp->shop_sub++;
    }
    if (t < 0xF000)
        pp->shop_sub += vb_elapsed;
    sprintf(tbuf, lbl_00127C58, pp->lv);
    if (glow)
        DrawGlowText(-cx, 0x20, 0.75f, tbuf);
    else
        DrawTextScaled(-cx, 0x20, 6, 0xFFFFFF, 0.75f, tbuf);
    tens = pp->lv / 10;
    if (pp->lv == 99)
        s = GetStringText(0x15, 0, 0);
    else if (pp->lv < 10)
        s = GetStringText(0x17, pp->alttype, 0);
    else
        s = GetStringListText(0, pp->alttype, tens >> 1, 0);
    DrawTextScaled(-cx, 0x40, 6, 0xFFFFFF, 0.6f, s);
    old = pp->lv;
    pp->lv = level;
    PlayerUpdateAtts(pp, pp->alttype, sa);
    d0 = pp->atts.base_fight - pp->shop_dfight;
    d1 = pp->atts.base_armor - pp->shop_darmor;
    d2 = pp->atts.base_magic - pp->shop_dmagic;
    d3 = pp->atts.base_speed - pp->shop_dspeed;
    pp->lv = old;
    PlayerUpdateAtts(pp, pp->alttype, 0);

    glow = d0 != pp->atts.base_fight;
    if (glow && t > thr && t < thr + 0x3C)
        DrawGlowText(lx, 0x60, 0.48f, lbl_00127C64);
    else
        DrawTextScaled(lx, 0x60, 6, 0xFFFFFF, 0.48f, lbl_00127C70);
    if (glow && t > thr) {
        sprintf(tbuf, lbl_00127C7C, (int)pp->atts.base_fight);
        DrawGlowText(x2, 0x60, 0.48f, tbuf);
    } else {
        sprintf(tbuf, lbl_00127C80, (int)d0);
        DrawTextScaled(x2, 0x60, 6, 0xFFFFFF, 0.48f, tbuf);
    }
    if (glow)
        thr += 0x3C;

    glow = d1 != pp->atts.base_armor;
    if (glow && t > thr && t < thr + 0x3C)
        DrawGlowText(lx, 0x74, 0.48f, lbl_00127C84);
    else
        DrawTextScaled(lx, 0x74, 6, 0xFFFFFF, 0.48f, lbl_00127C8C);
    if (glow && t > thr) {
        sprintf(tbuf, lbl_00127C94, (int)pp->atts.base_armor);
        DrawGlowText(x2, 0x74, 0.48f, tbuf);
    } else {
        sprintf(tbuf, lbl_00127C98, (int)d1);
        DrawTextScaled(x2, 0x74, 6, 0xFFFFFF, 0.48f, tbuf);
    }
    if (glow)
        thr += 0x3C;

    glow = d2 != pp->atts.base_magic;
    if (glow && t > thr && t < thr + 0x3C)
        DrawGlowText(lx, 0x88, 0.48f, lbl_00127C9C);
    else
        DrawTextScaled(lx, 0x88, 6, 0xFFFFFF, 0.48f, lbl_00127CA4);
    if (glow && t > thr) {
        sprintf(tbuf, lbl_00127CAC, (int)pp->atts.base_magic);
        DrawGlowText(x2, 0x88, 0.48f, tbuf);
    } else {
        sprintf(tbuf, lbl_00127CB0, (int)d2);
        DrawTextScaled(x2, 0x88, 6, 0xFFFFFF, 0.48f, tbuf);
    }
    if (glow)
        thr += 0x3C;

    glow = d3 != pp->atts.base_speed;
    if (glow && t > thr && t < thr + 0x3C)
        DrawGlowText(lx, 0x9C, 0.48f, lbl_00127CB4);
    else
        DrawTextScaled(lx, 0x9C, 6, 0xFFFFFF, 0.48f, lbl_00127CBC);
    if (glow && t > thr) {
        sprintf(tbuf, lbl_00127CC4, (int)pp->atts.base_speed);
        DrawGlowText(x2, 0x9C, 0.48f, tbuf);
    } else {
        sprintf(tbuf, lbl_00127CC8, (int)d3);
        DrawTextScaled(x2, 0x9C, 6, 0xFFFFFF, 0.48f, tbuf);
    }
    if (glow)
        thr += 0x3C;

    up = arg == 0;
    if (up && t > thr && t < thr + 0x3C) {
        DrawGlowText(lx, 0xBC, 0.48f, lbl_00127CCC);
        DrawGlowText(lx, 0xCC, 0.48f, lbl_00127CD0);
    } else {
        DrawTextScaled(lx, 0xBC, 6, 0xFFFFFF, 0.48f, lbl_00127CD8);
        DrawTextScaled(lx, 0xCC, 6, 0xFFFFFF, 0.48f, lbl_00127CDC);
    }
    if (up && t > thr) {
        sprintf(tbuf, lbl_00127CE4, (int)player_max_health(pp));
        DrawGlowText(x2, 0xC4, 0.48f, tbuf);
        pp->shop_sub |= 0x10000;
    } else {
        int n = (int)player_max_health(pp);

        if (!arg)
            n = n - (pp->lv - level) * 100.0;
        sprintf(tbuf, lbl_00127CE8, n);
        DrawTextScaled(x2, 0xC4, 6, 0xFFFFFF, 0.48f, tbuf);
    }
    if (up)
        thr += 0x3C;
    if (!arg) {
        if (pp->lv == 0x19)
            DrawStringText(-cx, 0xE0, 6, 0xFF80C0, 0xB8, pp->type);
        if (pp->lv == 0x32)
            DrawStringText(-cx, 0xE0, 6, 0xFF80C0, 0xB9, pp->type);
    }
    if (t >= thr) {
        if (PlayerControl[pp->index].edges & 0x2000000) {
            AudioCursorSelect();
            pp->shop_sub = 0;
            return 1;
        }
        MBNewTempBlit(button_x_tex, lx + 8, 0x118, 0x10, 0x10);
        DrawGlowText(lx + 0x20, 0x118, 0.5f, lbl_00127CEC);
    }
    DrawTextScaled(-cx, 8, 6, 0, 0.45f, lbl_00127CF8);
    return 0;
}

#pragma auto_inline(on)

extern char lbl_00127D00[];         /* "Final Stats" */
extern char lbl_00127D0C[];         /* "Enemies Killed" */
extern char lbl_00127D1C[];         /* "Enemies Killed" */
extern char lbl_00127D2C[];         /* "%d" */
extern char lbl_00127D30[];         /* "Generators" */
extern char lbl_00127D3C[];         /* "Destroyed" */
extern char lbl_00127D48[];         /* "Generators" */
extern char lbl_00127D54[];         /* "Destroyed" */
extern char lbl_00127D60[];         /* "%d" */
extern char lbl_00127D64[];         /* "Gold Found" */
extern char lbl_00127D70[];         /* "Gold Found" */
extern char lbl_00127D7C[];         /* "%d" */
extern char lbl_00127D80[];         /* "Total Playtime" */
extern char lbl_00127D90[];         /* "Total Playtime" */
extern char lbl_00127DA0[];         /* "%d Days" */
extern char lbl_00127DA8[];         /* "%d Hours" */
extern char lbl_00127DB4[];         /* "%d Minutes" */
extern char lbl_00127DC0[];         /* "Continue" */
extern char lbl_00127DCC[];         /* "Stats" */

/* The final stats screen after the last wave: each line glows as its
 * time (shop_sub, in ticks) comes, then stays; the playtime is in ticks
 * at 60 a second. 1 once the player presses on. */
GDL_STATIC int shop_show_final_stats(struct player *pp)
{
    char tbuf[0x20];
    int lx;
    int hours;
    int days;
    float ttime;
    int t;
    int cx;
    struct P_SAVE_STATS *st;

    lx = shop_lx[pp->index] + 8;
    cx = shop_cx[pp->index];
    st = &pp->save.stats[pp->alttype];
    t = pp->shop_sub & 0xFFFF;
    if (t < 0xF000)
        pp->shop_sub += vb_elapsed;
    DrawGlowText(-cx, 0x20, 0.56f, lbl_00127D00);
    if (t > 0x5A && t < 0x96)
        DrawGlowText(-cx, 0x3C, 0.48f, lbl_00127D0C);
    else
        DrawTextScaled(-cx, 0x3C, 6, 0xFFFFFF, 0.48f, lbl_00127D1C);
    if (t > 0x5A) {
        sprintf(tbuf, lbl_00127D2C, st->enemies_killed);
        DrawGlowText(-cx, 0x4E, 0.48f, tbuf);
    }
    if (t > 0x96 && t < 0xD2) {
        DrawGlowText(-cx, 0x62, 0.48f, lbl_00127D30);
        DrawGlowText(-cx, 0x74, 0.48f, lbl_00127D3C);
    } else {
        DrawTextScaled(-cx, 0x62, 6, 0xFFFFFF, 0.48f, lbl_00127D48);
        DrawTextScaled(-cx, 0x74, 6, 0xFFFFFF, 0.48f, lbl_00127D54);
    }
    if (t > 0x96) {
        sprintf(tbuf, lbl_00127D60, st->generators_destroyed);
        DrawGlowText(-cx, 0x86, 0.48f, tbuf);
    }
    if (t > 0xD2 && t < 0x10E)
        DrawGlowText(-cx, 0x9A, 0.48f, lbl_00127D64);
    else
        DrawTextScaled(-cx, 0x9A, 6, 0xFFFFFF, 0.48f, lbl_00127D70);
    if (t > 0xD2) {
        sprintf(tbuf, lbl_00127D7C, st->gold_found);
        DrawGlowText(-cx, 0xAC, 0.48f, tbuf);
    }
    if (t > 0x10E && t < 0x14A)
        DrawGlowText(-cx, 0xC0, 0.48f, lbl_00127D80);
    else
        DrawTextScaled(-cx, 0xC0, 6, 0xFFFFFF, 0.48f, lbl_00127D90);
    ttime = st->total_playtime;
    days = ttime * (1.0 / 5184000.0);
    ttime -= days * 5184000.0;
    hours = ttime * (1.0 / 216000.0);
    if (t > 0x10E) {
        sprintf(tbuf, lbl_00127DA0, days);
        DrawGlowText(-cx, 0xD2, 0.48f, tbuf);
        sprintf(tbuf, lbl_00127DA8, hours);
        DrawGlowText(-cx, 0xE4, 0.48f, tbuf);
        sprintf(tbuf, lbl_00127DB4, (int)((ttime - hours * 216000.0) * (1.0 / 3600.0)));
        DrawGlowText(-cx, 0xF6, 0.48f, tbuf);
    }
    if (t >= 0x14A) {
        if (PlayerControl[pp->index].edges & 0x2000000) {
            AudioCursorSelect();
            pp->shop_sub = 0;
            return 1;
        }
        MBNewTempBlit(button_x_tex, lx + 8, 0x118, 0x10, 0x10);
        DrawGlowText(lx + 0x20, 0x118, 0.5f, lbl_00127DC0);
    }
    DrawTextScaled(-cx, 8, 6, 0, 0.45f, lbl_00127DCC);
    return 0;
}

/* The shop's tick, once its files are in: each player in play steps
 * through the piles, the gold, the level up, the menu and the inventory
 * (shop_x). 0 while any player is still shopping or the tower is loading,
 * else 1, or 2 to go on to the tower. Still asm: our cl keeps cases 11, 20
 * and the default ahead of the loop step and copies the done = 0 tail into
 * every case, where the original moves them past the loop exit and shares
 * it; at 0x410 bytes it overflows its 0x3E0 range even as a non-matching
 * unit. Moving cases, gotos and a flag don't change that. */
int do_shop(void)
{
    int aud;
    int done = 1;
    int loaded;
    int i;

    aud = 0;
    loaded = SelectLoadDone();
    if (loaded && !shop_did_setup)
        shop_setup();
    WritePlayerInfo(-1);
    if (!loaded) {
        TransitionBlitShow(0);
        DrawGlowText(0x154, 0x104, 1.0f, lbl_00127DD4);
        return 0;
    }
    if (!skip_shop) {
        TransitionBlitHide();
        if (!paused && !lbl_00BCDEE4) {
            struct player *pp;

            for (i = 0, pp = players; i < 4; i++, pp++) {

                if (pp->state != 1 && pp->state != 5)
                    continue;
                LoadPlyrData(i, pp->alttype, 0);
                switch (pp->shop_x) {
                case 0:
                    top_y[i] = 0;
                    cursor_y[i] = 0;
                    scroll_flag[i] = 0;
                    init_piles(i);
                    pp->shop_sub = 0;
                    pp->shop_dfight = 0;
                    pp->shop_darmor = 0;
                    pp->shop_dmagic = 0;
                    pp->shop_dspeed = 0;
                    if (shop_from_menu) {
                        hide_piles(i);
                        init_show_gold(i);
                        pp->shop_x = 6;
                        break;
                    }
                    pp->shop_x++;
                    break;
                case 1:
                case 2:
                case 3:
                    if (!show_piles(i)) {
                        if (PlayerControl[pp->index].edges & 0x2000000) {
                            AudioCursorSelect();
                            hide_piles(i);
                            pp->shop_x = 4;
                            pp->shop_sub = 0;
                        }
                    } else {
                        aud = 1;
                    }
                    break;
                case 4:
                    if (shop_show_lv(pp, 0)) {
                        if (lbl_00BD4BAC == 8 && lbl_00BD4BA0 == 3)
                            pp->shop_x = 20;
                        else
                            pp->shop_x++;
                    }
                    break;
                case 5:
                    init_show_gold(i);
                    pp->shop_x++;
                    break;
                case 6:
                    if (shop_from_menu == 2) {
                        remove_shop_player_blits(i);
                        pp->shop_x = 9;
                        break;
                    }
                    draw_shop_screen(pp);
                    pp->shop_x++;
                case 7:
                    show_gold(i);
                    if (do_shopping(i)) {
                        remove_shop_player_blits(i);
                        pp->shop_x++;
                    }
                    break;
                case 8:
                    if (shop_show_lv(pp, 1))
                        pp->shop_x++;
                    break;
                case 9:
                    if (shop_from_menu == 1) {
                        pp->shop_x = 100;
                        break;
                    }
                    init_inventory_panel(i);
                    AudioTowerFX(2);
                    pp->shop_x++;
                    break;
                case 10:
                    draw_inventory_panel(i);
                    if (PlayerControl[i].edges & 0x2000000) {
                        AudioCursorSelect();
                        end_inventory_panel(i);
                        pp->shop_x++;
                    }
                    break;
                case 11:
                    if (draw_inventory_panel(i)) {
                        remove_inventory_panel(i);
                        pp->shop_x++;
                    }
                    break;
                case 12:
                    pp->shop_x = 100;
                    break;
                case 20:
                    if (shop_show_final_stats(pp))
                        pp->shop_x++;
                    break;
                default:
                    pp->shop_x = 100;
                case 100:
                    pp->state = 5;
                    continue;
                }
                done = 0;
            }
            DoAudioTallySFX(aud);
        } else {
            done = 0;
        }
    }
    if (!LoadTowerDone()) {
        if (done)
            DrawGlowText(0x154, 0x104, 1.0f, lbl_00127DE0);
        done = 0;
    }
    if (AudioStillPlaying(1))
        return 0;
    if (done) {
        ShopMusicEnd();
        if (!shop_from_menu)
            done = 2;
    }
    return done;
}

#endif /* SHOP_ALL_H */
