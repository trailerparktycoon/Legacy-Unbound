/* code\game\options.c from the hints on (0x5DE30-0x61387), as one source the
 * options units from .4.c on include, each keeping the functions in its .text
 * range (cc.py drops the copies of the others). Compiling them together gives
 * the PDB's register-argument statics (next_*_hint and start_optmenu take eax,
 * end_optmenu `now` in ebx, hide_optmenu and the audio sliders esi,
 * do_audiomenu edi, finish_optmenu ecx) the conventions their callers use;
 * statics.txt exports the ones asm still calls. The statics only DoOptions
 * calls sit under auto_inline(off), as the original calls them. DoOptions
 * (options.10.c) and show_optmenu (options.9.c) are non-matching units, so
 * the matching build keeps their asm. start_optmenu_nostack, remove_optmenu
 * (options.3.c) and OptionsDone (options.2.c) are their own units. */
#include "shared/gdl_static.h"
#include "game/options.h"
#include "game/memcard.h"
#include "shared/mb_node.h"
#include "game/atree.h"
#include "shared/player.h"
#include "shared/playercontrol.h"
#include "mb/mb_window.h"

struct blitinst;
struct atreelist;

typedef struct AUDIO_SLIDER {
    int vol;                                 /* 0x00 */
    struct blitinst *left;                   /* 0x04 */
    struct blitinst *bar_gray;               /* 0x08 */
    struct blitinst *bar_pink;               /* 0x0C */
    struct blitinst *marker;                 /* 0x10 */
    struct blitinst *right;                  /* 0x14 */
} AUDIO_SLIDER;

/* opt_ctlblit's entries (type not in the PDB). */
typedef struct OPT_CTLBLIT {
    char *name;
    int x;
    int y;
    int w;
    int h;
    struct blitinst *blit;
} OPT_CTLBLIT;

/* The file's .bss (0x1368E0-0x1369F0, PDB order). The unit that defines
 * OPTIONS_OWN_BSS owns it with the PDB's file statics static (statics.txt
 * exports them); the others see externs. Statics no C here uses are global,
 * or cl would drop them and move the rest. */
#ifdef OPTIONS_OWN_BSS
#define OPT_STATIC GDL_STATIC
#define OPT_GLOBAL
#define OPT_ZERO = 0
#define OPT_ZEROS = {0}
#else
#define OPT_STATIC extern
#define OPT_GLOBAL extern
#define OPT_ZERO
#define OPT_ZEROS
#endif
OPT_STATIC OPTMENU *options_stack[4] OPT_ZEROS;
OPT_GLOBAL int screen_dx OPT_ZERO;
OPT_STATIC unsigned int vb_elapsed_menu OPT_ZERO;
OPT_STATIC int sfx_sound_count OPT_ZERO;
OPT_STATIC int control_style OPT_ZERO;
OPT_STATIC AUDIO_SLIDER music_slider OPT_ZEROS;
OPT_GLOBAL int screen_dy OPT_ZERO;
OPT_GLOBAL char tbuf_00136920[0x40] OPT_ZEROS;
OPT_STATIC AUDIO_SLIDER sfx_slider OPT_ZEROS;
OPT_GLOBAL int optmenu_active OPT_ZERO;
OPT_GLOBAL int optmenu_disable OPT_ZERO;
OPT_STATIC int optmenu_abortall OPT_ZERO;
OPT_GLOBAL int OPTMENU_SHADOW OPT_ZERO;
OPT_GLOBAL int OPTMSG_SHADOW OPT_ZERO;
OPT_STATIC int optmenu_rgb_ctls[3] OPT_ZEROS;
OPT_GLOBAL int hint_submenu OPT_ZERO;
OPT_STATIC int general_hint_num OPT_ZERO;
OPT_STATIC int boss_hint_num OPT_ZERO;
OPT_STATIC int boss_hint_pass OPT_ZERO;
OPT_STATIC int legend_hint_num OPT_ZERO;
OPT_STATIC int legend_hint_pass OPT_ZERO;
OPT_STATIC int rune_hint_num OPT_ZERO;
OPT_STATIC int rune_hint_pass OPT_ZERO;
OPT_GLOBAL unsigned int hint_general_entries[0xa] OPT_ZEROS;
OPT_STATIC int OPTMENU_VOL_DY OPT_ZERO;
OPT_GLOBAL int titlemenu_startgame OPT_ZERO;
OPT_GLOBAL int titlemenu_changed OPT_ZERO;
OPT_STATIC int hints_inited OPT_ZERO;

/* options.c .data (src/data units). */
extern int options_level;
extern int general_hint_index;
extern int boss_hint_index;
extern int legend_hint_index;
extern int rune_hint_index;
extern int rune_idx_table[13];
extern int OPTMENU_FONT;
extern int OPTAUDIO_VOL_WIDTH;
extern int OPTAUDIO_VOL_HEIGHT;
extern int slider_dxl;
extern int slider_dxr;
extern int ctl_label_pos[16][3];
extern OPT_CTLBLIT opt_ctlblit[3];
extern int OPTCTL_FONT;
extern float OPTCTL_SCALE;
extern int OPTCTL_DY;
extern OPTMENU title_options;
extern OPTMENU tower_menu;
extern OPTMENU game_menu;
extern OPTMENU hint_menu;
extern OPTMENU audio_options;
extern int lbl_00123058;                /* OPTMENU_FINISH_FRAMES (PDB .data+0xCDB0) */
#define OPTMENU_FINISH_FRAMES lbl_00123058
extern char lbl_00123038[];             /* "options stack overflow" style FatalErrorC text */
extern char lbl_0012305C[];
extern char lbl_00123114[];             /* the slider blit names */
extern char lbl_00123120[];
extern char lbl_0012312C[];
extern char lbl_00123138[];
extern char lbl_00123148[];
extern char lbl_001232AC[];             /* the screen-adjust frame texture */

/* Other files. */
extern unsigned __int64 AuxLevels;
extern int vb_elapsed_ctl;
extern unsigned int lbl_00BEAF50[4];    /* JoyEdges, each pad's new presses (controls_whole.c) */
extern unsigned int lbl_00BEAD80;
extern int lbl_00BEAEE0;                /* JoyAnyEdge (PDB +0x0 of the run at OptionEdges - 0x30) */
/* JoyAnyLevel: the high word of OptionEdges (0xBEAEF0, 8 bytes). */
extern unsigned __int64 OptionEdges;
#define lbl_00BEAEF4 (((int *)&OptionEdges)[1])
#define JoyAnyEdge lbl_00BEAEE0
#define JoyAnyLevel lbl_00BEAEF4
extern int active_players;
extern int game_mode;
extern int game_wave;
extern int TowerWave;
extern int lbl_00BD4C00;                /* CurWorld */
#define CurWorld lbl_00BD4C00
extern int WorldOrder[];
extern int stringtext_dy;
extern int button_u_tex;
extern int button_l_tex;
extern int button_r_tex;
extern int button_d_tex;

extern int OPTMENU_FADE;
extern int OPTMENU_ICON_TIME;
extern int OPTMENU_FADE_HOLD;
extern int OPTMENU_MARGIN_TITLE;
extern int OPTMENU_MARGIN_PLAYER;
extern int optmenu_rgb_text[3];
extern int optmenu_choice_twice;
extern float optmenu_icon_z;
extern float msg_scale;
extern float optplyr_scale;
extern float hilite_scale;
extern int hilite_tex;
extern int button_tri_tex;
extern int button_x_tex;
extern int button_o_tex;
extern char lbl_00123098[];             /* show_optmenu's strings */
extern char lbl_001230A8[];
extern char lbl_001230AC[];
extern char lbl_001230B0[];
extern char lbl_001230B4[];
extern char lbl_001230CC[];
extern char lbl_001230D4[];
extern char lbl_001230DC[];
extern char lbl_001230E4[];
extern char lbl_001230EC[];
extern char lbl_001230F4[];
extern char lbl_001230FC[];
extern char lbl_00123104[];
extern char lbl_0012310C[];

/* mb_font.h's FontMessage, up to the field show_optmenu sets. */
struct FontMessage {
    unsigned int Flags;
    int X;
    int Y;
    float Z;
    char *String;
    float ScaleX;
    float ScaleX_sp;
    float ScaleY;
    float ScaleY_sp;
    short Font;
    short AltTex;
    unsigned int argb;
};

#include "game/fontmsg.h"
struct FontMessage *MBDrawText(int x, int y, char *str);
unsigned int MBSetFontFlags(unsigned int flags);
unsigned int MBSetFontColor(unsigned int color);
unsigned int MBSetFontAlpha(unsigned int alpha);
void MBSetFontScale(float scale_x, float scale_y);
void MBSetFontScaleSpace(float scale_x, float scale_y);
int MBSetFont(int index);
int FontStringWidth(char *s, int font, float scale);
void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);
void MBScreenToWorld(float *world, float *screen);
void CopyMat3(float (*src)[4], float (*dst)[4]);
void PitchMat3(float angle, float (*uv)[4]);
int AnimateATree(struct atree *atree, int nextseq, int interrupt);
void MBBlitSetTex(struct blitinst *blit, int texidx, int texadd);
int sprintf(char *buf, const char *fmt, ...);

void FatalErrorC(const char *str, unsigned int color);
int AnyPlayerHasAllGargItems(int garg);
int ScrollTextListNum(int list, int sub, int idx);
int WorldOpen(int wld);
int PlayerHasShard(int pidx, int wldidx);
int PlayerHasLegendItem(int pidx, int wldidx);
int PlayerHasRune(int pidx, int runeidx);
void start_optmenu_nostack(OPTMENU *menu, int pidx);
void remove_optmenu(OPTMENU *menu);
void show_optmenu(OPTMENU *menu);
void AtreeDelete(struct atree *atree);
struct mbnode *MBRemoveNode(struct mbnode *node, int delchildren);
struct blitinst *MBRemoveBlit(struct blitinst *blit);
struct blitinst *StartFireScroll(char *desc, int mode, int x, int y, int w, int h, float z,
                                 int mirror);
void MBBlitOrder(struct blitinst *blit, struct blitinst *after);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBBlitSetHide(struct blitinst *blit, int hide);
void MBBlitSetPos(struct blitinst *blit, int x, int y, float z);
void MBBlitSetSize(struct blitinst *blit, int width, int height);
void MBBlitSetAlpha(struct blitinst *blit, int alpha);
void MBBlitSetZ(struct blitinst *blit, float z);
struct blitinst *MBOX_NewBlit(char *name, int x, int y);
int MBOX_FindTexture(char *name, struct TEXDEF **tex);
struct blitinst *MBNewTempBlit(int texidx, int x, int y, int w, int h);
int FontHeight(int font, float scale);
void AudioCursorSelect(void);
void AudioBuzzer(void);
void AudioMenuExit(void);
void AudioCursorV(void);
void AudioStopAll(void);
void ClearAllPlayerControls(int mode);
int GetStringListMsg(int list, int idx);
int StringTextWidth(int msg, int line, float scale);
int StringTextHeight(int msg, int line, int n, float scale);
void DrawStringText(int x, int y, int font, unsigned int color, int msg, int line);
float SetDrawStringScale(float scale);
float RestoreDrawStringScale(void);

GDL_STATIC void end_optmenu(int dlevel, int now);
GDL_STATIC void start_optmenu(OPTMENU *menu, int pidx);

#pragma auto_inline(off)

static void next_general_hint(int arg)
{
    if (!arg) {
        general_hint_index = -1;
        general_hint_num = -1;
        return;
    }
    for (;;) {
        if (general_hint_index < 0)
            general_hint_index = 3;
        while (general_hint_index > 0) {
            if (AnyPlayerHasAllGargItems(general_hint_index - 1))
                break;
            general_hint_index--;
            general_hint_num = -1;
        }
        general_hint_num++;
        if (general_hint_num < ScrollTextListNum(1, 3, general_hint_index))
            return;
        general_hint_index--;
        general_hint_num = -1;
    }
}

static void next_boss_hint(int arg)
{
    int i;
    int idx;
    int mask;
    int n;
    int p;
    struct player *pl;

    n = 0;
    if (!arg) {
        boss_hint_index = 0;
        boss_hint_pass = 0;
        return;
    }
    idx = boss_hint_index + 1;
    for (;;) {
        if (idx >= 11) {
            idx %= 11;
            boss_hint_pass = 1;
        }
        if (!idx)
            idx = 1;
        for (i = idx; i < 11; i++) {
            int w = WorldOrder[i];
            if (WorldOpen(w) && (boss_hint_pass || !PlayerHasShard(-1, w)))
                break;
        }
        if (i != 11)
            break;
        if (boss_hint_pass > 1) {
            boss_hint_pass = 1;
            i = 1;
            break;
        }
        boss_hint_pass++;
        idx = 1;
    }
    mask = 1 << WorldOrder[i];
    boss_hint_index = i;
    for (p = 0; p < 4; p++) {
        pl = &players[p];
        if (!n && (pl->save.stuff[pl->alttype].boss_attempt1 & mask))
            n = 1;
        if (pl->save.stuff[pl->alttype].boss_attempt2 & mask)
            n = 2;
    }
    boss_hint_num = n + 1;
}

static void next_legend_hint(int arg)
{
    int i;
    int idx;
    int mask;
    int n;
    int p;
    struct player *pl;

    n = 0;
    if (!arg) {
        legend_hint_index = 0;
        legend_hint_pass = 0;
        return;
    }
    idx = legend_hint_index + 1;
    for (;;) {
        if (idx >= 10) {
            idx %= 10;
            legend_hint_pass = 1;
        }
        if (!idx)
            idx = 1;
        for (i = idx; i < 10; i++) {
            int w = WorldOrder[i];
            if (WorldOpen(w) && (legend_hint_pass || !PlayerHasLegendItem(-1, w)))
                break;
        }
        if (i != 10)
            break;
        if (legend_hint_pass > 1) {
            legend_hint_pass = 1;
            i = 1;
            break;
        }
        legend_hint_pass++;
        idx = 1;
    }
    legend_hint_index = i;
    mask = 1 << WorldOrder[i];
    for (p = 0; p < 4; p++) {
        pl = &players[p];
        if (!n && (pl->save.stuff[pl->alttype].legend_attempt1 & mask))
            n = 1;
        if (pl->save.stuff[pl->alttype].legend_attempt2 & mask)
            n = 2;
    }
    legend_hint_num = n + 1;
}

static void next_rune_hint(int arg)
{
    int i;
    int idx;
    int mask;
    int n;
    int p;
    struct player *pl;

    n = 0;
    if (!arg) {
        rune_hint_pass = 0;
        rune_hint_index = -1;
        return;
    }
    idx = rune_hint_index + 1;
    for (;;) {
        if (idx >= 13) {
            idx %= 13;
            rune_hint_pass = 1;
        }
        for (i = idx; i < 13; i++) {
            if (rune_hint_pass || !PlayerHasRune(-1, rune_idx_table[i] - 1))
                break;
        }
        if (i != 13)
            break;
        if (rune_hint_pass > 1) {
            rune_hint_pass = 1;
            i = 0;
            break;
        }
        rune_hint_pass++;
        idx = 1;
    }
    rune_hint_index = i;
    mask = 1 << (rune_idx_table[i] - 1);
    for (p = 0; p < 4; p++) {
        pl = &players[p];
        if (!n && (pl->save.stuff[pl->alttype].rune_attempt1 & mask))
            n = 1;
        if (pl->save.stuff[pl->alttype].rune_attempt2 & mask)
            n = 2;
    }
    rune_hint_num = n + 1;
}

#pragma auto_inline()

GDL_STATIC void end_optmenu(int dlevel, int now)
{
    OPTMENU *menu;
    OPTMENU *prev;
    int i;

    if (options_level < 0 || !options_stack[options_level])
        FatalErrorC(lbl_0012305C, 0x800000);
    if (now < 0) {
        for (i = 0; i < options_level; i++) {
            if (options_stack[i])
                remove_optmenu(options_stack[i]);
        }
        options_stack[0] = options_stack[options_level];
        options_level = 0;
    }
    menu = options_stack[options_level];
    AtreeDelete(&menu->icontree);
    if (menu->icon)
        menu->icon = MBRemoveNode(menu->icon, 1);
    if (menu->burn)
        menu->burn = MBRemoveBlit(menu->burn);
    if (now <= 0 && (menu->flags & 0x20))
        menu->finish = 1;
    else
        remove_optmenu(menu);
    if (dlevel < 0) {
#ifdef _MSC_VER
        prev = options_stack[--options_level];
#else
        /* Closing the last menu takes options_level to -1, and the
         * original reads options_stack[-1], the word before it. prev is
         * only used while options_level >= 0. */
        --options_level;
        prev = options_level >= 0 ? options_stack[options_level] : 0;
#endif
        if (options_level >= 0)
            optmenu_active = prev->mode;
        else
            optmenu_active = 1;
        if (now <= 0 && menu->blit && (now < 0 || options_level < 0 || !prev->blitdesc)) {
            struct blitinst *scroll = StartFireScroll(menu->blitdesc, -1, menu->blitx,
                                                      menu->blity, menu->blitw, menu->blith,
                                                      0, 0);
            MBBlitOrder(scroll, menu->blit);
            return;
        }
    }
    if (menu->blit)
        menu->blit = MBRemoveBlit(menu->blit);
}

#define OPT_RGB(c) (((c)[0] & 0xff) << 16 | ((c)[1] & 0xff) << 8 | ((c)[2] & 0xff))

void show_optmenu(OPTMENU *menu)
{
    int choice;
    int rgb[3];
    int texidx;
    int drgb[3];
    int ttexidx;
    int sel;
    struct PBGLOBAL *pbg_p = pbg;
    int idx;
    int talttex;
    int alttex;
    float scale;
    int color;
    int y;
    int hilite;
    int dh;
    int alpha;
    int oldflags;
    int tflags;
    OPTMENU_ENTRY *entry;
    int x;
    int i;
    struct FontMessage *msg;
    char *s;

    idx = 0;
    texidx = 0;
    alttex = 0;
    sel = 0;
    alpha = 0;
    if (menu->icon)
        MBTreeClearFlags(menu->icon, 2, 0);
    if (menu->burn)
        MBBlitSetHide(menu->burn, 0);
    if (menu->blit)
        MBBlitSetHide(menu->blit, 0);

    if (menu->flags & 0x40)
        alttex = MBOX_FindTexture(lbl_00123098, 0);

    if (menu->flags & 0x20) {
        if (menu->finish)
            alpha = menu->finish * 255 / OPTMENU_FINISH_FRAMES;
        else if (menu->timer < OPTMENU_FINISH_FRAMES)
            alpha = (OPTMENU_FINISH_FRAMES - menu->timer) * 255 / OPTMENU_FINISH_FRAMES;
    } else if (menu->finish) {
        return;
    }

    if (menu->texidx) {
        if (menu->finish)
            i = 6 - menu->finish * 6 / OPTMENU_FINISH_FRAMES;
        else
            i = (menu->timer - 10) / 2;
        if (i < 0)
            texidx = menu->texidx;
        else if (i < 6)
            texidx = menu->texidx + i;
    }

    if (menu->title && menu->blit) {
        x = -menu->blitx - menu->blitw / 2;
        y = menu->blity + OPTMENU_MARGIN_TITLE;
        if (OPTMENU_SHADOW)
            DrawTextScaled(x + OPTMENU_SHADOW, y + OPTMENU_SHADOW, OPTMENU_FONT, 0,
                           menu->titlescale, menu->title);
        color = OPT_RGB(optmenu_rgb_text);
        msg = DrawTextScaled(x, y, OPTMENU_FONT, color, menu->titlescale, menu->title);
        if (alttex)
            msg->AltTex = alttex;
    }

    if (menu->flags & 0x200)
        alttex = 0;

    oldflags = MBSetFontFlags(0);
    y = menu->y;
    dh = FontHeight(OPTMENU_FONT, menu->scale);
    MBSetFont(OPTMENU_FONT);
    choice = menu->choice;

    for (;;) {
        int ta;

        ta = alpha;
        tflags = menu->flags;
        entry = &menu->entries[idx];
        if (!entry->desc)
            break;
        scale = menu->scale;
        ttexidx = texidx;
        talttex = alttex;
        hilite = 0;
        if (entry->sel < 0 && alpha < 0x80)
            ta = 0x80;
        MBSetFontFlags(0);
        if (idx == choice && entry->sel >= 0) {
            int frac;

            hilite = 1;
            frac = menu->timer % (OPTMENU_FADE * 2 + OPTMENU_FADE_HOLD);
            if (frac > OPTMENU_FADE * 2)
                frac = 0;
            else if (frac > OPTMENU_FADE)
                frac = OPTMENU_FADE * 2 - frac;
            if (optmenu_choice_twice) {
                ta += 127 - (frac * 255 + OPTMENU_FADE - 1) / OPTMENU_FADE / 2;
                if (ta > 255)
                    ta = 255;
                if (hilite_tex > 0)
                    ttexidx = hilite_tex;
                talttex = 0;
                rgb[0] = menu->rgb_hi[0];
                rgb[1] = menu->rgb_hi[1];
                rgb[2] = menu->rgb_hi[2];
                MBSetFontFlags(0x4000);
            } else {
                for (i = 0; i < 3; i++) {
                    drgb[i] = menu->rgb_hi[i] - menu->rgb_on[i];
                    rgb[i] = menu->rgb_on[i] + (drgb[i] * frac + OPTMENU_FADE - 1) / OPTMENU_FADE;
                    rgb[i] = rgb[i] < 0 ? 0 : (rgb[i] > 255 ? 255 : rgb[i]);
                }
                scale *= (frac / (float)OPTMENU_FADE * hilite_scale + 1.0) * menu->scale;
                talttex = 0;
            }
            tflags &= ~0x200;
        } else if (-1 - idx == choice && sel == entry->sel) {
            rgb[0] = menu->rgb_on[0];
            rgb[1] = menu->rgb_on[1];
            rgb[2] = menu->rgb_on[2];
            talttex = 0;
        } else {
            for (i = 0; i < 3; i++) {
                if (talttex && !ttexidx)
                    rgb[i] = 255;
                else
                    rgb[i] = menu->rgb_off[i];
            }
        }
        if ((!talttex || ttexidx) && (tflags & 0x200))
            color = entry->color;
        else
            color = OPT_RGB(rgb);
        MBSetFontAlpha(ta);
        MBSetFontColor(color);
        MBSetFontScale(scale, scale);
        MBSetFontScaleSpace(menu->scale, menu->scale);
        if (sel || (hilite && entry->sel > 0)) {
            x = FontStringWidth(entry->desc, OPTMENU_FONT, menu->scale) + menu->x;
            x += FontStringWidth(lbl_001230A8, OPTMENU_FONT, menu->scale);
            s = entry->desc1;
        } else {
            x = menu->x;
            s = entry->desc;
        }
        msg = MBDrawText(x, y, s);
        if (ttexidx)
            msg->AltTex = ttexidx;
        else if (talttex)
            msg->AltTex = (short)talttex;
        x += FontStringWidth(s, OPTMENU_FONT, menu->scale);
        if (entry->set > 0 && entry->set == sel + 1) {
            msg = MBDrawText(x, y, lbl_001230AC);
            x += FontStringWidth(lbl_001230B0, OPTMENU_FONT, menu->scale);
            if (ttexidx)
                msg->AltTex = ttexidx;
            else if (talttex)
                msg->AltTex = talttex;
        }
        entry->y = y;
        entry->xend = x;
        MBSetFontAlpha(0);
        if (idx == choice && optmenu_choice_twice) {
            choice = -1 - choice;
        } else if (entry->desc1 && !sel) {
            sel = 1;
        } else {
            if (msg)
                y += entry->dy + dh;
            idx++;
            sel = 0;
        }
    }
    MBSetFontScale(1.0f, 1.0f);
    MBSetFontFlags(oldflags);

    if ((menu->flags & 0x10) && menu->pidx >= 0) {
        x = menu->pidx * 100 + 106;
        y = menu->blity + OPTMENU_MARGIN_PLAYER;
        sprintf(tbuf_00136920, lbl_001230B4, menu->pidx + 1);
        color = OPT_RGB(optmenu_rgb_text);
        msg = DrawTextScaled(-x, y, OPTMENU_FONT, color, optplyr_scale, tbuf_00136920);
        if (alttex)
            msg->AltTex = alttex;
    }

    if (menu->icon) {
        float pos[4];
        float dpitch;

        dpitch = (menu->choice & 1) ? 3.141592654 : 0.0;
        x = menu->x;
        if (x < 0)
            x = -x - menu->width / 2;
        y = menu->entries[menu->choice].y + dh / 2;
        if (!menu->icont) {
            if (y != menu->icony) {
                y = menu->icony;
                menu->icont = 1;
            }
        } else if (menu->icont < OPTMENU_ICON_TIME) {
            int t = menu->icont + vb_elapsed_menu;

            y = (y - menu->icony) * t / OPTMENU_ICON_TIME + menu->icony;
            dpitch += t * 3.141592654 / OPTMENU_ICON_TIME;
            menu->icont = t;
        } else {
            menu->icony = y;
            menu->icont = 0;
        }
        pos[0] = menu->icondx + x;
        pos[1] = y;
        pos[2] = optmenu_icon_z;
        MBScreenToWorld(menu->icon->mat[3], pos);
        scale = menu->iconscale;
        menu->icon->scale[0] = scale;
        menu->icon->scale[1] = scale;
        menu->icon->scale[2] = scale;
        CopyMat3(((MBV_WINDOW *)pbg_p->cwin_p)->icamera, menu->icon->mat);
        PitchMat3(dpitch, menu->icon->mat);
        AnimateATree(&menu->icontree, 0, 0);
    }

    if (menu->burn)
        MBBlitSetTex(menu->burn, menu->burntex, (menu->timer >> 3) % 5);

    if ((menu->flags & 0xf) && !menu->finish) {
        int dx;
        int bx;
        char *str;
        int n;
        int sz;
        int w;

        n = 0;
        for (i = 0; i < 4; i++)
            if (menu->flags & (1 << i))
                n++;
        n++;
        dx = 0x200 / n;
        y = menu->msgy;
        x = 0;
        sz = msg_scale * 32.0f;
        color = OPT_RGB(optmenu_rgb_text);
        if (menu->flags & 1) {
            x += dx;
            if (OPTMSG_SHADOW)
                DrawTextScaled(-x - OPTMSG_SHADOW, y + OPTMSG_SHADOW, OPTMENU_FONT, 0,
                               msg_scale, lbl_001230CC);
            msg = DrawTextScaled(-x, y, OPTMENU_FONT, color, msg_scale, lbl_001230D4);
            if (alttex)
                msg->AltTex = alttex;
            w = FontStringWidth(lbl_001230DC, OPTMENU_FONT, msg_scale);
            bx = x - w / 2 - sz - 4;
            MBNewTempBlit(button_tri_tex, bx, y, sz, sz);
        }
        if (menu->flags & 4) {
            x += dx;
            if (OPTMSG_SHADOW)
                DrawTextScaled(-x - OPTMSG_SHADOW, y + OPTMSG_SHADOW, OPTMENU_FONT, 0,
                               msg_scale, lbl_001230E4);
            msg = DrawTextScaled(-x, y, OPTMENU_FONT, color, msg_scale, lbl_001230EC);
            if (alttex)
                msg->AltTex = alttex;
            w = FontStringWidth(lbl_001230F4, OPTMENU_FONT, msg_scale);
            bx = x - w / 2 - sz - 4;
            MBNewTempBlit(button_l_tex, bx - sz, y, sz, sz);
            MBNewTempBlit(button_r_tex, bx, y, sz, sz);
        }
        if (menu->flags & 2) {
            str = (menu->flags & 0x102) == 0x102 ? lbl_001230FC : lbl_00123104;
            x += dx;
            if (OPTMSG_SHADOW)
                DrawTextScaled(-x - OPTMSG_SHADOW, y + OPTMSG_SHADOW, OPTMENU_FONT, 0,
                               msg_scale, str);
            msg = DrawTextScaled(-x, y, OPTMENU_FONT, color, msg_scale, str);
            if (alttex)
                msg->AltTex = alttex;
            w = FontStringWidth(str, OPTMENU_FONT, msg_scale);
            bx = x - w / 2 - sz - 4;
            MBNewTempBlit(button_x_tex, bx, y, sz, sz);
        }
        if (menu->flags & 8) {
            x += dx;
            if (OPTMSG_SHADOW)
                DrawTextScaled(-x - OPTMSG_SHADOW, y + OPTMSG_SHADOW, OPTMENU_FONT, 0,
                               msg_scale, lbl_0012310C);
            msg = DrawTextScaled(-x, y, OPTMENU_FONT, color, msg_scale, lbl_0012310C);
            if (alttex)
                msg->AltTex = alttex;
            w = FontStringWidth(lbl_0012310C, OPTMENU_FONT, msg_scale);
            x = x - w / 2 - sz - 4;
            MBNewTempBlit(button_o_tex, x, y, sz, sz);
        }
    }
}

#pragma auto_inline(off)

GDL_STATIC void hide_optmenu(OPTMENU *menu)
{
    if (menu->icon)
        MBTreeSetFlags(menu->icon, 2, 0);
    if (menu->burn)
        MBBlitSetHide(menu->burn, 1);
    if (menu->blit)
        MBBlitSetHide(menu->blit, 1);
}

#pragma auto_inline()

static void update_options_time(void)
{
    if (AuxLevels & 8) {
        if ((lbl_00BEAF50[0] & 0x2000000) || (lbl_00BEAD80 & 0x1000000))
            vb_elapsed_menu = 2;
        else
            vb_elapsed_menu = 0;
    } else {
        vb_elapsed_menu = vb_elapsed_ctl;
    }
}

int do_optmenu(OPTMENU *menu, int changeok)
{
    int edges;
    int levels;
    int old;
    int n;
    int t;

    if (AuxLevels & 8)
        t = ((lbl_00BEAF50[0] & 0x2000000) || (lbl_00BEAD80 & 0x1000000)) ? 2 : 0;
    else
        t = vb_elapsed_ctl;
    menu->timer += t;
    vb_elapsed_menu = t;
    if (menu->pidx >= 0) {
        edges = PlayerControl[menu->pidx].edges;
        levels = PlayerControl[menu->pidx].levels;
    } else {
        edges = JoyAnyEdge;
        levels = JoyAnyLevel;
    }
    if (!menu->nentries) {
        for (n = 0; menu->entries[n].desc; n++)
            ;
        menu->nentries = n;
    }
    while (menu->entries[menu->choice].sel < 0)
        menu->choice++;
    if (menu->choice >= menu->nentries)
        menu->choice = 0;
    if (menu->pidx >= 0 && !(active_players & (1 << menu->pidx)))
        optmenu_abortall = 1;
    else if (menu->mode != 2 && !menu->title)
        optmenu_abortall = 0;
    if (optmenu_abortall)
        return -2;
    if (edges & 0x2040000) {
        if (menu->entries[menu->choice].sel >= 0) {
            if (menu->flags & 0x400)
                AudioCursorSelect();
            return menu->entries[menu->choice].arg;
        }
        AudioBuzzer();
        return 0;
    }
    if (edges & 0x8080000) {
        if (menu->flags & 0x800)
            AudioMenuExit();
        return -1;
    }
    if (edges & 0x1000000)
        return 2;
    if (edges & 0x10000003)
        return 3;
    if (edges & 0x2000000c)
        return 4;
    if (changeok && menu->entries->desc) {
        if (edges & 0x800000c0) {
            old = menu->choice;
            do {
                if (++menu->choice >= menu->nentries)
                    menu->choice = 0;
            } while (menu->choice != old && menu->entries[menu->choice].sel < 0);
            AudioCursorV();
            return 1;
        }
        if (edges & 0x40000030) {
            old = menu->choice;
            do {
                if (--menu->choice < 0)
                    menu->choice = menu->nentries - 1;
            } while (menu->choice != old && menu->entries[menu->choice].sel < 0);
            AudioCursorV();
            return 1;
        }
    } else {
        if (edges & 0x40000030)
            return 7;
        if (edges & 0x800000c0)
            return 8;
    }
    if (levels & 0x10000003)
        return 5;
    if (levels & 0x2000000c)
        return 6;
    if (levels & 0x40000030)
        return 9;
    return (levels & 0x800000c0) ? 10 : 0;
}

#pragma auto_inline(off)

GDL_STATIC void start_audioslider(AUDIO_SLIDER *slider)
{
    slider->bar_gray = MBOX_NewBlit(lbl_00123114, 0, 0);
    slider->bar_pink = MBOX_NewBlit(lbl_00123120, 0, 0);
    slider->left = MBOX_NewBlit(lbl_0012312C, 0, 0);
    slider->right = MBOX_NewBlit(lbl_00123138, 0, 0);
    slider->marker = MBOX_NewBlit(lbl_00123148, 0, 0);
    MBBlitSetHide(slider->left, 1);
    MBBlitSetHide(slider->right, 1);
    MBBlitSetHide(slider->bar_gray, 1);
    MBBlitSetHide(slider->bar_pink, 1);
    MBBlitSetHide(slider->marker, 1);
}

GDL_STATIC void start_audiomenu(void)
{
    music_slider.vol = GamePrefs.music_volume;
    sfx_slider.vol = GamePrefs.sfx_volume;
    start_audioslider(&music_slider);
    start_audioslider(&sfx_slider);
    sfx_sound_count = 0;
}

#pragma auto_inline()

static void end_audioslider(AUDIO_SLIDER *slider)
{
    slider->bar_gray = MBRemoveBlit(slider->bar_gray);
    slider->bar_pink = MBRemoveBlit(slider->bar_pink);
    slider->left = MBRemoveBlit(slider->left);
    slider->right = MBRemoveBlit(slider->right);
    slider->marker = MBRemoveBlit(slider->marker);
}

#pragma auto_inline(off)

GDL_STATIC void end_audiomenu(void)
{
    end_audioslider(&music_slider);
    end_audioslider(&sfx_slider);
}

GDL_STATIC void position_audioslider(AUDIO_SLIDER *slider, int x, int y, int w, int h, int a)
{
    int dx;

    dx = slider->vol * w / 255;
    if (dx < 1)
        dx = 1;
    MBBlitSetHide(slider->left, 0);
    MBBlitSetHide(slider->right, 0);
    MBBlitSetHide(slider->bar_gray, 0);
    MBBlitSetHide(slider->bar_pink, 0);
    MBBlitSetHide(slider->marker, 0);
    MBBlitSetPos(slider->left, x + slider_dxl, y, -1.0f);
    MBBlitSetPos(slider->right, x + slider_dxr + w, y, -1.0f);
    MBBlitSetPos(slider->bar_gray, x, y + 11, -1.0f);
    MBBlitSetSize(slider->bar_gray, w, 32);
    MBBlitSetPos(slider->bar_pink, x, y + 15, -1.0f);
    MBBlitSetSize(slider->bar_pink, dx, 32);
    MBBlitSetPos(slider->marker, x + dx - 20, y + 2, -1.0f);
    MBBlitSetAlpha(slider->left, a * 100);
    MBBlitSetAlpha(slider->right, a * 100);
    MBBlitSetAlpha(slider->bar_gray, a * 150);
    MBBlitSetAlpha(slider->bar_pink, a * 160);
    MBBlitSetAlpha(slider->marker, a * 100);
}

static void do_audiomenu(OPTMENU *menu)
{
    int dh;
    int i;
    OPTMENU_ENTRY *e;

    i = 0;
    dh = FontHeight(OPTMENU_FONT, menu->scale);
    e = menu->entries;
    sfx_sound_count += vb_elapsed_menu;
    for (; e->desc; e = &menu->entries[++i]) {
        int a = i != menu->choice;
        switch (e->arg) {
        case 0x17:
            position_audioslider(&music_slider, menu->x, e->y + OPTMENU_VOL_DY + dh,
                                 OPTAUDIO_VOL_WIDTH, OPTAUDIO_VOL_HEIGHT, a);
            break;
        case 0x18:
            position_audioslider(&sfx_slider, menu->x, e->y + OPTMENU_VOL_DY + dh,
                                 OPTAUDIO_VOL_WIDTH, OPTAUDIO_VOL_HEIGHT, a);
            break;
        case 0x19:
            e->set = GamePrefs.mono_stereo + 1;
            e->sel = GamePrefs.mono_stereo;
            break;
        }
    }
}

GDL_STATIC void start_controlsmenu(void)
{
    int i;

    for (i = 0; i < 3; i++) {
        opt_ctlblit[i].blit = MBOX_NewBlit(opt_ctlblit[i].name, opt_ctlblit[i].x, opt_ctlblit[i].y);
        MBBlitSetSize(opt_ctlblit[i].blit, opt_ctlblit[i].w, opt_ctlblit[i].h);
    }
}

#pragma auto_inline()

static void end_controlsmenu(void)
{
    int i;

    for (i = 0; i < 3; i++) {
        if (opt_ctlblit[i].blit)
            opt_ctlblit[i].blit = MBRemoveBlit(opt_ctlblit[i].blit);
    }
}

#pragma auto_inline(off)

GDL_STATIC void do_controlsmenu(OPTMENU *menu, int p)
{
    int c;
    int h;
    int i;
    int w;
    int x;
    int str; /* a message number (GetStringListMsg) */

    if (p < 0)
        return;
    c = control_style;
    for (i = 0; i < 3; i++) {
        MBBlitSetPos(opt_ctlblit[i].blit, opt_ctlblit[i].x, opt_ctlblit[i].y, -1.0f);
        MBBlitSetSize(opt_ctlblit[i].blit, opt_ctlblit[i].w, opt_ctlblit[i].h);
    }
    SetDrawStringScale(OPTCTL_SCALE);
    stringtext_dy = OPTCTL_DY;
    for (i = 0; i < 16; i++) {
        str = GetStringListMsg(3, c);
        w = StringTextWidth(str, i, OPTCTL_SCALE);
        h = StringTextHeight(str, i, -1, OPTCTL_SCALE);
        if (ctl_label_pos[i][0] == 1)
            x = -256 - ctl_label_pos[i][1];
        else if (ctl_label_pos[i][0] == 2)
            x = w / 2 - ctl_label_pos[i][1] - 256;
        else
            x = -256 - w / 2 - ctl_label_pos[i][1];
        DrawStringText(x, ctl_label_pos[i][2] - h / 2, OPTCTL_FONT,
                       (optmenu_rgb_ctls[0] & 0xff) << 16 | (optmenu_rgb_ctls[1] & 0xff) << 8 |
                           (optmenu_rgb_ctls[2] & 0xff),
                       str, i);
    }
    RestoreDrawStringScale();
    stringtext_dy = 0;
}

#pragma auto_inline()

static struct blitinst *NewTempBlitZ(int texidx, int x, int y, int w, int h, float z)
{
    struct blitinst *blit = MBNewTempBlit(texidx, x, y, w, h);
    if (blit)
        MBBlitSetZ(blit, z);
    return blit;
}

#pragma auto_inline(off)

GDL_STATIC void do_screenmenu(void)
{
    int tex = MBOX_FindTexture(lbl_001232AC, 0);

    NewTempBlitZ(tex, 1, 1, 16, 2, 1.0f);
    NewTempBlitZ(tex, 1, 1, 2, 16, 1.0f);
    NewTempBlitZ(tex, 0x1ef, 1, 16, 2, 1.0f);
    NewTempBlitZ(tex, 0x1fd, 1, 2, 16, 1.0f);
    NewTempBlitZ(tex, 1, 0x17d, 16, 2, 1.0f);
    NewTempBlitZ(tex, 1, 0x16f, 2, 16, 1.0f);
    NewTempBlitZ(tex, 0x1ef, 0x17d, 16, 2, 1.0f);
    NewTempBlitZ(tex, 0x1fd, 0x16f, 2, 16, 1.0f);
    NewTempBlitZ(tex, 0xf0, 0xbf, 32, 2, 1.0f);
    NewTempBlitZ(tex, 0xff, 0xb0, 2, 32, 1.0f);
    NewTempBlitZ(button_u_tex, 0xf0, 0x90, 32, 32, 1.0f);
    NewTempBlitZ(button_l_tex, 0xd0, 0xb0, 32, 32, 1.0f);
    NewTempBlitZ(button_r_tex, 0x110, 0xb0, 32, 32, 1.0f);
    NewTempBlitZ(button_d_tex, 0xf0, 0xd0, 32, 32, 1.0f);
}

#pragma auto_inline()

int TitleMenu(int y)
{
    int r = 0;

    title_menu.y = y;
    if (titlemenu_startgame && !optmenu_active)
        return 2;
    if (optmenu_active == 2) {
        if (titlemenu_changed) {
            r = 1;
            titlemenu_changed = 0;
        }
    } else if (optmenu_active) {
        r = 1;
    }
    return r;
}

void TitleMenuEnd(void)
{
    if (optmenu_active)
        end_optmenu(-1, 1);
    titlemenu_startgame = 0;
}

GDL_STATIC void start_optmenu(OPTMENU *menu, int pidx)
{
    ClearAllPlayerControls(2);
    if (menu) {
        if (options_level >= 0)
            end_optmenu(1, 0);
        options_level++;
    } else {
        end_optmenu(-1, 0);
        if (options_level < 0)
            return;
        menu = options_stack[options_level];
    }
    if (options_level >= 4)
        FatalErrorC(lbl_00123038, 0x800000);
    options_stack[options_level] = menu;
    optmenu_active = menu->mode;
    start_optmenu_nostack(menu, pidx);
    menu->active = options_level + 1;
}

#pragma optimize("a", on)
void end_all_optmenus(void)
{
    OPTMENU *menu;

    while (options_level >= 0) {
        if (!options_stack[options_level])
            FatalErrorC(lbl_0012305C, 0x800000);
        menu = options_stack[options_level];
        AtreeDelete(&menu->icontree);
        if (menu->icon)
            menu->icon = MBRemoveNode(menu->icon, 1);
        if (menu->burn)
            menu->burn = MBRemoveBlit(menu->burn);
        AtreeDelete(&menu->icontree);
        if (menu->icon)
            menu->icon = MBRemoveNode(menu->icon, 1);
        if (menu->blit)
            menu->blit = MBRemoveBlit(menu->blit);
        if (menu->burn)
            menu->burn = MBRemoveBlit(menu->burn);
        menu->active = 0;
        menu->finish = 0;
        if (--options_level >= 0)
            optmenu_active = options_stack[options_level]->mode;
        else
            optmenu_active = 1;
        if (menu->blit)
            menu->blit = MBRemoveBlit(menu->blit);
    }
}
#pragma optimize("a", off)

#pragma auto_inline(off)

#define CLEAR_OPTIONS()                                                            do {                                                                               int i_;                                                                        for (i_ = 0; i_ < 4; i_++)                                                         options_stack[i_] = 0;                                                     optmenu_active = 0;                                                        } while (0)

/* OPTMENU_FINISH_FRAMES is a file static in the PDB. */
#pragma optimize("a", on)
GDL_STATIC int finish_optmenu(OPTMENU *menu, int now)
{
    if (menu->active && menu->finish) {
        if ((menu->finish += vb_elapsed_menu) <= OPTMENU_FINISH_FRAMES && !now) {
            show_optmenu(menu);
            return 1;
        }
        remove_optmenu(menu);
        if (optmenu_active == 1)
            CLEAR_OPTIONS();
        return 0;
    }
    if (optmenu_active == 1)
        CLEAR_OPTIONS();
    return 0;
}
#pragma optimize("a", off)

#pragma auto_inline()

int OptionsStart(int pidx)
{
    int i;
    OPTMENU_ENTRY *e;

    if (!optmenu_active) {
        optmenu_abortall = 0;
        switch (game_mode) {
        case 0x4010:
            if (game_wave == TowerWave) {
                start_optmenu(&tower_menu, pidx);
            } else {
                start_optmenu(&game_menu, pidx);
                e = game_menu.entries;
                for (i = 0; e->desc; e = &game_menu.entries[++i]) {
                    if (e->arg == 0x26)
                        e->sel = (CurWorld == 12) ? -1 : 0;
                }
            }
            AudioStopAll();
            break;
        case 0x8009:
            start_optmenu(&title_options, pidx);
            break;
        default:
            break;
        }
        if (optmenu_active)
            AudioCursorSelect();
    }
    return optmenu_active;
}
/* The menus DoOptions moves between (options.c .data). */
extern OPTMENU tower_options;
extern OPTMENU game_options;
extern OPTMENU gameoption_options;
extern OPTMENU compass_options;
extern OPTMENU controls_options;
extern OPTMENU controlstyle_options;
extern OPTMENU control_rumble_options;
extern OPTMENU control_autoaim_options;
extern OPTMENU control_autoattack_options;
extern OPTMENU quitgame_question;
extern OPTMENU quitlevel_question;
extern OPTMENU difficulty_options;
extern OPTMENU multiplayer_options;
extern OPTMENU hint_general_menu;
extern char lbl_00122510[][16];         /* the control style names */
extern char lbl_001232B8[];             /* the general hints title */
extern int lbl_00136A4C;                /* attract.c's demo state */
extern int lbl_00134218;                /* a movie or cut scene is up */
extern int lbl_00BCDC00;                /* the tower quit flag menu.5.c also sets */
extern int lbl_00BD4CF0;                /* start_of_stage */
extern int controller_lost;
extern int full_screen_inventory_up;
extern int quit_game;
extern int stringtext_y;

int ServeFireScroll(void);
int SumnerActive(void);
void ControllerMessageBox(void);
void draw_fullscreen_inventory(void);
void end_fullscreen_inventory(void);
void LowerBGMusic(float time, float amt);
void controls_remove_active_player(int plyr);
void init_player_select(int fromtower);
void init_shop(int frommenu);
void AudioCursorH(void);
void AudioVolSfx(int change);
void AudioTuneUpdateVol(int vol);
void AudioPlayerStart(int player);
void player_save_controls(int idx);
int ScrollTextListMax(int sidx, int list);
char *GetScrollText(int sidx, int msg, int idx, int *font);
void SumnerHintsDeActivate(int pidx);
void DrawScrollListText(int sidx, int x, int y, int dy, int font, int color, int list, int msg,
                        int idx);

int DoOptions(void)
{
    int pidx;
    int noabortaudio;
    int fscroll;
    int res;
    OPTMENU *menu;
    OPTMENU_ENTRY *e;
    int i;
    int r;
    int dir;
    int color;
    int y;
    int msg;
    char start = 0;

    res = 0;
    noabortaudio = 0;
    update_options_time();
    fscroll = ServeFireScroll();
    if (!optmenu_active && !optmenu_disable && lbl_00136A4C < 0 &&
        (game_mode != 0x4010 || !lbl_00BD4CF0)) {
        for (i = 0; i < 4; i++) {
            if (players[i].state == 1) {
                if (((PlayerControl[i].edges & 0x40000) || (controller_lost & (1 << i))) &&
                    !lbl_00134218 && !SumnerActive()) {
                    start = 1;
                    if (game_mode != 0x8009 && game_mode != 0x4010) {
                        start = 0;
                        if (optmenu_active)
                            break;
                        optmenu_abortall = 0;
                    }
                } else {
                    start = 0;
                }
                if (start && OptionsStart(i))
                    break;
            }
        }
    }
    if (!start && controller_lost) {
        if ((game_mode == 0x4010 || game_mode == 0x400c) && !optmenu_active)
            return fscroll;
        ControllerMessageBox();
    }
    if (!optmenu_active)
        return fscroll;
    if (optmenu_active == 1)
        return finish_optmenu(options_stack[0], 0);
    if (options_level > 0 && options_stack[options_level - 1])
        finish_optmenu(options_stack[options_level - 1], 0);
    if (options_level < 3 && options_stack[options_level + 1])
        finish_optmenu(options_stack[options_level + 1], 0);
    menu = options_stack[options_level];
    pidx = menu->pidx;
    if (full_screen_inventory_up) {
        draw_fullscreen_inventory();
        r = do_optmenu(menu, 0);
        hide_optmenu(menu);
        if (r == -1 || r == -2 || r == 15)
            end_fullscreen_inventory();
        return 1;
    }
    if (optmenu_active != 2 || !fscroll) {
        show_optmenu(menu);
        res = do_optmenu(menu, 1);
    }
    e = &menu->entries[menu->choice];
    LowerBGMusic(0.1f, -1.0f);
    switch (optmenu_active) {
    case 2:
        if (AuxLevels & 4)
            res = 11;
        switch (res) {
        case 1:
            titlemenu_changed = 1;
            break;
        case 12:
            AudioCursorSelect();
            start_optmenu(&title_options, pidx);
            break;
        case 11:
            titlemenu_startgame = 1;
            end_optmenu(-1, 0);
            break;
        case -2:
        case -1:
            start_optmenu(0, pidx);
            controls_remove_active_player(pidx);
            return 1;
        }
        break;
    case 3:
        switch (res) {
        case 12:
            start_optmenu(&tower_options, pidx);
            break;
        case 13:
            end_all_optmenus();
            init_player_select(1);
            if (pidx >= 0) {
                players[pidx].state = 2;
                players[pidx].mstate = 1;
            }
            break;
        case 14:
            end_all_optmenus();
            AudioCursorSelect();
            init_shop(1);
            break;
        case 15:
            AudioCursorSelect();
            end_all_optmenus();
            init_shop(2);
            break;
        case 37:
            start_optmenu(&quitgame_question, pidx);
            quitgame_question.choice = 0;
            break;
        }
        break;
    case 4:
        switch (res) {
        case 12:
            start_optmenu(&game_options, pidx);
            return 1;
        case 38:
            start_optmenu(&quitlevel_question, pidx);
            quitlevel_question.choice = 0;
            return 1;
        }
        break;
    case 5:
    case 6:
    case 7:
        switch (res) {
        case 17:
            start_optmenu(&audio_options, pidx);
            start_audiomenu();
            break;
        case 16:
            start_optmenu(&gameoption_options, pidx);
            break;
        case 20:
            start_optmenu(&compass_options, pidx);
            compass_options.choice = GamePrefs.compass;
            break;
        case 21:
            start_optmenu(&controls_options, pidx);
            break;
        }
        break;
    case 9:
        switch (res) {
        case 18:
            start_optmenu(&difficulty_options, pidx);
            difficulty_options.choice = GamePrefs.difficulty;
            return 1;
        case 19:
            start_optmenu(&multiplayer_options, pidx);
            multiplayer_options.choice = GamePrefs.multiplayer;
            return 1;
        }
        break;
    case 19:
        if (res == 37) {
            quit_game = 1;
            end_optmenu(-1, -1);
            return 1;
        }
        break;
    case 20:
        if (res == 38) {
            lbl_00BCDC00 = 1;
            end_optmenu(-1, -1);
            return 1;
        }
        break;
    case 8:
        dir = 0;
        LowerBGMusic(0.0f, 1.0f);
        do_audiomenu(menu);
        switch (res) {
        case 3:
        case 5:
            dir = -2;
        case 4:
        case 6:
            dir++;
            switch (e->arg) {
            case 0x17:
                music_slider.vol += vb_elapsed_menu * dir;
                if (music_slider.vol < 0)
                    music_slider.vol = 0;
                else if (music_slider.vol > 255)
                    music_slider.vol = 255;
                AudioSetVolMusic(music_slider.vol);
                AudioTuneUpdateVol(0x80);
                GamePrefs.music_volume = music_slider.vol;
                break;
            case 0x18:
                sfx_slider.vol += vb_elapsed_menu * dir;
                if (sfx_slider.vol < 0)
                    sfx_slider.vol = 0;
                else if (sfx_slider.vol > 255)
                    sfx_slider.vol = 255;
                if (GamePrefs.sfx_volume != sfx_slider.vol) {
                    AudioSetVolSfx(sfx_slider.vol);
                    GamePrefs.sfx_volume = sfx_slider.vol;
                } else if (sfx_sound_count > 15) {
                    AudioVolSfx(1);
                    sfx_sound_count = 0;
                }
                break;
            case 0x19:
                if (res == 3 || res == 4) {
                    AudioCursorH();
                    e->sel ^= 1;
                    GamePrefs.mono_stereo = e->sel;
                    AudioSetStereo(GamePrefs.mono_stereo);
                }
                break;
            }
            break;
        case -2:
        case -1:
            end_audiomenu();
            AudioPlayerStart(pidx);
            noabortaudio = 1;
            break;
        case 0x17:
        case 0x18:
        case 0x19:
            break;
        default:
            if (e->arg == 0x18 && sfx_sound_count > 60) {
                AudioVolSfx(0);
                sfx_sound_count = 0;
            }
            break;
        }
        break;
    case 10:
        for (i = 0; i < menu->nentries; i++) {
            if (i == GamePrefs.difficulty)
                menu->entries[i].set = 1;
            else
                menu->entries[i].set = 0;
        }
        if (res >= 28 && res <= 30) {
            GamePrefs.difficulty = menu->choice;
            AudioPlayerStart(pidx);
        }
        break;
    case 11:
        for (i = 0; i < menu->nentries; i++) {
            if (i == GamePrefs.multiplayer)
                menu->entries[i].set = 1;
            else
                menu->entries[i].set = 0;
        }
        if (res >= 28 && res <= 30) {
            GamePrefs.multiplayer = menu->choice;
            AudioPlayerStart(pidx);
        }
        break;
    case 12:
        for (i = 0; i < menu->nentries; i++) {
            if (i == GamePrefs.compass)
                menu->entries[i].set = 1;
            else
                menu->entries[i].set = 0;
        }
        switch (res) {
        case 31:
            GamePrefs.compass = 1;
            AudioPlayerStart(pidx);
            break;
        case 32:
            GamePrefs.compass = 0;
            AudioPlayerStart(pidx);
            break;
        }
        break;
    case 18:
        dir = 0;
        do_screenmenu();
        switch (res) {
        case 2:
            screen_dx = 0;
            screen_dy = 0;
            pbScreenSetAdjust(0, 0);
            break;
        case 3:
        case 5:
            dir = -2;
        case 4:
        case 6:
            dir++;
            screen_dx += dir * 4;
            if (screen_dx < -128)
                screen_dx = -128;
            else if (screen_dx > 128)
                screen_dx = 128;
            pbScreenSetAdjust(screen_dx, screen_dy);
            break;
        case 7:
        case 9:
            dir = -2;
        case 8:
        case 10:
            dir++;
            screen_dy += dir;
            if (screen_dy < -40)
                screen_dy = -40;
            else if (screen_dy > 40)
                screen_dy = 40;
            pbScreenSetAdjust(screen_dx, screen_dy);
            break;
        case -2:
        case -1:
            pbScreenSetAdjust(GamePrefs.screen_dx, GamePrefs.screen_dy);
            break;
        }
        break;
    case 13:
        switch (res) {
        case 33:
            control_style = PlayerControl[pidx].scheme;
            start_optmenu(&controlstyle_options, pidx);
            start_controlsmenu();
            AudioPlayerStart(pidx);
            break;
        case 34:
            start_optmenu(&control_rumble_options, pidx);
            break;
        case 35:
            start_optmenu(&control_autoaim_options, pidx);
            break;
        case 36:
            start_optmenu(&control_autoattack_options, pidx);
            break;
        case -1:
            player_save_controls(pidx);
            break;
        }
        break;
    case 14:
        dir = 0;
        if (pidx >= 0) {
            menu->entries->desc = lbl_00122510[control_style];
            do_controlsmenu(menu, pidx);
        }
        switch (res) {
        case 3:
            dir = -2;
        case 4:
            dir++;
            if (e->arg == 0x21 && pidx >= 0) {
                i = control_style + dir;
                if (i < 0)
                    i += 3;
                control_style = i % 3;
                AudioCursorH();
            }
            break;
        case -2:
        case 33:
            PlayerControl[pidx].scheme = control_style;
            end_controlsmenu();
            AudioPlayerStart(pidx);
            start_optmenu(0, pidx);
            break;
        case -1:
            return 1;
        }
        break;
    case 15:
        for (i = 0; i < menu->nentries; i++) {
            if (i == PlayerControl[pidx].rumble)
                menu->entries[i].set = 1;
            else
                menu->entries[i].set = 0;
        }
        if (res == 26 || (res > 27 && res <= 30)) {
            PlayerControl[pidx].rumble = menu->choice;
            AudioPlayerStart(pidx);
        }
        break;
    case 16:
        for (i = 0; i < menu->nentries; i++) {
            if (i == !PlayerControl[pidx].autoaim)
                menu->entries[i].set = 1;
            else
                menu->entries[i].set = 0;
        }
        if (res >= 26 && res <= 27) {
            PlayerControl[pidx].autoaim = !menu->choice;
            AudioPlayerStart(pidx);
        }
        break;
    case 17:
        for (i = 0; i < menu->nentries; i++) {
            if (i == !PlayerControl[pidx].autoattack)
                menu->entries[i].set = 1;
            else
                menu->entries[i].set = 0;
        }
        if (res >= 26 && res <= 27) {
            PlayerControl[pidx].autoattack = !menu->choice;
            AudioPlayerStart(pidx);
        }
        break;
    case 22:
        hint_submenu = res;
        switch (res) {
        case 39:
            next_general_hint(1);
            hint_general_menu.title = lbl_001232B8;
            ScrollTextListMax(1, 3);
            start_optmenu(&hint_general_menu, pidx);
            break;
        case 40:
            next_boss_hint(1);
            hint_general_menu.title = GetScrollText(1, 12, boss_hint_index, 0);
            ScrollTextListMax(1, 0);
            start_optmenu(&hint_general_menu, pidx);
            break;
        case 41:
            next_legend_hint(1);
            hint_general_menu.title = GetScrollText(1, 40, legend_hint_index, 0);
            ScrollTextListMax(1, 2);
            start_optmenu(&hint_general_menu, pidx);
            break;
        case 42:
            next_rune_hint(1);
            hint_general_menu.title = GetScrollText(1, 27, rune_idx_table[rune_hint_index] - 1, 0);
            ScrollTextListMax(1, 1);
            start_optmenu(&hint_general_menu, pidx);
            break;
        case -2:
        case -1:
            SumnerHintsDeActivate(pidx);
            break;
        }
        break;
    case 23:
        color = OPT_RGB(menu->rgb_off);
        SetDrawStringScale(menu->scale);
        switch (hint_submenu) {
        case 39:
            DrawScrollListText(1, -256, -hint_general_menu.y, 0, 6, color, 3, general_hint_index,
                               general_hint_num);
            break;
        case 40:
            y = 0x70;
            for (i = 0; i < boss_hint_num; i++) {
                DrawScrollListText(1, -256, y, 0, 6, color, 0, boss_hint_index, i);
                y = stringtext_y + 16;
            }
            break;
        case 41:
            y = 0x70;
            for (i = 0; i < legend_hint_num; i++) {
                DrawScrollListText(1, -256, y, 0, 6, color, 2, legend_hint_index, i);
                y = stringtext_y + 16;
            }
            break;
        case 42:
            y = 0x70;
            msg = rune_idx_table[rune_hint_index] - 1;
            for (i = 0; i < rune_hint_num; i++) {
                DrawScrollListText(1, -256, y, 0, 6, color, 1, msg, i);
                y = stringtext_y;
            }
            break;
        }
        RestoreDrawStringScale();
        break;
    }
    if (res == -1 || res == -2) {
        start_optmenu(0, pidx);
        if (!noabortaudio)
            AudioMenuExit();
    }
    return 1;
}
void TitleMenuInit(int pidx)
{
    optmenu_abortall = 0;
    start_optmenu(&title_menu, pidx);
}

int HintMenu(int pidx)
{
    if (pidx < 0) {
        hints_inited = 0;
        return 0;
    }
    if (optmenu_active)
        return 0;
    if (!hints_inited) {
        hints_inited = 1;
        general_hint_index = -1;
        general_hint_num = -1;
    }
    boss_hint_index = 0;
    boss_hint_pass = 0;
    legend_hint_index = 0;
    legend_hint_pass = 0;
    rune_hint_pass = 0;
    rune_hint_index = -1;
    optmenu_abortall = 0;
    start_optmenu(&hint_menu, pidx);
    return 1;
}
