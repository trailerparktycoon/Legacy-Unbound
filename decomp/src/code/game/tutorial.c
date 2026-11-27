/* code\game\tutorial.c: the in-game help messages, help_displayed to DoHelp
 * (0x88C70-0x898F0), the whole file's text. help_displayed,
 * set_help_displayed and msg_width take register arguments, so they and
 * their caller NewHelp have to share this unit. */
#include "game/tutorial.h"
#include "shared/player.h"

/* the file's static tables keep their lbl_ names in the asm data:
 * border_names[5], text_colors[5] and helptab (PDB statics, -0x5A4F8 from
 * their PDB addresses like announcer_interval_tab) */
#define border_names lbl_00129EBC
#define text_colors lbl_00129ED0
#define helptab lbl_00129EE8

typedef struct HELPTAB {
    int reduce;                 /* 0x0 */
    int pause;                  /* 0x4 */
    int pri;                    /* 0x8 */
    int freq;                   /* 0xC: 0 always, 1 and other once, 2 once a player */
    int msg;                    /* 0x10 */
    int idx;                    /* 0x14: < 0 for a multi-line message */
    int sound;                  /* 0x18 */
} HELPTAB;

extern char *border_names[5];
extern unsigned int text_colors[5];
extern HELPTAB helptab[];
extern int announcer_interval_tab[6];
extern unsigned short box_cx[4];

extern int vb_elapsed;
extern int paused;
extern int optmenu_active;
extern int messagebox_state;
extern int lbl_00134218;
extern int lbl_00BEDBD8;
extern int game_mode;
extern int language;
extern int low_res;
extern unsigned __int64 AuxLevels;

unsigned int MBSetFontFlags(unsigned int flags);
int StringTextWidth(int msg, int idx, float scale);
int StringTextHeight(int msg, int idx, int dy, float scale);
int StringTextNum(int msg);
char *GetStringText(int msg, int idx, int *font);
char *GetStringListText(int list, int idx1, int idx2, int *font);
int GetStringListMsg(int list, int idx1);
float SetDrawStringScale(float scale);
float RestoreDrawStringScale(void);
void DrawStringText(int x, int y, int font, int color, int msg, int idx, ...);
void DrawStringTextMulti(int x, int y, int dy, int font, int color, int msg, ...);
void DrawStringTextMLines(int x, int y, int dy, int font, int color, int msg, ...);
void get_screen_text_pos(int num, int *XXX, int *YYY, float *attnpos);
struct blitinst *MBOX_NewBlit(char *name, int x, int y);
void MBBlitSetSize(struct blitinst *blit, int width, int height);
void MBBlitSetAlpha(struct blitinst *blit, unsigned int alpha);
void MBBlitSetHide(struct blitinst *blit, int hide);
void MBRemoveBlit(struct blitinst *blit);
void AudioExp(int player, int type, int lv);
void AudioHelp(int player, int sound, int sound2);

/* 0x100 when every player in play (or player pidx) has seen help num, with
 * the seen flags of those that have ORed in. */
static int help_displayed(int num, int pidx)
{
    int ret;
    int i;
    int first;
    int last;

    ret = 0x100;
    if (pidx < 0) {
        first = 0;
        last = 3;
    } else {
        first = pidx;
        last = pidx;
    }
    for (i = first; i <= last; i++) {
        struct player *pl = &players[i];
        if (pl->state) {
            if (pl->save.help_disp[num])
                ret |= pl->save.help_disp[num];
            else
                ret &= 0xff;
        }
    }
    return ret;
}

static void set_help_displayed(int num, int pidx)
{
    int i;
    int first;
    int last;

    if (pidx < 0) {
        first = 0;
        last = 3;
    } else {
        first = pidx;
        last = pidx;
    }
    for (i = first; i <= last; i++) {
        struct player *pl = &players[i];
        if (pl->state)
            pl->save.help_disp[num] |= 0x11;
    }
}

/* The width of help num's text, widened for the messages that name the
 * player's colour and class. */
static int msg_width(int num, int pnum)
{
    HELPTAB *ht;
    int w;
    int w2;

    ht = &helptab[num];
    w = StringTextWidth(ht->msg, ht->idx, 1.0f);
    if (num == 0x32 || num == 0x59 || num == 0x5D) {
        w2 = StringTextWidth(3, players[help_player].alttype, 1.0f)
           + StringTextWidth(2, help_player, 1.0f) + 12;
        if (language == 1)
            w2 += 20;
        if (w2 > w)
            return w2;
    } else if (num == 0x65 && language == 1) {
        int alt = players[help_player].alttype;
        int dx1 = StringTextWidth(2, help_player, 1.0f);
        int dx2 = StringTextWidth(3, alt, 1.0f);
        w2 = StringTextWidth(0x18, 1, 1.0f) + dx2 + dx1 + 20;
        if (w2 > w)
            return w2;
    }
    return w;
}

void InitHelp(void)
{
    int i;

    help_testflag = 0;
    for (i = 0; i < 4; i++)
        help_border[i] = 0;
    help = 0;
    help_flag = 0;
    help_interval = 0;
    help_interval_idx = 0;
    help_lang = 0;
    num_helps = 0x100;
}

void write_text(void)
{
    int y;
    char *classtext;
    int alttype;
    int pcolor;
    char *txp;
    unsigned int oldflags;
    int fntc;
    int fntx;
    int lv10;
    int dx1;
    int dx2;
    int msg;
    int idx;
    char *ctext;
    int x;
    int dy;
    HELPTAB *ht;

    alttype = players[help_player].alttype;
    pcolor = players[help_player].plyr_color;
    ht = &helptab[help_num];
    y = help_y | 0x1000;
    if ((game_mode & 0x8000) && lbl_00BEDBD8)
        return;
    if (ht->msg < 0)
        return;
    oldflags = MBSetFontFlags(0x2000000);
    if (help_num == 0x65) {
        if (help_lv < 10)
            goto plain;
        lv10 = help_lv / 10;
        if (help_lv == 99)
            txp = GetStringText(0x15, 0, &fntx);
        else
            txp = GetStringListText(0, alttype, lv10 >> 1, &fntx);
        ctext = GetStringText(2, pcolor, &fntc);
        classtext = GetStringText(3, alttype, 0);
        dy = StringTextHeight(0x18, 0, 2, 1.0f) + 2;
        if (language == 1) {
            dx1 = StringTextWidth(2, pcolor, 1.0f);
            dx2 = StringTextWidth(3, alttype, 1.0f);
            x = help_x - (StringTextWidth(0x18, 0, 1.0f) + dx2 + dx1 + 20) / 2;
            DrawStringText(x, y - dy, -1, help_color, 2, pcolor);
            DrawStringText(x + dx1 + 10, y - dy, -1, help_color, 3, alttype);
            DrawStringText(x + dx1 + dx2 + 20, y - dy, -1, help_color, 0x18, 0);
            DrawStringText(-help_x, y, -1, help_color, 0x18, 1, help_lv);
            if (help_lv == 99) {
                msg = 0x15;
                idx = 0;
            } else {
                msg = GetStringListMsg(0, alttype);
                idx = lv10 >> 1;
            }
            dx1 = StringTextWidth(msg, idx, 1.25f);
            x = help_x - (StringTextWidth(0x18, 2, 1.0f) + dx1 + 16) / 2;
            SetDrawStringScale(1.25f);
            DrawStringText(x, y + dy + 2, fntx, help_color, msg, idx);
            RestoreDrawStringScale();
            DrawStringText(x + dx1 + 16, y + dy, -1, help_color, 0x18, 2);
        } else {
            DrawStringText(-help_x, y - dy, -1, help_color, 0x18, 0, ctext, classtext);
            DrawStringText(-help_x, y, -1, help_color, 0x18, 1);
            DrawStringText(-help_x, dy + y, -1, help_color, 0x18, 2, help_lv, txp);
        }
    } else if (help_num == 0x22) {
        DrawStringTextMLines(-help_x, y, 2, -1, help_color, ht->msg, help_lv);
    } else if (help_num == 0x32 || help_num == 0x59 || help_num == 0x5D) {
        ctext = GetStringText(2, pcolor, 0);
        classtext = GetStringText(3, alttype, 0);
        dy = (StringTextHeight(ht->msg, 0, 2, 1.0f) + 2) >> 1;
        if ((players[help_player].atts.special & 0x400) && help_num != 0x5D)
            DrawStringText(-help_x, y - dy, -1, help_color, 4, 0);
        else
            DrawStringText(-help_x, y - dy, help_font, help_color, ht->msg, 0, ctext, classtext);
        DrawStringText(-help_x, dy + y, help_font, help_color, ht->msg, 1);
    } else {
plain:
        if (ht->idx >= 0)
            DrawStringText(-help_x, y, -1, help_color, ht->msg, ht->idx);
        else
            DrawStringTextMulti(-help_x, y, 2, -1, help_color, ht->msg);
    }
    MBSetFontFlags(oldflags);
}

/* Puts up help num for player pnum (< 0 for all, at the screen centre), by
 * pos when given; returns 0 when it is not shown. */
int NewHelp(int num, int pnum, float *pos)
{
    int cy;
    int ys;
    int cx;
    int col;
    int lines;
    int x;
    int y;
    int w;
    int pause;
    HELPTAB *ht;

    ht = &helptab[num];
    if (num < 0 || num >= num_helps || ht->msg < 0 || lbl_00134218)
        return 0;
    ys = low_res ? 12 : 8;
    if (language == 1)
        ys = 14;
    switch (ht->freq) {
    case 0:
        break;
    case 1:
        if (help_displayed(num, -1) & 0xF)
            return 0;
        break;
    case 2:
        if (help_displayed(num, pnum))
            return 0;
        break;
    default:
        if (help_displayed(num, -1) & 0x100)
            return 0;
        break;
    }
    if (help_flag && helptab[help_num].pri >= helptab[num].pri)
        return 0;
    if ((num <= 0x1C || (num >= 0x2C && num <= 0x2D) || num == 0x37 || num == 0x50)
        && game_mode != 0x8006 && game_mode != 0x8003 && help_interval > 0)
        return 0;
    col = pnum;
    if (pnum < 0) {
        col = 4;
        pnum = 0;
    }
    help_lang = 0;
    if (pos) {
        get_screen_text_pos(0, &cx, &cy, pos);
        cy -= 0x3E;
    } else if (pnum >= 0) {
        cx = box_cx[pnum];
        cy = 0xFA;
    } else {
        cx = 0x100;
        cy = 0xC0;
    }
    if (helptab[num].idx >= 0)
        lines = 1;
    else
        lines = StringTextNum(helptab[num].msg);
    ys = StringTextHeight(helptab[num].msg, helptab[num].idx, ys, 1.0f) + 16;
    y = cy - (ys >> 1);
    if (y < 2) {
        cy += 2 - y;
        y = 2;
    } else if (y + ys > 0x130) {
        cy += 0x130 - y - ys;
        y = 0x130 - ys;
    }
    help_y = cy;
    w = msg_width(num, pnum) + 0x40;
    x = cx - (w >> 1);
    if (x < 0) {
        cx -= x;
        x = 0;
    } else if (x + w > 0x1FF) {
        cx += 0x1FF - x - w;
        x = 0x1FF - w;
    }
    help_x = cx;
    if (help_border[help_lang]) {
        MBRemoveBlit(help_border[help_lang]);
        help_border[help_lang] = 0;
    }
    help_border[help_lang] = MBOX_NewBlit(border_names[col], x, y);
    MBBlitSetSize(help_border[help_lang], w, ys);
    MBBlitSetAlpha(help_border[help_lang], 0x40);
    MBBlitSetHide(help_border[help_lang], 0);
    help_font = 1;
    help_color = text_colors[col];
    help_player = pnum;
    help_num = num;
    help_lv = players[pnum].lv;
    help_flag = 1;
    write_text();
    help_time = lines * 60 + 30;
    switch (helptab[num].freq) {
    case 0:
        break;
    case 2:
        set_help_displayed(num, pnum);
        break;
    default:
        set_help_displayed(num, -1);
        break;
    }
    pause = helptab[num].pause;
    if (game_mode != 0x8003 && !help_testflag && pause != -1)
        help = pause == 1 ? 30 : 0;
    else
        help = 60;
    if (helptab[num].sound) {
        if (num == 0x65 && help_lv >= 10) {
            if (help_lv >= 99)
                AudioExp(pnum, 0, 99);
            else
                AudioExp(pnum, players[pnum].alttype, help_lv);
        } else {
            AudioHelp(pnum, helptab[num].sound, -1);
        }
        if (!(AuxLevels & 0x10)) {
            if (game_mode == 0x8003 || game_mode == 0x8006) {
                help_interval = 60;
            } else {
                help_interval = announcer_interval_tab[help_interval_idx];
                help_interval_idx++;
                if (announcer_interval_tab[help_interval_idx] < 0)
                    help_interval_idx--;
            }
        } else {
            help_interval = 0;
        }
    }
    return -1;
}

/* Counts the help timers down and keeps the message drawn; the message
 * goes when its time runs out, at once when no player is in play. */
void DoHelp(void)
{
    int elapsed;
    int i;

    elapsed = vb_elapsed;
    if (!paused) {
        help_interval -= elapsed;
        if (help_interval < 0)
            help_interval = 0;
    }

    for (i = 0; i < 4; i++) {
        int state = players[i].state;
        if (state == 1 || state == 2 || state == 3 || state == 5)
            break;
    }
    if (i == 4)
        help_time = 0;

    if (!help_flag)
        return;

    if (optmenu_active || messagebox_state > 0 || lbl_00134218) {
        if (help_border[help_lang])
            MBBlitSetHide(help_border[help_lang], 1);
    } else if (paused) {
        if (help_time > 0) {
            write_text();
            if (help_border[help_lang])
                MBBlitSetHide(help_border[help_lang], 0);
        }
    } else {
        help -= elapsed;
        if (help < 0)
            help = 0;
        help_time -= elapsed;
        if (help_time > 0) {
            write_text();
            if (help_border[help_lang])
                MBBlitSetHide(help_border[help_lang], 0);
        } else {
            for (i = 0; i < 3; i++) {
                if (help_border[i]) {
                    MBRemoveBlit(help_border[i]);
                    help_border[i] = 0;
                }
            }
            help_flag = 0;
            help = 0;
            help_testflag = 0;
        }
    }
}
