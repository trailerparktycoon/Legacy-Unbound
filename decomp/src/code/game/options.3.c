/* code\game\options.c, third part: 0x5E380-0x5E6C0
 * (start_optmenu_nostack and remove_optmenu), with the .data of the menu
 * tables and layout constants. */
#include "shared/gdl_static.h"
#include "game/options.h"
#include "shared/mb_node.h"
#include "game/atree.h"

struct TEXDEF;
struct atreelist;
struct atreeheader;

/* .data, 0x120FB0-0x1210B8 (was src/data/code/game/options.c). The menu
 * layout constants are file statics in the PDB, and start_optmenu_nostack
 * schedules its loads of them as statics; statics.txt exports them. */
extern char lbl_00120F80[];
extern char lbl_00120F90[];
extern char lbl_00120F9C[];
extern char lbl_00120FA4[];

OPTMENU_ENTRY audio_options_entries[4] = {
    {lbl_00120F80, 0x17, 0x34, 0, 0x0, 0, 0, 0, 0},
    {lbl_00120F90, 0x18, 0x34, 0, 0x0, 0, 0, 0, 0},
    {lbl_00120F9C, 0x19, 0x0, lbl_00120FA4, 0x0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0x0, 0, 0, 0, 0},
}; /* type not in the PDB; OPTMENU_ENTRY (game/options.h), as C uses it */
int OPTMENU_FADE = 40;
int OPTMENU_FADE_HOLD = 5;
GDL_STATIC int OPTMENU_FONT = 6;
GDL_STATIC int OPTMENU_MARGIN_X = 64;
GDL_STATIC int OPTMENU_MARGIN_Y = 64;
int OPTMENU_MARGIN_TITLE = 58;
int OPTMENU_MARGIN_PLAYER = 34;
GDL_STATIC float OPTMENU_SCROLLZ = 63900.0f;
GDL_STATIC int OPTMENU_ICON_TIME = 15;
int titlemenu_rgb_off[0x3] = {180, 50, 10};
int titlemenu_rgb_on[0x3] = {255, 255, 255};
int titlemenu_rgb_hi[0x3] = {130, 0, 234};
int optmenu_rgb_off[0x3] = {92, 26, 3};
int optmenu_rgb_on[0x3] = {255, 255, 255};
int optmenu_rgb_hi[0x3] = {130, 0, 234};
int optmenu_rgb_text[0x3] = {255, 255, 255};

/* Communal: the loaded powerup models (items.19.c uses it the same way). */
extern struct atreelist *lbl_00BD12C4;
extern char lbl_00123020[];             /* "FONT32GAR0" */
extern char lbl_0012302C[];             /* "ICON_ARROW" */

int MBOX_FindTexture(char *name, struct TEXDEF **tex);
struct mbnode *MBNewNode(struct mbnode *parent, float (*mat)[4], int type);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
struct atreeheader *AtreeMatch(struct atreelist *list, char *desc, int warn);
struct anode *AtreeInit(struct atreeheader *atreeheader, struct atree *atree, char *prefix,
                        unsigned int flags);
void AtreeDelete(struct atree *atree);
void MBNodeSetParent(struct mbnode *node, struct mbnode *newparent);
struct mbnode *MBRemoveNode(struct mbnode *node, int delchildren);
int FontHeight(int font, float scale);
int MBSetFont(int index);
void MBSetFontScaleSpace(float scale_x, float scale_y);
int MBFontStringWidth(char *ss);
struct blitinst *MBOX_NewBlitSized(char *name, int x, int y, int w, int h);
int MBBlitGetTex(struct blitinst *blit);
void MBBlitSetZ(struct blitinst *blit, float z);
struct blitinst *MBRemoveBlit(struct blitinst *blit);

void start_optmenu_nostack(OPTMENU *menu, int pidx)
{
    int i;
    int h;
    int w;
    int fh;
    int n;
    struct atreeheader *hdr;

    i = 0;
    h = 0;
    if (pidx >= -1)
        menu->pidx = pidx;
    menu->texidx = (menu->flags & 0x80) ? MBOX_FindTexture(lbl_00123020, 0) : 0;
    if (!menu->nentries) {
        for (n = 0; menu->entries[n].desc; n++)
            ;
        menu->nentries = n;
    }
    if (menu->icondesc) {
        menu->icon = MBNewNode(0, 0, 0);
        MBTreeSetFlags(menu->icon, 8, 0);
        hdr = AtreeMatch(lbl_00BD12C4, lbl_0012302C, 0);
        menu->icontree.root = AtreeInit(hdr, &menu->icontree, 0, 0);
        if (menu->icontree.root && menu->icontree.root->node)
            MBNodeSetParent(menu->icontree.root->node, menu->icon);
    } else {
        menu->icon = 0;
    }
    if (menu->icon) {
        menu->icon->scale[0] = 1.0f;
        menu->icon->scale[1] = 1.0f;
        menu->icon->scale[2] = 1.0f;
    }
    menu->icont = OPTMENU_ICON_TIME;
    menu->icony = 0;
    menu->active = -1;
    menu->finish = 0;
    menu->timer = 0;
    if (menu->height <= 0) {
        fh = FontHeight(OPTMENU_FONT, menu->scale);
        for (n = 0; n < menu->nentries; n++)
            h += menu->entries[n].dy + fh;
        menu->height = h;
    }
    if (menu->width <= 0) {
        w = 0;
        MBSetFont(OPTMENU_FONT);
        MBSetFontScaleSpace(menu->scale, menu->scale);
        for (i = 0; i < menu->nentries; i++) {
            n = MBFontStringWidth(menu->entries[i].desc);
            if (n > w)
                w = n;
        }
        MBSetFontScaleSpace(1.0f, 1.0f);
        menu->width = w;
    }
    if (menu->y == -1)
        menu->y = 192 - menu->height / 2;
    else if (menu->y < 0)
        menu->y = -menu->y - menu->height / 2;
    if (menu->blitdesc) {
        if (menu->blitw < 0)
            menu->blitw = menu->width + OPTMENU_MARGIN_X * 2;
        if (menu->blith < 0)
            menu->blith = menu->height + OPTMENU_MARGIN_Y * 2;
        if (menu->blitx < 0)
            menu->blitx = 256 - menu->blitw / 2;
        if (menu->blity < 0)
            menu->blity = 192 - menu->blith / 2;
        menu->blit = MBOX_NewBlitSized(menu->blitdesc, menu->blitx, menu->blity, menu->blitw,
                                       menu->blith);
        MBBlitSetZ(menu->blit, OPTMENU_SCROLLZ);
    } else {
        menu->blit = 0;
    }
    if (menu->burndesc) {
        menu->burn = MBOX_NewBlitSized(menu->burndesc, menu->burnx, menu->burny, menu->burnw,
                                       menu->burnh);
        menu->burntex = MBBlitGetTex(menu->burn);
        MBBlitSetZ(menu->blit, OPTMENU_SCROLLZ - 1.0);
    } else {
        menu->burn = 0;
    }
}

void remove_optmenu(OPTMENU *menu)
{
    AtreeDelete(&menu->icontree);
    if (menu->icon)
        menu->icon = MBRemoveNode(menu->icon, 1);
    if (menu->blit)
        menu->blit = MBRemoveBlit(menu->blit);
    if (menu->burn)
        menu->burn = MBRemoveBlit(menu->burn);
    menu->active = 0;
    menu->finish = 0;
}
