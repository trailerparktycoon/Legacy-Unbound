/* Release notes in a box (ui_notes.h). One pass lays the lines out word by
 * word; it draws them too when asked, so the height and the drawing never
 * disagree. */
#include "ui_notes.h"

#include "ui_font.h"

#include <ctype.h>
#include <string.h>

#define BAR_W 4.0f
#define BAR_GAP 14.0f /* between the text and the bar */
#define FADE 28.0f

/* One word's width, bold where it is between "**"s; *bold carries over. */
static float word_width(UiCanvas *c, float size, const char *w, int *bold, int head)
{
    char seg[256];
    float sum = 0;

    while (*w) {
        const char *star = strstr(w, "**");
        size_t n = star ? (size_t)(star - w) : strlen(w);
        if (n >= sizeof seg)
            n = sizeof seg - 1;
        memcpy(seg, w, n);
        seg[n] = 0;
        if (n)
            sum += ui_text_width(c, head || *bold ? UI_BOLD : UI_REGULAR, size, seg);
        if (!star)
            break;
        *bold = !*bold;
        w = star + 2;
    }
    return sum;
}

static void word_draw(UiCanvas *c, float size, float x, float y, uint32_t col, const char *w, int *bold, int head)
{
    char seg[256];

    while (*w) {
        const char *star = strstr(w, "**");
        size_t n = star ? (size_t)(star - w) : strlen(w);
        if (n >= sizeof seg)
            n = sizeof seg - 1;
        memcpy(seg, w, n);
        seg[n] = 0;
        if (n)
            x = ui_text(c, head || *bold ? UI_BOLD : UI_REGULAR, size, x, y, col, seg);
        if (!star)
            break;
        *bold = !*bold;
        w = star + 2;
    }
}

/* Lays the notes out from y in (x, w); draws the lines that meet [top,
 * bottom) when draw is set. Returns the height. */
static float layout(UiCanvas *c, const UiNotesStyle *st, const char *notes, float x, float y, float w, float top,
                    float bottom, int draw)
{
    float y0 = y, space = ui_text_width(c, UI_REGULAR, st->size, " ");
    const char *p = notes;

    while (p && *p) {
        const char *eol = strchr(p, '\n'), *s = p;
        size_t n = eol ? (size_t)(eol - p) : strlen(p);
        float size = st->size, lh = st->lh, left = x, pen;
        uint32_t col = st->text;
        int head = 0, bold = 0;
        char word[256], num[8] = "";

        p = eol ? eol + 1 : NULL;
        if (!n) {
            y += lh * 0.55f;
            continue;
        }
        if (n > 2 && s[0] == '#' && s[1] == ' ') {
            head = 1;
            size = st->size * 1.12f;
            lh = st->lh * 1.12f;
            col = st->head;
            s += 2, n -= 2;
        } else {
            int nest = n > 2 && s[0] == ' ' && s[1] == ' ';
            const char *m = s + (nest ? 2 : 0);
            size_t k = 0;
            while (isdigit((unsigned char)m[k]) && k < 4)
                k++;
            if (m[0] == '-' && m[1] == ' ') {
                left = x + (nest ? 36 : 18);
                if (draw && y + lh > top && y < bottom)
                    ui_circle(c, left - 10, y + lh * 0.75f - size * 0.32f, size * 0.16f, st->mark);
                n -= (size_t)(m + 2 - s);
                s = m + 2;
            } else if (k && m[k] == '.' && m[k + 1] == ' ') {
                memcpy(num, m, k + 1);
                num[k + 1] = 0;
                left = x + (nest ? 44 : 26);
                if (draw && y + lh > top && y < bottom)
                    ui_text(c, UI_BOLD, size, left - 6 - ui_text_width(c, UI_BOLD, size, num), y + lh * 0.75f,
                            st->mark, num);
                n -= (size_t)(m + k + 2 - s);
                s = m + k + 2;
            }
        }
        /* Words, greedily, wrapped at w. */
        pen = left;
        while (n) {
            size_t k = 0;
            int b = bold;
            float ww;
            while (k < n && s[k] != ' ')
                k++;
            if (k >= sizeof word)
                k = sizeof word - 1;
            memcpy(word, s, k);
            word[k] = 0;
            ww = word_width(c, size, word, &b, head);
            if (pen > left && pen + ww > x + w) {
                y += lh;
                pen = left;
            }
            if (draw && y + lh > top && y < bottom)
                word_draw(c, size, pen, y + lh * 0.75f, col, word, &bold, head);
            else
                bold = b;
            pen += ww + space;
            while (k < n && s[k] == ' ')
                k++;
            s += k;
            n -= k;
        }
        y += lh;
    }
    return y - y0;
}

float ui_notes_height(UiCanvas *c, const UiNotesStyle *st, const char *notes, float w)
{
    return layout(c, st, notes, 0, 0, w, 0, 0, 0);
}

float ui_notes_draw(UiCanvas *c, const UiNotesStyle *st, const char *notes, float x, float y, float w, float h,
                    float scroll)
{
    float full = ui_notes_height(c, st, notes, w), most;

    if (full > h)
        full = ui_notes_height(c, st, notes, w - BAR_W - BAR_GAP);
    most = full > h ? full - h : 0;
    if (scroll > most)
        scroll = most;
    if (scroll < 0)
        scroll = 0;
    ui_clip(c, x, y, w, h);
    layout(c, st, notes, x, y - scroll, most > 0 ? w - BAR_W - BAR_GAP : w, y, y + h, 1);
    ui_unclip(c);
    /* A line cut at an edge fades out: there is more that way. */
    if (scroll > 0)
        ui_vgrad_rect(c, x, y, w - BAR_W - 2, FADE, st->bg, st->bg & 0x00FFFFFF);
    if (scroll < most)
        ui_vgrad_rect(c, x, y + h - FADE, w - BAR_W - 2, FADE, st->bg & 0x00FFFFFF, st->bg);
    if (most > 0) {
        float th = h * h / full, ty = y + (h - th) * (scroll / most);
        ui_round_rect(c, x + w - BAR_W, y, BAR_W, h, BAR_W / 2, st->bar);
        ui_round_rect(c, x + w - BAR_W, ty, BAR_W, th, BAR_W / 2, st->mark);
    }
    return most;
}
