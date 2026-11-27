/* code\game\select.c, do_sel_menu (0x760E0): parked draft, compiled by the
 * non-matching unit select.8.c (SELECT_3_DRAFT), which includes
 * select_7_whole.c first. Block layout matches once case 4 comes last;
 * it still differs in frame slots: the original keeps y at esp+0x10 below
 * scale and puts the -64 - xpos temp in the mode parameter slot, while cl
 * here puts one local above tbuf and shares the scale slot. Writing
 * -64 - xp inline (instead of x = -64 - xp) came closer, 4560 bytes
 * against 4524. useable_class takes pp in edx, so a unit needs the
 * whole-file pattern (it has landed, in select_7_whole.c).
 *
 * matching select-08 (parked after 5 compiles; unit would be select.8.c
 * including select_7_whole.c, which compiles the draft fine): the original
 * keeps the -64 - xp value (and, in cases 9/14, the 'mode == 14' flag) in
 * the dead mode parameter slot, and evaluates the y argument before it.
 * Variants tried: x local, 4592 bytes; -64 - xp inline everywhere, 4480
 * (frame right, 44 short); mode = -64 - xp (outside 9/14; save is mode
 * there), 4560, also with the assignment inside the first call's argument.
 * None gets the slot and the argument order together. */
#ifdef SELECT_3_DRAFT
#include "shared/player.h"
#include "game/memcard.h"
#include "game/select.h"

#include "game/fontmsg.h"
void MBNewTempBlit(int texidx, int x, int y, int w, int h);

extern int sel_xpos[4];
extern int sel_confirm_y;
extern int sel_msg_dy;
extern float sel_msg_scale;
extern int sel_namemsg_y;
extern int sel_vmumsg_dy;
extern int sel_msg_font;
extern int save_file_size;
extern struct sel_menu sel_menus[4];
extern int button_d_tex, button_u_tex, button_r_tex, button_l_tex;
extern int button_tri_tex, button_x_tex;
extern int lbl_00136240;                         /* demo mode */

extern char lbl_001260E4[], lbl_001260F0[], lbl_001260FC[], lbl_0012610C[];
extern char lbl_00126118[], lbl_00126120[], lbl_00126128[], lbl_00126130[];
extern char lbl_00126138[], lbl_00126140[], lbl_00126148[], lbl_00126150[];
extern char lbl_00126158[], lbl_00126160[], lbl_0012616C[], lbl_00126178[];
extern char lbl_00126184[], lbl_00126190[], lbl_00126198[], lbl_0012619C[];
extern char lbl_001261A4[], lbl_001261B0[], lbl_001261BC[], lbl_001261C8[];
extern char lbl_001261D4[], lbl_001261E0[], lbl_001261EC[], lbl_001261F4[];
extern char lbl_00126200[], lbl_0012620C[], lbl_0012621C[], lbl_00126228[];
extern char lbl_00126234[], lbl_00126244[], lbl_00126250[], lbl_0012625C[];
extern char lbl_00126268[], lbl_00126274[], lbl_00126280[], lbl_0012628C[];
extern char lbl_00126294[], lbl_001262A0[], lbl_001262B0[], lbl_001262C0[];
extern char lbl_001262CC[], lbl_001262D4[], lbl_001262DC[], lbl_001262EC[];
extern char lbl_001262F4[], lbl_00126300[], lbl_00126308[], lbl_00126310[];
extern char lbl_0012631C[], lbl_00126328[], lbl_00126330[], lbl_0012633C[];
extern char lbl_00126348[], lbl_00126354[], lbl_00126360[], lbl_0012636C[];
extern char lbl_0012637C[], lbl_00126384[], lbl_00126390[], lbl_00126398[];
extern char lbl_001263A4[], lbl_001263B0[], lbl_001263C0[], lbl_001263CC[];
extern char lbl_001263D8[], lbl_001263E8[], lbl_001263F4[], lbl_00126400[];
extern char lbl_0012640C[], lbl_00126414[], lbl_00126420[], lbl_00126430[];
extern char lbl_0012643C[], lbl_00126448[], lbl_00126454[], lbl_0012645C[];
extern char lbl_00126468[], lbl_00126470[], lbl_0012647C[], lbl_00126488[];
extern char lbl_00126490[], lbl_0012649C[], lbl_001264AC[], lbl_001264B4[];
extern char lbl_001264C0[], lbl_001264C8[], lbl_001264D0[], lbl_001264DC[];
extern char lbl_001264E8[], lbl_001264F4[], lbl_001264FC[], lbl_00126504[];
extern char lbl_00126510[], lbl_0012651C[], lbl_00126524[], lbl_00126530[];
extern char lbl_00126538[], lbl_00126548[], lbl_00126554[], lbl_00126560[];
extern char lbl_0012656C[], lbl_00126578[], lbl_00126588[], lbl_00126590[];

int sel_activate_loadsave(int pidx, int mode);

int useable_class(struct player *pp); /* landed: select.7b.c */

#define WHITE 0xFFFFFF

void do_sel_menu(int pidx, int mode)
{
    char tbuf[32];
    int showback;
    struct player *pp;
    int xp;
    float scale;
    int x;
    int y;
    int save;
    int font;
    int dy;
    int size;

    pp = &players[pidx];
    xp = sel_xpos[pidx];
    scale = sel_msg_scale;
    font = sel_msg_font;
    dy = sel_msg_dy;
    showback = 0;
    size = (int)(sel_msg_scale * 16.0f);

    switch (mode) {
    case 0:
        showback = 1;
    case 1:
        sel_activate_loadsave(pidx, mode);
        if (lbl_00136240)
            break;
        vmu_exists();
        if (vmu_exists() == -1) {
            x = -64 - xp;
            DrawTextScaled(x, dy + 32, font, 0xFF80C0, scale, lbl_001260E4);
            DrawTextScaled(x, dy * 2 + 32, font, 0xFF80C0, scale, lbl_001260F0);
        } else if (vmu_exists() == -2) {
            x = -64 - xp;
            DrawTextScaled(x, dy + 32, font, 0xFF80C0, scale, lbl_001260FC);
            DrawTextScaled(x, dy * 2 + 32, font, 0xFF80C0, scale, lbl_0012610C);
        }
        break;
    case 2:
        x = -64 - xp;
        DrawTextScaled(x, 0x40, 6, WHITE, 0.8f, lbl_00126118);
        DrawTextScaled(x, 0x5A, 6, WHITE, 0.8f, lbl_00126120);
        DrawTextScaled(x, 0x74, 6, WHITE, 0.8f, lbl_00126128);
        x = sel_xpos[pidx] + size + 10;
        y = sel_namemsg_y;
        MBNewTempBlit(button_u_tex, x - size, y, size, size);
        MBNewTempBlit(button_d_tex, x, y, size, size);
        DrawTextScaled(x + size + 8, y + 4, font, WHITE, scale, lbl_00126130);
        y += 20;
        MBNewTempBlit(button_l_tex, x - size, y, size, size);
        MBNewTempBlit(button_r_tex, x, y, size, size);
        DrawTextScaled(x + size + 8, y + 4, font, WHITE, scale, lbl_00126138);
        y += 20;
        MBNewTempBlit(button_x_tex, x, y, size, size);
        DrawTextScaled(x + size + 8, y + 4, font, WHITE, scale, lbl_00126140);
        y += 20;
        MBNewTempBlit(button_tri_tex, x, y, size, size);
        DrawTextScaled(x + size + 8, y + 4, font, WHITE, scale, lbl_00126148);
        return;
    case 3:
        y = sel_namemsg_y + 0x34;
        x = xp + size + 10;
        dy = 20;
        MBNewTempBlit(button_l_tex, x - size, y, size, size);
        MBNewTempBlit(button_r_tex, x, y, size, size);
        DrawTextScaled(x + size + 8, y + 4, font, WHITE, scale, lbl_00126150);
        if (!useable_class(pp))
            return;
        break;
    case 5:
        if (pp->confirm == 0) {
            y = sel_menus[pidx].y - dy * 6 + sel_vmumsg_dy;
            x = -64 - xp;
            DrawTextScaled(x, y, font, WHITE, sel_msg_scale, lbl_00126158);
            y += dy;
            DrawTextScaled(x, y, font, WHITE, scale, lbl_00126160);
            y += dy;
            DrawTextScaled(x, y, font, WHITE, scale, lbl_0012616C);
            y += dy;
            DrawTextScaled(x, y, font, WHITE, scale, lbl_00126178);
            y += dy;
            DrawTextScaled(x, y, font, WHITE, scale, lbl_00126184);
            DrawTextScaled(x, y + dy, font, WHITE, scale, lbl_00126190);
            break;
        }
    case 10:
        y = sel_menus[pidx].y - dy * 3 + sel_vmumsg_dy;
        x = -64 - xp;
        DrawTextScaled(x, y, font, WHITE, sel_msg_scale, lbl_00126198);
        y += dy;
        DrawTextScaled(x, y, font, WHITE, scale, lbl_0012619C);
        y += dy;
        DrawTextScaled(x, y, font, WHITE, scale, lbl_001261A4);
        y += dy;
        DrawTextScaled(x, y, font, WHITE, scale, lbl_001261B0);
        y += dy;
        DrawTextScaled(x, y, font, WHITE, scale, lbl_001261BC);
        y += dy;
        DrawTextScaled(x, y, font, WHITE, scale, lbl_001261C8);
        y += dy;
        DrawTextScaled(x, y, font, WHITE, scale, lbl_001261D4);
        y += dy;
        DrawTextScaled(x, y, font, WHITE, scale, lbl_001261E0);
        y += dy;
        DrawTextScaled(x, y, font, WHITE, scale, lbl_001261EC);
        DrawTextScaled(x, y + dy, font, WHITE, scale, lbl_001261F4);
        showback = 1;
        break;
    case 7:
        y = sel_confirm_y;
        x = -64 - xp;
        DrawTextScaled(x, y, font, WHITE, sel_msg_scale, lbl_00126200);
        y += dy;
        DrawTextScaled(x, y, font, WHITE, scale, lbl_0012620C);
        DrawTextScaled(x, y + dy, font, WHITE, scale, lbl_0012621C);
        break;
    case 8:
        y = sel_menus[pidx].y - dy * 2 + sel_vmumsg_dy;
        x = -64 - xp;
        DrawTextScaled(x, y, font, WHITE, sel_msg_scale, lbl_00126228);
        DrawTextScaled(x, y + dy, font, WHITE, scale, lbl_00126234);
        showback = 1;
        break;
    case 13:
        y = sel_menus[pidx].y - dy * 3 + sel_vmumsg_dy;
        x = -64 - xp;
        DrawTextScaled(x, y, font, WHITE, sel_msg_scale, lbl_00126244);
        y += dy;
        DrawTextScaled(x, y, font, WHITE, scale, lbl_00126250);
        DrawTextScaled(x, y + dy, font, WHITE, scale, lbl_0012625C);
        showback = 1;
        break;
    case 6:
        y = sel_confirm_y - dy * 5;
        if (pp->confirm) {
            if (pp->confirm > 0 && pp->confirm <= 3) {
                y = sel_confirm_y;
                x = -64 - xp;
                DrawTextScaled(x, y, font, WHITE, sel_msg_scale, lbl_001262A0);
                y += dy * 2;
                DrawTextScaled(x, y, font, WHITE, scale, lbl_001262B0);
                y += dy;
                DrawTextScaled(x, y, font, WHITE, scale, lbl_001262C0);
                y += dy;
                DrawTextScaled(x, y, font, WHITE, scale, lbl_001262CC);
                y += dy;
                DrawTextScaled(x, y, font, WHITE, scale, lbl_001262D4);
                y += dy;
                DrawTextScaled(x, y, font, WHITE, scale, lbl_001262DC);
            } else {
                y = sel_confirm_y;
                if (pp->confirm >= 0) {
                    x = -64 - xp;
                    DrawTextScaled(x, y, font, WHITE, sel_msg_scale, lbl_001262EC);
                    y += dy;
                    DrawTextScaled(x, y, font, WHITE, scale, lbl_001262F4);
                } else {
                    x = -64 - xp;
                    DrawTextScaled(x, y, font, WHITE, sel_msg_scale, lbl_00126300);
                    y += dy;
                    DrawTextScaled(x, y, font, WHITE, scale, lbl_00126308);
                }
            }
            return;
        }
        x = -64 - xp;
        DrawTextScaled(x, y, font, WHITE, sel_msg_scale, lbl_00126268);
        y += dy;
        DrawTextScaled(x, y, font, WHITE, scale, lbl_00126274);
        y += dy * 2;
        DrawTextScaled(x, y, font, WHITE, scale, lbl_00126280);
        y += dy;
        DrawTextScaled(x, y, font, WHITE, scale, lbl_0012628C);
        DrawTextScaled(x, y + dy, font, WHITE, scale, lbl_00126294);
        break;
    case 11:
    case 12:
        y = sel_confirm_y - dy * 5;
        if (pp->confirm) {
            y = sel_confirm_y;
            if (pp->confirm > 0 && pp->confirm <= 3) {
                x = -64 - xp;
                DrawTextScaled(x, y, font, WHITE, sel_msg_scale, lbl_001263C0);
                y += dy;
                DrawTextScaled(x, y, font, WHITE, scale, lbl_001263CC);
                y += dy;
                DrawTextScaled(x, y, font, WHITE, scale, lbl_001263D8);
                y += dy * 2;
                DrawTextScaled(x, y, font, WHITE, scale, lbl_001263E8);
                y += dy;
                DrawTextScaled(x, y, font, WHITE, scale, lbl_001263F4);
                y += dy;
                DrawTextScaled(x, y, font, WHITE, scale, lbl_00126400);
                y += dy;
                DrawTextScaled(x, y, font, WHITE, scale, lbl_0012640C);
                y += dy;
                DrawTextScaled(x, y, font, WHITE, scale, lbl_00126414);
            } else if (pp->confirm >= 1000) {
                x = -64 - xp;
                DrawTextScaled(x, y, font, WHITE, sel_msg_scale, lbl_00126420);
                y += dy;
                DrawTextScaled(x, y, font, WHITE, scale, lbl_00126430);
            } else if (pp->confirm >= 0) {
                x = -64 - xp;
                DrawTextScaled(x, y, font, WHITE, sel_msg_scale, lbl_0012643C);
                y += dy;
                DrawTextScaled(x, y, font, WHITE, scale, lbl_00126448);
            } else {
                x = -64 - xp;
                DrawTextScaled(x, y, font, WHITE, sel_msg_scale, lbl_00126454);
                y += dy;
                DrawTextScaled(x, y, font, WHITE, scale, lbl_0012645C);
                y += dy;
                DrawTextScaled(x, y, font, WHITE, scale, lbl_00126468);
            }
            return;
        }
        if (mode == 11) {
            x = -64 - xp;
            DrawTextScaled(x, y, font, WHITE, sel_msg_scale, lbl_00126310);
            y += dy;
            DrawTextScaled(x, y, font, WHITE, scale, lbl_0012631C);
            y += dy * 2;
            DrawTextScaled(x, y, font, WHITE, scale, lbl_00126328);
            y += dy;
            DrawTextScaled(x, y, font, WHITE, scale, lbl_00126330);
            y += dy;
            DrawTextScaled(x, y, font, WHITE, scale, lbl_0012633C);
            y += dy;
            sprintf(tbuf, lbl_00126348, save_file_size / 8192);
            DrawTextScaled(x, y, font, WHITE, scale, tbuf);
            DrawTextScaled(x, y + dy, font, WHITE, scale, lbl_00126354);
        } else {
            x = -64 - xp;
            DrawTextScaled(x, y, font, WHITE, sel_msg_scale, lbl_00126360);
            y += dy;
            DrawTextScaled(x, y, font, WHITE, scale, lbl_0012636C);
            y += dy;
            DrawTextScaled(x, y, font, WHITE, scale, lbl_0012637C);
            y += dy;
            DrawTextScaled(x, y, font, WHITE, scale, lbl_00126384);
            y += dy * 2;
            DrawTextScaled(x, y, font, WHITE, scale, lbl_00126390);
            y += dy;
            sprintf(tbuf, lbl_00126398, save_file_size / 8192);
            DrawTextScaled(x, y, font, WHITE, scale, tbuf);
            y += dy;
            DrawTextScaled(x, y, font, WHITE, scale, lbl_001263A4);
            sprintf(tbuf, lbl_001263B0, saveGetFreeBytes(pp->port, pp->slot) / 8192);
            DrawTextScaled(x, y + dy * 2, font, WHITE, scale, tbuf);
        }
        break;
    case 9:
    case 14:
        save = (mode == 14);
        y = sel_confirm_y;
        if (pp->confirm) {
            if (pp->confirm <= 0 || pp->confirm > 3) {
                if (pp->confirm >= 0) {
                    x = -64 - xp;
                    DrawTextScaled(x, y, font, WHITE, sel_msg_scale,
                                   save ? lbl_001264F4 : lbl_001264FC);
                    y += dy;
                    DrawTextScaled(x, y, font, WHITE, scale, lbl_00126504);
                } else if (pp->confirm < -1) {
                    x = -64 - xp;
                    DrawTextScaled(x, y, font, WHITE, sel_msg_scale, lbl_00126510);
                    y += dy;
                    DrawTextScaled(x, y, font, WHITE, scale,
                                   save ? lbl_0012651C : lbl_00126524);
                    y += dy;
                    DrawTextScaled(x, y, font, WHITE, scale, lbl_00126530);
                }
                return;
            }
        } else if (save) {
            x = -64 - xp;
            DrawTextScaled(x, y, font, WHITE, sel_msg_scale, lbl_00126470);
            y += dy;
            DrawTextScaled(x, y, font, WHITE, scale, lbl_0012647C);
            DrawTextScaled(x, y + dy, font, WHITE, scale, lbl_00126488);
            break;
        }
        x = -64 - xp;
        DrawTextScaled(x, y, font, WHITE, sel_msg_scale,
                       save ? lbl_00126490 : lbl_0012649C);
        y += dy;
        if (save)
            return;
        DrawTextScaled(x, y, font, WHITE, scale, lbl_001264AC);
        y += dy;
        DrawTextScaled(x, y, font, WHITE, scale, lbl_001264B4);
        y += dy * 2;
        DrawTextScaled(x, y, font, WHITE, scale, lbl_001264C0);
        y += dy;
        DrawTextScaled(x, y, font, WHITE, scale, lbl_001264C8);
        y += dy;
        DrawTextScaled(x, y, font, WHITE, scale, lbl_001264D0);
        y += dy;
        DrawTextScaled(x, y, font, WHITE, scale, lbl_001264DC);
        y += dy;
        DrawTextScaled(x, y, font, WHITE, scale, lbl_001264E8);
        return;
    case 4:
        y = sel_confirm_y;
        if (lbl_00136240) {
            x = -64 - xp;
            DrawTextScaled(x, y, font, WHITE, sel_msg_scale, lbl_00126538);
            y += dy;
            DrawTextScaled(x, y, font, WHITE, scale, lbl_00126548);
            DrawTextScaled(x, y + dy, font, WHITE, scale, lbl_00126554);
        } else {
            x = -64 - xp;
            DrawTextScaled(x, y, font, WHITE, sel_msg_scale, lbl_00126560);
            y += dy;
            DrawTextScaled(x, y, font, WHITE, scale, lbl_0012656C);
            DrawTextScaled(x, y + dy, font, WHITE, scale, lbl_00126578);
        }
        break;
    }

    x = sel_xpos[pidx] + 20;
    MBNewTempBlit(button_x_tex, x, 0xFC, size, size);
    DrawTextScaled(x + size + 8, 0x100, font, WHITE, scale, lbl_00126588);
    if (showback) {
        if (showback == 2)
            y = 0xF2 - dy;
        else
            y = dy + 0x106;
        x = sel_xpos[pidx] + 20;
        MBNewTempBlit(button_tri_tex, x, y, size, size);
        DrawTextScaled(x + size + 8, y + 4, font, WHITE, scale, lbl_00126590);
    }
}
#endif
