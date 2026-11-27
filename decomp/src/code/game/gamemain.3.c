/* code\game\gamemain.c, third part: 0x47440-0x47DB0 (game_init_once to
 * do_stats_display). */
#include "game/gamemain.h"
#include "shared/gamedefs.h"
#include "shared/fakelib.h"
#include "shared/player.h"
#include "shared/playercontrol.h"
#include <string.h>

#define printf ((void (*)())AudioEndGame)

/* Strings in gamemain.c's .data (the asm data unit defines them). */
extern char lbl_0011D918[];
extern char lbl_0011D930[];
extern char lbl_0011D944[];
extern char lbl_0011D9EC[];
extern char lbl_0011D9F0[];
extern char lbl_0011D9F4[];
extern char lbl_0011D9FC[];
extern char lbl_0011DA04[];
extern char lbl_0011DA08[];
extern char lbl_0011DA14[];
extern char lbl_0011DA18[];
extern char lbl_0011DA24[];
extern char lbl_0011DA28[];
extern char lbl_0011DA34[];
extern char lbl_0011DA44[];

void game_init_once(void)
{
    InitPlayerControls();
    ReadControls();
    AnimInit();
    AtreeInitLists(0);
    InitGameTimers();
    StatInitFlags();
    InitGameTimers();
    frame_main = 0;
    low_res = 0;
    language = 0;
    max_health = 99999;
    gore_level = 0;
    codes_enabled = 1;
    ReadControls();
    InitLighting(0);
    game_mode = 0x8002;
    menu_on = 0;
    recording_now = 0;
    recorded_wave = -1;
    CountNumDemos();
    PlayerWindowsHidden = 0;
    reset_attract_mode();
    ReadControls();
    printf(lbl_0011D918);
    setup_audio();
    printf(lbl_0011D930);
    while (AudioStillLoading(1))
        DefunctThreads(-1);
    printf(lbl_0011D944);
    ReadControls();
    ResetCount = 0;
}

void game_init_data(void)
{
    init_players();
    InitPlyrData();
    setup_player_models();
    UnloadWeaponsPowerups();
    LoadPowerups(0);
    LoadWeapons();
    GauntInitWorldData();
}

static int tally_treasures(struct player *pp)
{
    int step = tbuf_step[pp->index];

    if (paused)
        return 0;
    if (PlayerControl[pp->index].levels & 0x0F000000)
        step *= 6;
    tbuf_treasures[pp->index] += step;
    if (tbuf_treasures[pp->index] < pp->save.stats[pp->alttype].gold_found)
        return 0;
    tbuf_treasures[pp->index] = pp->save.stats[pp->alttype].gold_found;
    return 1;
}

static int tally_enemies(struct player *pp)
{
    int step = tbuf_step[pp->index];

    if (paused)
        return 0;
    if (PlayerControl[pp->index].levels & 0x0F000000)
        step *= 6;
    tbuf_enemies[pp->index] += step;
    if (tbuf_enemies[pp->index] < pp->save.stats[pp->alttype].enemies_killed)
        return 0;
    tbuf_enemies[pp->index] = pp->save.stats[pp->alttype].enemies_killed;
    return 1;
}

static int tally_generators(struct player *pp)
{
    int step = tbuf_step[pp->index];

    if (paused)
        return 0;
    if (PlayerControl[pp->index].levels & 0x0F000000)
        step *= 6;
    tbuf_generators[pp->index] += step;
    if (tbuf_generators[pp->index] < pp->save.stats[pp->alttype].generators_destroyed)
        return 0;
    tbuf_generators[pp->index] = pp->save.stats[pp->alttype].generators_destroyed;
    return 1;
}

static int tally_playtime(struct player *pp)
{
    int step = tbuf_step[pp->index];

    if (paused)
        return 0;
    if (PlayerControl[pp->index].levels & 0x0F000000)
        step *= 6;
    tbuf_playtime[pp->index] += step;
    if (tbuf_playtime[pp->index] < pp->save.stats[pp->alttype].total_playtime)
        return 0;
    tbuf_playtime[pp->index] = pp->save.stats[pp->alttype].total_playtime;
    return 1;
}

static void disp_pname(struct player *pp)
{
    char buf[16];

    sprintf(buf, lbl_0011D9EC, pp->save.name);
    if (!strcmp(buf, lbl_0011D9F0))
        memcpy(buf, lbl_0011D9F4, 8);
    DrawTextScaled(-stat_cx[pp->index], stat_ty[pp->index] + stat_yoff[0], 7,
                   0xFFFFFF, 0.6f, buf);
}

static void disp_enemies(struct player *pp)
{
    char buf[16];
    int w;

    DrawTextScaled(stat_lx[pp->index] + 7, stat_ty[pp->index] + stat_yoff[1], 7,
                   0xFFFFFF, 0.5f, lbl_0011D9FC);
    sprintf(buf, lbl_0011DA04, tbuf_enemies[pp->index]);
    w = FontStringWidth(buf, 7, 0.5f);
    DrawTextScaled(stat_rx[pp->index] - w,
                   stat_ty[pp->index] + stat_yoff[1], 7, 0xFFFFFF, 0.5f, buf);
}

static void disp_generators(struct player *pp)
{
    char buf[16];
    int w;

    DrawTextScaled(stat_lx[pp->index] + 7, stat_ty[pp->index] + stat_yoff[2], 7,
                   0xFFFFFF, 0.5f, lbl_0011DA08);
    sprintf(buf, lbl_0011DA14, tbuf_generators[pp->index]);
    w = FontStringWidth(buf, 7, 0.5f);
    DrawTextScaled(stat_rx[pp->index] - w,
                   stat_ty[pp->index] + stat_yoff[2], 7, 0xFFFFFF, 0.5f, buf);
}

static void disp_treasures(struct player *pp)
{
    char buf[16];
    int w;

    DrawTextScaled(stat_lx[pp->index] + 7, stat_ty[pp->index] + stat_yoff[3], 7,
                   0xFFFFFF, 0.5f, lbl_0011DA18);
    sprintf(buf, lbl_0011DA24, tbuf_treasures[pp->index]);
    w = FontStringWidth(buf, 7, 0.5f);
    DrawTextScaled(stat_rx[pp->index] - w,
                   stat_ty[pp->index] + stat_yoff[3], 7, 0xFFFFFF, 0.5f, buf);
}

static void disp_playtime(struct player *pp)
{
    char buf[16];
    int w;
    int minutes = tbuf_playtime[pp->index] / 60;
    int seconds = minutes % 60;

    minutes /= 60;
    DrawTextScaled(stat_lx[pp->index] + 7, stat_ty[pp->index] + stat_yoff[5], 7,
                   0xFFFFFF, 0.5f, lbl_0011DA28);
    sprintf(buf, lbl_0011DA34, minutes / 60, minutes % 60, seconds);
    w = FontStringWidth(buf, 7, 0.5f);
    DrawTextScaled(stat_rx[pp->index] - w,
                   stat_ty[pp->index] + stat_yoff[5], 7, 0xFFFFFF, 0.5f, buf);
}

int do_stats_display(void)
{
    int i;
    int aud = 0;
    int done = 1;
    struct player *pp;

    DrawTextScaled(-256, 0, 7, 0xFFFFFF, 0.75f, lbl_0011DA44);
    for (i = 0, pp = players; i < 4; i++, pp++) {
        if (pp->state != 1 && pp->state != 5 && pp->state != 4)
            continue;
        disp_pname(pp);
        switch (pp->shop_x) {
        case 0:
            tbuf_timer[i] = 480;
            pp->shop_x = 1;
            tbuf_enemies[i] = tbuf_generators[i] = tbuf_treasures[i] =
                tbuf_playtime[i] == 0;
            tbuf_step[i] = pp->save.stats[pp->alttype].enemies_killed / 60;
            if (tbuf_step[i] < 1)
                tbuf_step[i] = 1;
        case 1:
            done = 0;
            if (tally_enemies(pp)) {
                pp->shop_x++;
                tbuf_step[i] = pp->save.stats[pp->alttype].generators_destroyed / 60;
                if (tbuf_step[i] < 1)
                    tbuf_step[i] = 1;
            } else
                aud = 1;
            disp_enemies(pp);
            break;
        case 2:
            done = 0;
            disp_enemies(pp);
            if (tally_generators(pp)) {
                pp->shop_x++;
                tbuf_step[i] = pp->save.stats[pp->alttype].gold_found / 60;
                if (tbuf_step[i] < 1)
                    tbuf_step[i] = 1;
            } else
                aud = 1;
            disp_generators(pp);
            break;
        case 3:
            done = 0;
            disp_enemies(pp);
            disp_generators(pp);
            if (tally_treasures(pp)) {
                pp->shop_x++;
                tbuf_step[i] = pp->save.stats[pp->alttype].total_playtime * (1.0f / 60.0f);
                if (tbuf_step[i] < 60)
                    tbuf_step[i] = 60;
                if (tbuf_step[i] < 1)
                    tbuf_step[i] = 1;
            } else
                aud = 1;
            disp_treasures(pp);
            break;
        case 4:
            pp->shop_x = 5;
        case 5:
            done = 0;
            disp_enemies(pp);
            disp_generators(pp);
            disp_treasures(pp);
            if (tally_playtime(pp))
                pp->shop_x++;
            else
                aud = 1;
            disp_playtime(pp);
            break;
        case 6:
            done = 0;
            disp_enemies(pp);
            disp_generators(pp);
            disp_treasures(pp);
            disp_playtime(pp);
            tbuf_timer[i] -= vb_elapsed;
            if (tbuf_timer[i] <= 0)
                pp->shop_x++;
            break;
        default:
            disp_enemies(pp);
            disp_generators(pp);
            disp_treasures(pp);
            disp_playtime(pp);
            break;
        }
    }
    WritePlayerInfo(-1);
    DoAudioTallySFX(aud);
    if (done) {
        for (i = 0; i < 4; i++)
            MBRemoveBlit(stats_bg_blit[i]);
        ShopMusicEnd();
    }
    return done;
}
