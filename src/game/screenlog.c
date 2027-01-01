/* GDL_SCREENLOG=<file>: what each screen shows, as text, for CI's screen
 * tour (tools/scripts/screentour.py, docs/screen-tour.md). Off unless set.
 * Read after every frame from what the game queued for drawing, no hooks
 * in the decomp's code:
 *
 *   text  every string drawn (mb_font's messages[]: DrawText,
 *         DrawTextScaled, DrawGlowText, DrawStringText, the captions and
 *         scroll text all end in MBDrawText), hidden ones (Flags & 1)
 *         left out; MBClearText leaves the frame's count in
 *         save_message_count. A string drawn glowing (DrawGlowText's
 *         first pass, with AltTex: a menu's chosen entry, a tally's line
 *         as it counts) is also listed with a * before it
 *   pics  every 2D picture shown (mb_blit's BlitInstanceList: in use, not
 *         hidden), by its texture's name (the model's TEXDEF whose Index
 *         is the blit's, MBOX_FindTexture_Sub's tex_idx turned back)
 *
 * A line when game_mode changes, and a line of each kind on the frames
 * where its set (sorted, each once) differs from the last one written:
 *
 *   frame 1234 screen 0x4012
 *   frame 1234 text 3 "EXP" "GOLD" "KILLS"
 *   frame 1234 pics 2 "STATBG" "STATBG2"
 *
 * Strings are quoted, with \" \\ and \xNN for bytes outside printable
 * ASCII (the font's texture pages and button codes); an animated
 * picture's frames all show as its first one's name. The same run on the
 * fixed clock writes the same file on every platform.
 *
 * Two test hooks for the tour, off unless set, each at a frame:
 *
 *   GDL_SCREENLOG_EXIT=<frame>     in a level, player 1 onto its exit
 *   GDL_SCREENLOG_EXP=<frame>:<n>  player 1 gains n experience, through the
 *                                  game's AddExp (as a weapon's kill), so
 *                                  the levels it makes are gained in play
 *   GDL_SCREENLOG_WARP=<frame>:<x>,<y>,<z>
 *                                  the players in the game to x,y,z (each
 *                                  next one 1.5 further along x), the
 *                                  camera after them: for a check at a spot
 *                                  far into a level (uninit_check.py's
 *                                  locked doors in G1) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mb/mb_font.h"
#include "mb/mb_pbview.h"
#include "shared/gamedefs.h"
#include "shared/player.h"
#include "shared/item.h"
#include "shared/mb_node.h"
#include "game/items.h"

extern int save_message_count;
extern int NumBlitInsts;
extern struct blitinst BlitInstanceList[0x180];
int AddExp(int player, int xp, int close); /* player_exp_whole.c */
void UpdatePlayerWorldMat(struct player *pp, int offsets); /* recorder.c's recipe */
void init_game_cam(int skip_initview);

#define MAXS 0x200
#define LINE 0x8000

static int cmp(const void *a, const void *b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

/* Sorted, each once, quoted into buf; the count. */
static int join(const char **s, int n, char *buf, size_t size)
{
    size_t o = 0;
    int i, k = 0;

    qsort(s, (size_t)n, sizeof *s, cmp);
    buf[0] = 0;
    for (i = 0; i < n; i++) {
        const unsigned char *p;
        if (i && !strcmp(s[i], s[i - 1]))
            continue;
        k++;
        if (o + 4 >= size)
            break;
        buf[o++] = ' ';
        buf[o++] = '"';
        for (p = (const unsigned char *)s[i]; *p && o + 6 < size; p++) {
            if (*p == '"' || *p == '\\') {
                buf[o++] = '\\';
                buf[o++] = (char)*p;
            } else if (*p < 0x20 || *p > 0x7e) {
                o += (size_t)snprintf(buf + o, size - o, "\\x%02x", *p);
            } else {
                buf[o++] = (char)*p;
            }
        }
        buf[o++] = '"';
        buf[o] = 0;
    }
    return k;
}

/* The test hooks' frames, from GDL_SCREENLOG_EXIT and GDL_SCREENLOG_EXP. */
static unsigned long long exit_at, exp_at, warp_at;
static int exp_add;
static float warp_to[3];

/* Player 1 onto the level's first exit (an item of type 9 that isn't the
 * hidden one, player_collis_exit's test), into each copy of the position
 * the game keeps; the exit then takes them as one walked onto it. */
static void to_exit(unsigned long long frame)
{
    struct player *pp = &players[0];
    int i;

    for (i = 0; Items && i < NumItems; i++) {
        const struct item *it = &Items[i];
        const struct iteminfo_row *info = it->info ? ITEMINFO(it) : NULL;
        float to[3];
        if (!info || info->type != 9 || it->active == -1)
            continue;
        printf("gdl: screenlog: exit item %d wave 0x%x subtype %d active 0x%x at %.1f,%.1f,%.1f %.16s\n", i,
               (unsigned)(unsigned short)((const short *)&it->data)[0], info->subtype, (unsigned)it->active,
               it->objgrp.worldmat[3][0], it->objgrp.worldmat[3][1], it->objgrp.worldmat[3][2], info->desc);
        memcpy(to, it->objgrp.worldmat[3], sizeof to);
        if (pp->objgrp.node)
            memcpy(pp->objgrp.node->mat[3], to, sizeof to);
        memcpy(pp->objgrp.worldmat[3], to, sizeof to);
        memcpy(pp->rootpos, to, sizeof to);
        memcpy(pp->prevpos, to, sizeof to);
        printf("gdl: screenlog: frame %llu: player 1 to exit item %d\n", frame, i);
        return;
    }
    printf("gdl: screenlog: frame %llu: no exit in mode 0x%x\n", frame, (unsigned)game_mode);
}

static void hooks(unsigned long long frame)
{
    if (exit_at && frame == exit_at)
        to_exit(frame);
    if (exp_at && frame == exp_at) {
        int up = AddExp(0, exp_add, 0);
        printf("gdl: screenlog: frame %llu: player 1 gains %d experience (%d, level %d%s)\n", frame, exp_add,
               players[0].exp, players[0].lv, up > 0 ? ", up" : "");
    }
    if (warp_at && frame == warp_at) {
        /* LoadAllRecords' way of moving the players (recorder.c). */
        int k;
        for (k = 0; k < 4; k++) {
            struct player *pp = &players[k];
            if (pp->state != 1)
                continue;
            pp->objgrp.worldmat[3][0] = warp_to[0] + 1.5f * k;
            pp->objgrp.worldmat[3][1] = warp_to[1];
            pp->objgrp.worldmat[3][2] = warp_to[2];
            UpdatePlayerWorldMat(pp, 1);
        }
        init_game_cam(1);
        printf("gdl: screenlog: frame %llu: the players to %.1f,%.1f,%.1f\n", frame, warp_to[0], warp_to[1],
               warp_to[2]);
    }
}

/* A blit's texture name: model tex_idx >> 16, its TEXDEF with that Index,
 * or for an animation's later frame (MBBlitSetTex's texadd) the one with
 * the highest Index below it. */
static const char *tex_name(int idx, char *buf, size_t size)
{
    const MBV_MODEL *m = pbg ? (const MBV_MODEL *)pbg->model_p : 0;
    int model = (idx >> 16) & 0xffff, want = idx & 0xffff, best = -1, i;

    if (m && model < 0x15 && !m->info[model].unready && m->info[model].header) {
        const struct MODELHEADER *mh = m->info[model].header;
        for (i = 0; i < (int)mh->texdef_cnt; i++) {
            int x = (unsigned short)mh->texdefs[i].Index;
            if (x <= want && (best < 0 || x > (unsigned short)mh->texdefs[best].Index))
                best = i;
        }
        if (best >= 0) {
            snprintf(buf, size, "%.30s", mh->texdefs[best].Name);
            return buf;
        }
    }
    snprintf(buf, size, "#%x", (unsigned)idx);
    return buf;
}

void gdl_screenlog_frame(unsigned long long frame)
{
    static FILE *out;
    static int started, mode = -1;
    static char last_text[LINE], last_pics[LINE];
    static char text[LINE], pics[LINE];
    static char names[0x180][32];
    static char glow[0x1000];
    const char *s[MAXS];
    size_t used;
    int i, n, k;

    if (!started) {
        const char *path = getenv("GDL_SCREENLOG"), *again = getenv("GDL_RESTARTED");
        started = 1;
        if (!path || !*path)
            return;
        /* \n on Windows too: the same bytes everywhere. A game that
         * started again goes on in the same file, as its GDL_LOG does. */
        out = fopen(path, again && *again && strcmp(again, "0") != 0 ? "ab" : "wb");
        if (!out) {
            printf("gdl: GDL_SCREENLOG: can't write %s\n", path);
            return;
        }
        printf("gdl: screenlog: each screen's text and pictures to %s\n", path);
        if ((path = getenv("GDL_SCREENLOG_EXIT")) != 0)
            exit_at = strtoull(path, 0, 0);
        if ((path = getenv("GDL_SCREENLOG_EXP")) != 0 && sscanf(path, "%llu:%d", &exp_at, &exp_add) != 2)
            exp_at = 0;
        if ((path = getenv("GDL_SCREENLOG_WARP")) != 0 &&
            sscanf(path, "%llu:%f,%f,%f", &warp_at, &warp_to[0], &warp_to[1], &warp_to[2]) != 4)
            warp_at = 0;
    }
    if (!out)
        return;
    hooks(frame);

    if (game_mode != mode) {
        mode = game_mode;
        fprintf(out, "frame %llu screen 0x%x\n", frame, (unsigned)mode);
    }

    n = 0;
    used = 0;
    for (i = 0; i < save_message_count && i < 0x1F4 && n < MAXS; i++) {
        const struct FontMessage *m = &messages[i];
        size_t len;
        if ((m->Flags & 1) || !m->String || !m->String[0])
            continue;
        if (m->AltTex < 0) {
            s[n++] = m->String;
            continue;
        }
        len = strlen(m->String) + 2;
        if (used + len > sizeof glow)
            continue;
        glow[used] = '*';
        memcpy(glow + used + 1, m->String, len - 1);
        s[n++] = glow + used;
        used += len;
    }
    k = join(s, n, text, sizeof text);
    if (strcmp(text, last_text)) {
        fprintf(out, "frame %llu text %d%s\n", frame, k, text);
        memcpy(last_text, text, sizeof text);
    }

    n = 0;
    for (i = 0; i < NumBlitInsts && i < 0x180; i++) {
        const struct blitinst *b = &BlitInstanceList[i];
        if ((b->flags & 3) || !b->node || (int)b->tex_idx < 0)
            continue;
        s[n++] = tex_name((int)b->tex_idx, names[i], sizeof names[i]);
    }
    k = join(s, n, pics, sizeof pics);
    if (strcmp(pics, last_pics)) {
        fprintf(out, "frame %llu pics %d%s\n", frame, k, pics);
        memcpy(last_pics, pics, sizeof pics);
    }
    fflush(out);
}
