/* code\game\player.c, seventh part: 0x65210-0x65A10 (_UserYes and
 * _set_hidden_player, the name codes that pick a hidden character or
 * grant powerups). */
#include "game/player.h"
#include <stddef.h>
#include "shared/gamedefs.h"

/* a name code that turns the player into a hidden character */
struct plyr_hiddenchar {
    int color;                                   /* 0x00 */
    int type;                                    /* 0x04 */
    char code[8];                                /* 0x08 */
    char desc[16];                               /* 0x10 */
    int locked;                                  /* 0x20 */
}; /* 0x24 */

/* a name code that grants a powerup or a stock of something */
struct plyr_hiddencode {
    char code[8];                                /* 0x00 */
    int type;                                    /* 0x08 */
    float value;                                 /* 0x0C */
    int props;                                   /* 0x10 */
}; /* 0x14 */

extern struct plyr_hiddenchar lbl_00124510[27];
extern struct plyr_hiddencode lbl_001248E0[27];
extern char *player_sumner_desc;
extern int codes_enabled;

extern char lbl_00124A4C[];
extern char lbl_00124A54[];
extern char lbl_00124A58[];
extern char lbl_00124A60[];
extern char lbl_00124A68[];
extern char lbl_00124A70[];
extern char lbl_00124A7C[];
extern char lbl_00124A80[];
extern char lbl_00124A88[];
extern char lbl_00124A90[];
extern char lbl_00124A9C[];
extern char lbl_00124AA8[];
extern char lbl_00124AB0[];
extern char lbl_00124AB8[];
extern char lbl_00124AC0[];
extern char lbl_00124AD8[];
extern char lbl_00124AE0[];
extern char lbl_00124AEC[];
extern char lbl_00124B18[];
extern char lbl_00124B20[];
extern char lbl_00124B28[];
extern char lbl_00124B30[];
extern char lbl_00124B38[];
extern char lbl_00124B44[];
extern char lbl_00124B50[];
extern char lbl_00124B58[];
extern char lbl_00124B60[];
extern char lbl_00124B68[];

#define NUM_HIDDENCHAR (sizeof(lbl_00124510) / sizeof(lbl_00124510[0]))
#define NUM_HIDDENCODE (sizeof(lbl_001248E0) / sizeof(lbl_001248E0[0]))

int strncmp(const char *a, const char *b, size_t n);
void *memset(void *p, int c, size_t n);
int rand(void);
int any(unsigned int mask);
int any_level(unsigned int mask);
void ReadControls(void);
void ControlsUpdate(void);
int GetUserDialogResponse(char *msg, char **choices, int n);
void PlayerAddPowerup(struct player *pp, int type, float value, int properties,
                      float duration);

int UserYes(char *msg)
{
    char *choices[2];

    choices[0] = lbl_00124A4C;
    choices[1] = lbl_00124A54;
    return GetUserDialogResponse(msg, choices, 2) == 0;
}

int set_hidden_player(struct player *pp)
{
    int found;
    int idx;
    int mask;
    char *choices[2];
    char *ok;
    int i;
    int j;

    mask = 0;
    found = 0;
    idx = -1;
    if (!strncmp(pp->save.name, lbl_00124A58, 6)) {
        found = 1;
        idx = 16;
    }
    if ((!strncmp(pp->save.name, lbl_00124A60, 6) ||
         !strncmp(pp->save.name, lbl_00124A68, 6) ||
         !strncmp(pp->save.name, lbl_00124A70, 6)) &&
        any_level(0x100000) && any_level(0x400000)) {
        ok = lbl_00124A7C;
        found = 1;
        while (!any(0x10000000)) {
            ReadControls();
            ControlsUpdate();
            if (any(0x20000000) || any(0x40000000) || any(0x80000000)) {
                found = 0;
                AudioCursorSelect();
            }
        }
        while (!any(0x20000000)) {
            ReadControls();
            ControlsUpdate();
            if (any(0x10000000) || any(0x40000000) || any(0x80000000)) {
                found = 0;
                AudioCursorSelect();
            }
        }
        if (found) {
            if (UserYes(lbl_00124A80))
                found = 1;
            else
                found = 0;
            if (found) {
                if (UserYes(lbl_00124A88))
                    Options.fly = 1;
                if (UserYes(lbl_00124A90))
                    Options.unlimited = 3;
                if (UserYes(lbl_00124A9C))
                    Options.no_damage = 1;
                if (UserYes(lbl_00124AA8))
                    pp->shards = 0xFFFF;
                if (UserYes(lbl_00124AB0))
                    pp->runes = 0xFFFF;
                if (UserYes(lbl_00124AB8))
                    mask = -1;
                if (UserYes(lbl_00124AC0)) {
                    while (!any(0x80000000)) {
                        if (any(0x40000000)) {
                            idx++;
                            if (idx >= 0 && idx < NUM_HIDDENCHAR)
                                GetUserDialogResponse(lbl_00124510[idx].code, &ok, 1);
                            if (idx >= NUM_HIDDENCHAR) {
                                idx = (rand() & 0xFF) % NUM_HIDDENCHAR;
                                GetUserDialogResponse(lbl_00124AD8, &ok, 1);
                                break;
                            }
                        }
                        ReadControls();
                        ControlsUpdate();
                    }
                }
                if (UserYes(lbl_00124AE0)) {
                    for (i = 0; i < 16; i++) {
                        for (j = 0; j < 14; j++)
                            pp->save.waves[pp->alttype][j] = 0xFF;
                        memset(pp->save.stuff[i].crystals, -1, 32);
                        pp->save.stuff[pp->alttype].legend_items = 0xFFFF;
                        pp->save.stuff[pp->alttype].garg_items[0] = -1;
                        pp->save.stuff[pp->alttype].garg_items[1] = -1;
                        pp->save.stuff[pp->alttype].garg_items[2] = -1;
                    }
                }
                GetUserDialogResponse(lbl_00124AEC, &ok, 1);
            }
        }
    }
    if (any_level(0x100000) && any_level(0x400000)) {
        if (!strncmp(pp->save.name, lbl_00124B18, 6)) {
            found = 1;
            idx = (rand() & 0xFF) % NUM_HIDDENCHAR;
            mask = rand();
        }
        if (!strncmp(pp->save.name, lbl_00124B20, 6)) {
            found = 1;
            idx = 5;
            mask = rand();
        }
        if (!strncmp(pp->save.name, lbl_00124B28, 6)) {
            found = 1;
            idx = 1;
            mask = rand();
            choices[0] = lbl_00124A4C;
            choices[1] = lbl_00124A54;
            if (!GetUserDialogResponse(lbl_00124B30, choices, 2))
                Options.fly = 1;
            choices[0] = lbl_00124A4C;
            choices[1] = lbl_00124A54;
            if (!GetUserDialogResponse(lbl_00124B38, choices, 2))
                Options.unlimited = 3;
            choices[0] = lbl_00124A4C;
            choices[1] = lbl_00124A54;
            if (!GetUserDialogResponse(lbl_00124B44, choices, 2))
                Options.no_damage = 1;
            choices[0] = lbl_00124A4C;
            choices[1] = lbl_00124A54;
            if (!GetUserDialogResponse(lbl_00124B50, choices, 2))
                pp->shards = 0xFFFF;
            choices[0] = lbl_00124A4C;
            choices[1] = lbl_00124A54;
            if (!GetUserDialogResponse(lbl_00124B58, choices, 2))
                pp->runes = 0xFFFF;
            choices[0] = lbl_00124A4C;
            choices[1] = lbl_00124A54;
            if (!GetUserDialogResponse(lbl_00124B60, choices, 2))
                mask = -1;
            for (i = 0; i < 16; i++) {
                for (j = 0; j < 14; j++)
                    pp->save.waves[pp->alttype][j] = 0xFF;
                memset(pp->save.stuff[i].crystals, -1, 32);
                pp->save.stuff[pp->alttype].garg_items[0] = -1;
                pp->save.stuff[pp->alttype].garg_items[1] = -1;
                pp->save.stuff[pp->alttype].garg_items[2] = -1;
                pp->save.stuff[pp->alttype].legend_items = 0xFFFF;
            }
        }
        if (!strncmp(pp->save.name, lbl_00124B68, 6)) {
            found = 1;
            idx = 23;
            mask = rand();
        }
    }
    if (pp->hidden) {
        if (pp->hidden == player_sumner_desc) {
            pp->type = 2;
            pp->alttype = 2;
            return 0;
        }
        return 1;
    }
    for (i = 0; i < NUM_HIDDENCHAR; i++) {
        if ((!strncmp(pp->save.name, lbl_00124510[i].code, 6) &&
             (!lbl_00124510[i].locked || codes_enabled > 1)) ||
            (found && idx == i)) {
            pp->plyr_color = lbl_00124510[i].color;
            pp->alttype = lbl_00124510[i].type;
            pp->hidden = lbl_00124510[i].desc;
            return 1;
        }
    }
    for (i = 0; i < NUM_HIDDENCODE; i++) {
        if (!strncmp(pp->save.name, lbl_001248E0[i].code, 6) || (mask & (1 << i))) {
            switch (lbl_001248E0[i].type) {
            case 1:
                pp->gold = (int)lbl_001248E0[i].value;
                break;
            case 2:
                pp->keys = (int)lbl_001248E0[i].value;
                break;
            case 4:
                pp->numpotions = (int)lbl_001248E0[i].value;
                break;
            default:
                PlayerAddPowerup(pp, lbl_001248E0[i].type, lbl_001248E0[i].value,
                                 lbl_001248E0[i].props, -1.0f);
                if (lbl_001248E0[i].type == 9)
                    pp->atts.special |= lbl_001248E0[i].props;
                break;
            }
        }
    }
    return 0;
}
