/* code\game\menu.c, fifth part: 0x58350-0x58C10 (set_runebits to set_mipk,
 * the debug menu's rune, shard, crystal, gargoyle item, advance, wave and
 * mip bias lines). */
#include "game/menu.h"
#include "shared/player.h"
#include "shared/gamedefs.h"
#include <stdio.h>
#include <string.h>

void PlayerToggleRune(int pidx, int rune);
void PlayerToggleShard(int pidx, int shard);
int FontStringWidth(char *s, int font, float scale);
#include "game/fontmsg.h"

void set_runebits(int *var, int inc, int max)
{
    char buf[16];
    char *bits;
    char c;
    int w;

    if (inc) {
        if (inc > 997 && inc <= 999) {
            PlayerToggleRune(-1, menu_runebit);
            return;
        }
        menu_runebit += inc;
        if (menu_runebit > 12)
            menu_runebit = 0;
        else if (menu_runebit < 0)
            menu_runebit = 12;
        return;
    }
    bits = RuneBits();
    *(int *)DrawTextScaled(menu_text_x, menu_text_y, menu_text_font, menu_text_color, menu_text_scale, bits) |= 0x40000;
    if (max) {
        strncpy(buf, bits, 16);
        c = buf[menu_runebit];
        buf[menu_runebit] = 0;
        w = FontStringWidth(buf, menu_text_font, menu_text_scale);
        buf[menu_runebit] = c;
        buf[menu_runebit + 1] = 0;
        *(int *)DrawTextScaled(menu_text_x + w, menu_text_y, menu_text_font, 0xff0000, menu_text_scale, &buf[menu_runebit]) |= 0x40000;
    }
}

void set_shardbits(int *var, int inc, int max)
{
    char buf[16];
    char *bits;
    char c;
    int w;

    if (inc) {
        if (inc > 997 && inc <= 999) {
            PlayerToggleShard(-1, menu_shardbit + 1);
            return;
        }
        menu_shardbit += inc;
        if (menu_shardbit > 10)
            menu_shardbit = 0;
        else if (menu_shardbit < 0)
            menu_shardbit = 10;
        return;
    }
    bits = ShardBits();
    *(int *)DrawTextScaled(menu_text_x, menu_text_y, menu_text_font, menu_text_color, menu_text_scale, bits) |= 0x40000;
    if (max) {
        strncpy(buf, bits, 16);
        c = buf[menu_shardbit];
        buf[menu_shardbit] = 0;
        w = FontStringWidth(buf, menu_text_font, menu_text_scale);
        buf[menu_shardbit] = c;
        buf[menu_shardbit + 1] = 0;
        *(int *)DrawTextScaled(menu_text_x + w, menu_text_y, menu_text_font, 0xff0000, menu_text_scale, &buf[menu_shardbit]) |= 0x40000;
    }
}

/* A communal per-player joystick word array (unnamed; see controls.c). */
extern unsigned int lbl_00BEAEC0[4];
extern unsigned short box_cx[4];
extern int MAX_CRYSTALS[9];
/* A second copy of tower.c's max_garg_items {12, 20, 28}, in asm .data. */
extern int lbl_00129B78[3];

void set_crystals(int *var, int inc, int max)
{
    char buf[16];
    int i, d, v, idx;
    short *c;
    struct player *pp;

    if (inc) {
        menu_set_int(var, inc, max);
        return;
    }
    if (!max)
        return;
    for (i = 0; i < 4; i++) {
        pp = &players[i];
        if (pp->state == 1) {
            d = 0;
            if (lbl_00BEAEC0[i] & 0xc000000)
                d = 1;
            else if (lbl_00BEAEC0[i] & 0x3000000)
                d = -1;
            idx = *var + 1;
            c = &pp->save.stuff[pp->alttype].crystals[idx];
            v = *c;
            if (d) {
                v += d;
                if (v < -1)
                    v = -1;
                else if (v > MAX_CRYSTALS[idx])
                    v = MAX_CRYSTALS[idx];
                *c = v;
                pp->save_backup.stuff[pp->alttype].crystals[idx] = v;
            }
            sprintf(buf, lbl_0011FBBC, v);
            DrawText(-box_cx[i], 0x152, 1, 0xffffff, buf);
        }
    }
}

void set_garg_items(int *var, int inc, int max)
{
    char buf[16];
    int i, d, v, idx;
    short *c;
    struct player *pp;

    if (inc) {
        menu_set_int(var, inc, max);
        return;
    }
    if (!max)
        return;
    for (i = 0; i < 4; i++) {
        pp = &players[i];
        if (pp->state == 1) {
            d = 0;
            if (lbl_00BEAEC0[i] & 0xc000000)
                d = 1;
            else if (lbl_00BEAEC0[i] & 0x3000000)
                d = -1;
            idx = *var;
            c = &pp->save.stuff[pp->alttype].garg_items[idx];
            v = *c;
            if (d) {
                v += d;
                if (v < -1)
                    v = -1;
                else if (v > lbl_00129B78[idx])
                    v = lbl_00129B78[idx];
                *c = v;
                pp->save_backup.stuff[pp->alttype].garg_items[idx] = v;
            }
            sprintf(buf, lbl_0011FBC0, v);
            DrawText(-box_cx[i], 0x152, 1, 0xffffff, buf);
        }
    }
}

extern int skip_wave, auto_exit_flag, recorded_wave;
extern float restore_pos[4][3];
void SaveStage(int exitidx, int player, float *pos);

void set_advance(int *var, int inc, int max)
{
    int i;
    struct player *pp;

    menu_set_int(var, inc, max);
    if (inc >= 998 && inc <= 999) {
        switch (*var) {
        case 0:
            skip_wave = 2;
            auto_exit_flag = 1;
            for (i = 0; i < 4; i++) {
                if (players[i].state) {
                    restore_pos[i][0] = players[i].objgrp.worldmat[3][0];
                    restore_pos[i][1] = players[i].objgrp.worldmat[3][1];
                    restore_pos[i][2] = players[i].objgrp.worldmat[3][2];
                }
            }
            break;
        case 1:
            skip_wave = 1;
            auto_exit_flag = 1;
            break;
        case 2:
            skip_wave = -1;
            auto_exit_flag = 1;
            break;
        case 3:
            if (recorded_wave < 0) {
                for (i = 0, pp = players; i < 4; i++, pp++)
                    if (pp->state)
                        break;
                skip_wave = 3;
                SaveStage(-1, i, pp->objgrp.worldmat[3]);
                auto_exit_flag = 1;
            } else {
                skip_wave = 13;
                auto_exit_flag = 1;
            }
            break;
        case 4:
            skip_wave = 12;
            auto_exit_flag = 1;
            break;
        }
    }
}

extern char *level_data;
extern int TowerWave;
extern int lbl_00BCDC00;              /* an unnamed game global: a tower flag */
#define lbl_00BD4D44 (Options.startwave) /* Options.startwave (0xBD4D44): the menu's wave */
int PrevWorldLevel(int);
int NextWorldLevel(int);
void LoadWorldData(int);

void set_wave(int *var, int inc, int max)
{
    char buf[64];

    switch (inc) {
    case 0:
        sprintf(buf, lbl_0011FBC4, level_data + 8, level_data + 0x14);
        *(int *)DrawTextScaled(menu_text_x, menu_text_y, menu_text_font, menu_text_color, menu_text_scale, buf) |= 0x40000;
        break;
    case -1:
        LoadWorldData(lbl_00BD4D44 = PrevWorldLevel(0));
        break;
    case 1:
        LoadWorldData(lbl_00BD4D44 = NextWorldLevel(0));
        break;
    case -2:
        LoadWorldData(lbl_00BD4D44 = PrevWorldLevel(-1));
        break;
    case 2:
        LoadWorldData(lbl_00BD4D44 = NextWorldLevel(-1));
        break;
    case 998:
    case 999:
        if (lbl_00BD4D44 == TowerWave)
            lbl_00BCDC00 = 1;
        else
            skip_wave = lbl_00BD4D44 + 0x10000;
        break;
    }
}

int MBGetTexMipK(void);
void MBSetTexMipK(int k);

void set_mipk(int *var, int inc, int max)
{
    char buf[64];
    int k = MBGetTexMipK();

    switch (inc) {
    case 0:
        sprintf(buf, lbl_0011FBCC, k);
        *(int *)DrawTextScaled(menu_text_x, menu_text_y, menu_text_font, menu_text_color, menu_text_scale, buf) |= 0x40000;
        break;
    case -2:
    case -1:
    case 1:
    case 2:
        k += inc * inc * inc * 4;
        if (k < -256)
            k = -256;
        else if (k > 256)
            k = 256;
        MBSetTexMipK(k);
        break;
    }
}