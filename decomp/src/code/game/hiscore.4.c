/* code\game\hiscore.c, second part: 0x4B950-0x4BCA0 (get_initials). */
#include "game/hiscore.h"
#include "shared/gamedefs.h"
#include "shared/player.h"

extern char str_0011E3F0[];

int get_initials(int pnum)
{
    struct player *p = &players[pnum];
    int accept;
    int i;
    int color;
    unsigned short x;
    char buf[2];

    accept = new_menu_accept(pnum, 0);
    if (accept == 0) {
        if (PlayerControl[pnum].repedges & 0x40000030) {
            switch (p->getname_char) {
            case 'Z': p->getname_char = '_'; break;
            case '_': p->getname_char = '0'; break;
            case '9': p->getname_char = '@'; break;
            case '@': p->getname_char = 'A'; break;
            default: p->getname_char++; break;
            }
            AudioCursorV();
        }
        if (PlayerControl[pnum].repedges & 0x800000C0) {
            switch (p->getname_char) {
            case 'A': p->getname_char = '@'; break;
            case '@': p->getname_char = '9'; break;
            case '0': p->getname_char = '_'; break;
            case '_': p->getname_char = 'Z'; break;
            default: p->getname_char--; break;
            }
            AudioCursorV();
        }
    }
    if (new_left(pnum) || new_menu_back(pnum)) {
        if (p->getname_index > 0) {
            p->getname_index--;
            p->getname_char = p->save.name[p->getname_index];
            p->save.name[p->getname_index] = 0;
            AudioCursorH();
        }
    }
    if (accept || new_right(pnum)) {
        if (p->getname_char == '@') {
            if (accept == 0)
                goto draw;
            p->getname_index = 6;
        } else if (p->getname_char == '<') {
            if (p->getname_index > 0) {
                p->getname_index--;
                p->save.name[p->getname_index] = 0;
            }
        } else {
            if (p->getname_index + 1 < 7) {
                p->save.name[p->getname_index] = (char)p->getname_char;
                p->save.name[p->getname_index + 1] = 0;
            }
            p->getname_index++;
        }
        p->getname_char = '@';
        AudioClick(pnum, 1);
    }
draw:
    x = hs_name_column[pnum] - 0x1e;
    buf[1] = 0;
    for (i = 0; i < p->getname_index; i++, x += 0x12) {
        buf[0] = p->save.name[i];
        DrawTextScaled(x - 4, 0x154, 7, flash_pal[pnum], 0.9f, buf);
    }
    if (i < 6) {
        /* the original reads all of vb_counter here; a plain read narrows
           to a byte load */
        if (*(volatile int *)&vb_counter & 0x10)
            color = 0xffffff;
        else
            color = 0x404040;
        buf[0] = (char)p->getname_char;
        DrawTextScaled(x - 4, 0x154, 7, color, 0.9f, buf);
        x += 0x12;
    }
    for (i++; i < 6; i++, x += 0x12)
        DrawTextScaled(x - 4, 0x154, 7, 0xffffff, 0.9f, str_0011E3F0);
    return p->getname_index >= 6;
}
