/* XInput rumble on HD rumble. The Xbox pad has a heavy low-frequency
 * motor on the left and a light high-frequency one on the right, each
 * 0-65535; every Joy-Con (and each side of a Pro Controller) has one
 * actuator with a low and a high band. Each actuator gets both: the left
 * motor drives the low band at 160 Hz, the right motor the high band at
 * 320 Hz, so a Joy-Con pair, a pair in the console and a Pro Controller
 * all shake on both sides as the Xbox pad did.
 *
 * switch-sdl2's SDL_GameControllerRumble sends to one actuator only, so
 * the port sends its own values here (pad.c falls back to SDL elsewhere).
 * The Xbox holds a value until the next one; the values are sent again
 * twice a second while a motor runs, in case the controller lets one
 * lapse. */
#include "nx_platform.h"

#include <switch.h>

#include <stdio.h>
#include <string.h>

#define PADS 8
#define RESEND_FRAMES 30

typedef struct Rumble {
    u32 styles[2]; /* player npad, console npad: what the handles are for */
    HidVibrationDeviceHandle handles[4];
    int count;
    float low, high;
    int age;
} Rumble;

static Rumble pads[PADS];
static int stopped;

/* An npad's one style bit, or 0 with nothing on it. */
static u32 style_of(HidNpadIdType id)
{
    static const u32 order[] = {HidNpadStyleTag_NpadFullKey, HidNpadStyleTag_NpadHandheld,
                                HidNpadStyleTag_NpadJoyDual, HidNpadStyleTag_NpadJoyLeft,
                                HidNpadStyleTag_NpadJoyRight};
    u32 set = hidGetNpadStyleSet(id);

    for (size_t i = 0; i < sizeof(order) / sizeof(order[0]); i++)
        if (set & order[i])
            return order[i];
    return 0;
}

static int add_npad(Rumble *r, HidNpadIdType id, u32 style)
{
    int n = (style == HidNpadStyleTag_NpadJoyLeft || style == HidNpadStyleTag_NpadJoyRight) ? 1 : 2;
    Result rc = hidInitializeVibrationDevices(r->handles + r->count, n, id, (HidNpadStyleTag)style);

    if (R_FAILED(rc)) {
        printf("gdl: rumble: npad 0x%X has no vibration devices (0x%X)\n", (unsigned)id, (unsigned)rc);
        return -1;
    }
    printf("gdl: rumble: npad 0x%X style 0x%X, %d actuators\n", (unsigned)id, (unsigned)style, n);
    r->count += n;
    return 0;
}

/* SDL's joystick `index` reads player npad `index`, and the first one
 * reads the Joy-Con in the console as well, so that one rumbles both
 * (with sys-botbase's virtual pad as player 1, the console's own Joy-Con
 * are only reached this way). */
static int handles_for(Rumble *r, int index)
{
    HidNpadIdType player = (HidNpadIdType)(HidNpadIdType_No1 + index);
    u32 s0 = style_of(player), s1 = index == 0 ? style_of(HidNpadIdType_Handheld) : 0;

    if (r->count && r->styles[0] == s0 && r->styles[1] == s1)
        return 0;
    r->styles[0] = s0;
    r->styles[1] = s1;
    r->count = 0;
    if (s0)
        add_npad(r, player, s0);
    if (s1)
        add_npad(r, HidNpadIdType_Handheld, s1);
    return r->count ? 0 : -1;
}

/* One actuator plays both bands, and it saturates once their amplitudes
 * add up to more than it can move: with both Xbox motors at full the
 * high band was lost under the low one (docs/switch.md, check S5). So the
 * pair is scaled down together to a sum of at most RUMBLE_SUM, keeping
 * their ratio: both at full play as both at RUMBLE_SUM / 2. One motor
 * alone is unchanged. */
#define RUMBLE_SUM 1.0f

void gdl_nx_rumble_mix(float *low, float *high)
{
    float sum = *low + *high;

    if (sum > RUMBLE_SUM) {
        *low *= RUMBLE_SUM / sum;
        *high *= RUMBLE_SUM / sum;
    }
}

static void send(Rumble *r, float low, float high)
{
    HidVibrationValue v[4];

    gdl_nx_rumble_mix(&low, &high);
    for (int i = 0; i < r->count; i++) {
        v[i].amp_low = low;
        v[i].freq_low = 160.0f;
        v[i].amp_high = high;
        v[i].freq_high = 320.0f;
    }
    if (r->count)
        hidSendVibrationValues(r->handles, v, r->count);
    r->age = 0;
}

int gdl_nx_rumble(int joystick, unsigned low, unsigned high)
{
    Rumble *r;

    if (joystick < 0 || joystick >= PADS)
        return -1;
    r = &pads[joystick];
    if (handles_for(r, joystick) != 0)
        return -1;
    r->low = (low > 65535 ? 65535 : low) / 65535.0f;
    r->high = (high > 65535 ? 65535 : high) / 65535.0f;
    if (!stopped)
        send(r, r->low, r->high);
    return 0;
}

void gdl_nx_rumble_frame(void)
{
    if (stopped)
        return;
    for (int i = 0; i < PADS; i++) {
        Rumble *r = &pads[i];
        if (r->count && (r->low > 0 || r->high > 0) && ++r->age >= RESEND_FRAMES)
            send(r, r->low, r->high);
    }
}

void gdl_nx_rumble_stop(void)
{
    for (int i = 0; i < PADS; i++)
        if (pads[i].count)
            send(&pads[i], 0, 0);
    stopped = 1;
}

void gdl_nx_rumble_resume(void)
{
    stopped = 0;
    for (int i = 0; i < PADS; i++)
        if (pads[i].count && (pads[i].low > 0 || pads[i].high > 0))
            send(&pads[i], pads[i].low, pads[i].high);
}
