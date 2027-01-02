/* GDL_VPAD=<script>: virtual controllers and a virtual keyboard, for
 * testing the live input path headless (docs/pc-settings.md, "Testing
 * controllers headless"). Unlike a pad script (GDL_PAD_SCRIPT), which hands
 * the game its pad states, these go where a person's do: SDL's own virtual
 * game controllers (SDL_JoystickAttachVirtualEx), opened by pad.c on their
 * hot-plug events and read through the player's bindings, and the keyboard
 * state pad.c reads for player 1. Their rumble is logged. Each line, by
 * frame (use the fixed clock):
 *
 *     <frame> plug <n> [xbox|switch]   attach virtual pad n (0-3)
 *     <frame> unplug <n>               detach it
 *     <frame> pad <n> <names>|NONE     hold these on pad n until the next
 *                                      line for it: SDL controller names
 *                                      (a b x y back start dpup ...
 *                                      leftshoulder) and axes as name=value
 *                                      (leftx=-32767, righttrigger=32767)
 *     <frame> key <names>|NONE         hold these keys (SDL scancode names,
 *                                      "Left Shift" as Left_Shift)
 *
 * '#' starts a comment. */
#include "gdl_platform.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define strtok_r strtok_s
#endif

#define VPADS 4
#define VLINES 1024

typedef struct {
    unsigned long long frame;
    char what[8];
    int pad;
    char args[192];
} VLine;

static VLine *lines;
static int nlines, next_line, on;
static SDL_Joystick *joy[VPADS];
static int vpad_rumble_n[VPADS];
static Uint16 vpad_last_low[VPADS], vpad_last_high[VPADS];
static Uint8 keys[SDL_NUM_SCANCODES];

int gdl_vpad_on(void)
{
    return on;
}

static int SDLCALL rumble(void *u, Uint16 low, Uint16 high)
{
    int n = (int)(intptr_t)u;
    SDL_version v;

    /* Every change, and a count: the game sends the same values again. */
    vpad_rumble_n[n]++;
    if (low != vpad_last_low[n] || high != vpad_last_high[n] || vpad_rumble_n[n] == 1)
        printf("gdl: vpad: pad %d rumble %u %u at frame %llu\n", n, low, high,
               (unsigned long long)gdl_clock_frame());
    vpad_last_low[n] = low;
    vpad_last_high[n] = high;
    /* 0 is SDL 2's "done". sdl2-compat (2.32.50 on: SDL 3 under SDL 2's
     * name) hands this to SDL 3, whose "done" is true; after a 0 there it
     * takes the motors as never started, and never sends the stop. */
    SDL_GetVersion(&v);
    return v.major == 2 && v.minor == 32 && v.patch >= 50;
}

static int device_of(SDL_Joystick *j)
{
    SDL_JoystickID id = SDL_JoystickInstanceID(j);
    int d;

    for (d = 0; d < SDL_NumJoysticks(); d++)
        if (SDL_JoystickGetDeviceInstanceID(d) == id)
            return d;
    return -1;
}

static void plug(int n, const char *kind)
{
    SDL_VirtualJoystickDesc desc;
    int switch_pad = kind && strncmp(kind, "switch", 6) == 0, d;

    if (joy[n])
        return;
    SDL_zero(desc);
    desc.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
    desc.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
    desc.naxes = SDL_CONTROLLER_AXIS_MAX;
    desc.nbuttons = SDL_CONTROLLER_BUTTON_DPAD_RIGHT + 1;
    desc.button_mask = (1u << desc.nbuttons) - 1;
    desc.axis_mask = (1u << desc.naxes) - 1;
    /* Xbox One S, or a Switch Pro Controller: buttons by Xbox position. */
    desc.vendor_id = switch_pad ? 0x057E : 0x045E;
    desc.product_id = switch_pad ? 0x2009 : 0x02EA;
    desc.name = switch_pad ? "gdl virtual Switch pad" : "gdl virtual Xbox pad";
    desc.userdata = (void *)(intptr_t)n;
    desc.Rumble = rumble;
    d = SDL_JoystickAttachVirtualEx(&desc);
    if (d < 0 || !(joy[n] = SDL_JoystickOpen(d))) {
        printf("gdl: vpad: pad %d didn't attach: %s\n", n, SDL_GetError());
        return;
    }
    printf("gdl: vpad: pad %d plugged in (%s, device %d) at frame %llu\n", n, desc.name, d,
           (unsigned long long)gdl_clock_frame());
}

static void unplug(int n)
{
    int d;

    if (!joy[n])
        return;
    d = device_of(joy[n]);
    SDL_JoystickClose(joy[n]);
    joy[n] = NULL;
    if (d >= 0)
        SDL_JoystickDetachVirtual(d);
    printf("gdl: vpad: pad %d unplugged at frame %llu\n", n, (unsigned long long)gdl_clock_frame());
}

static void hold(int n, char *args)
{
    int i;
    char *t, *save = NULL;

    if (!joy[n])
        return;
    for (i = 0; i < SDL_JoystickNumButtons(joy[n]); i++)
        SDL_JoystickSetVirtualButton(joy[n], i, 0);
    for (i = 0; i < SDL_JoystickNumAxes(joy[n]); i++)
        SDL_JoystickSetVirtualAxis(joy[n], i, i >= SDL_CONTROLLER_AXIS_TRIGGERLEFT ? -32768 : 0);
    for (t = strtok_r(args, " \t", &save); t; t = strtok_r(NULL, " \t", &save)) {
        char *eq = strchr(t, '=');
        if (!strcmp(t, "NONE"))
            continue;
        if (eq) {
            SDL_GameControllerAxis a;
            *eq = 0;
            a = SDL_GameControllerGetAxisFromString(t);
            if (a == SDL_CONTROLLER_AXIS_INVALID)
                printf("gdl: vpad: no axis %s\n", t);
            else
                SDL_JoystickSetVirtualAxis(joy[n], a, (Sint16)atoi(eq + 1));
        } else {
            SDL_GameControllerButton b = SDL_GameControllerGetButtonFromString(t);
            if (b == SDL_CONTROLLER_BUTTON_INVALID)
                printf("gdl: vpad: no button %s\n", t);
            else
                SDL_JoystickSetVirtualButton(joy[n], b, 1);
        }
    }
}

static void press_keys(char *args)
{
    char *t, *save = NULL, *u;

    memset(keys, 0, sizeof keys);
    for (t = strtok_r(args, " \t", &save); t; t = strtok_r(NULL, " \t", &save)) {
        SDL_Scancode sc;
        if (!strcmp(t, "NONE"))
            continue;
        for (u = t; *u; u++)
            if (*u == '_')
                *u = ' ';
        sc = SDL_GetScancodeFromName(t);
        if (sc == SDL_SCANCODE_UNKNOWN)
            printf("gdl: vpad: no key %s\n", t);
        else
            keys[sc] = 1;
    }
}

const uint8_t *gdl_vpad_keys(int *nkeys)
{
    if (!on)
        return NULL;
    *nkeys = SDL_NUM_SCANCODES;
    return keys;
}

static int load(const char *path)
{
    FILE *f = fopen(path, "r");
    char buf[256];

    if (!f) {
        printf("gdl: vpad: can't read %s\n", path);
        return -1;
    }
    lines = (VLine *)calloc(VLINES, sizeof(VLine));
    while (lines && nlines < VLINES && fgets(buf, sizeof buf, f)) {
        VLine *l = &lines[nlines];
        char *h = strchr(buf, '#'), *p;
        int used = 0;
        if (h)
            *h = 0;
        if (sscanf(buf, "%llu %7s %n", &l->frame, l->what, &used) < 2)
            continue;
        p = buf + used;
        if (strcmp(l->what, "key") != 0) {
            l->pad = (int)strtol(p, &p, 10);
            if (l->pad < 0 || l->pad >= VPADS)
                continue;
        }
        while (*p == ' ' || *p == '\t')
            p++;
        snprintf(l->args, sizeof l->args, "%s", p);
        l->args[strcspn(l->args, "\r\n")] = 0;
        if (nlines && l->frame < lines[nlines - 1].frame) {
            printf("gdl: vpad: %s: frames must not go back (%llu)\n", path, l->frame);
            fclose(f);
            return -1;
        }
        nlines++;
    }
    fclose(f);
    return 0;
}

void gdl_vpad_init(void)
{
    const char *path = getenv("GDL_VPAD");

    if (!path || !*path || load(path) != 0)
        return;
    /* Headless runs open no pads otherwise. */
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) != 0) {
        printf("gdl: vpad: no game controllers: %s\n", SDL_GetError());
        return;
    }
    on = 1;
    printf("gdl: vpad: %d lines from %s\n", nlines, path);
}

void gdl_vpad_frame(void)
{
    unsigned long long now;

    if (!on)
        return;
    now = gdl_clock_frame();
    while (next_line < nlines && lines[next_line].frame <= now) {
        VLine *l = &lines[next_line++];
        if (!strcmp(l->what, "plug"))
            plug(l->pad, l->args);
        else if (!strcmp(l->what, "unplug"))
            unplug(l->pad);
        else if (!strcmp(l->what, "pad"))
            hold(l->pad, l->args);
        else if (!strcmp(l->what, "key"))
            press_keys(l->args);
    }
    fflush(stdout);
}
