/* Platform smoke test: the whole platform layer with no game code and no
 * game files. It is the first NRO the Switch build boots into, and runs
 * headless on the PC under ctest.
 *
 * - Video: a clear colour cycling blue, green, red once a second and an
 *   RGB triangle, drawn through the D3D8 layer (src/platform/xdk/gfx) into
 *   its back buffer and presented by the GL renderer, as the game will.
 * - Pads: XInputGetState on each port (src/platform/xdk/xapi). A square
 *   per port at the bottom: grey with nothing plugged in, yellow when
 *   connected, white while A is held; the left stick moves it. Each press
 *   of A, B, X or Y is logged by its Xbox name, so the positional mapping
 *   on the Switch (Nintendo B, the bottom button, is A) can be read off
 *   the log.
 * - Audio: a quiet 440 Hz tone through DirectSound (src/platform/xdk/audio),
 *   left for a second, then right.
 * - Host (gdl_platform_status): a strip at the top right. Its left square
 *   is the mode (cyan handheld, magenta docked, grey desktop), the bar
 *   beside it the screen width (full at 1920), one dot below per resume.
 *   Mode and size changes, suspends and resumes are logged, with the
 *   clock's step across a resume (it should be one frame, not the time
 *   away).
 * - Rumble: LT and RT drive the left and right motors through
 *   XInputSetState, shown as two bars under the strip.
 * - Crash: BACK with both sticks clicked in for a second, or
 *   GDL_SMOKE_CRASH=<frame>, writes to address 8, for the crash report
 *   (on the Switch, sdmc:/switch/gdl/crash-*.txt).
 * - Exit: START (+ on the Switch) and BACK (-) together, the window or
 *   applet closing, or GDL_FRAMES.
 *
 * It prints "gdl_smoke: PASS" or "gdl_smoke: FAIL (...)" once, after the
 * checks at frame 0 and frame 60 (or at exit, if that comes first), in the
 * form docs/switch.md's batch runner looks for. */
#include "d3d_internal.h"
#include "gdl_platform.h"
#include "xdk/dsound.h"
#include "xdk/xapi.h"

#include <SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 640
#define H 480
#define RATE 48000
#define CHECK_FRAME 60

typedef struct {
    float x, y, z, rhw;
    DWORD color;
} TLVertex;

static char failure[160];
static int verdict_done;

static void fail(const char *what)
{
    if (!failure[0])
        snprintf(failure, sizeof(failure), "%s", what);
}

static void verdict(void)
{
    if (verdict_done++)
        return;
    if (failure[0])
        printf("gdl_smoke: FAIL (%s)\n", failure);
    else
        printf("gdl_smoke: PASS\n");
    fflush(stdout);
}

static const DWORD clear_colors[3] = {0xFF0000C0, 0xFF00C000, 0xFFC00000};

static void rect(float x, float y, float w, float h, DWORD color)
{
    TLVertex q[4] = {{x, y, 0, 1, color},
                     {x + w, y, 0, 1, color},
                     {x + w, y + h, 0, 1, color},
                     {x, y + h, 0, 1, color}};
    D3DDevice_DrawVerticesUP(D3DPT_QUADLIST, 4, q, sizeof(TLVertex));
}

static void quad(float x, float y, float size, DWORD color)
{
    rect(x, y, size, size, color);
}

/* Host status, rumble and the crash test ---------------------------------- */

static GdlHostStatus host;
static WORD motors[4][2];

static void watch_host(void)
{
    static GdlHostStatus was;
    static uint64_t last_us;
    uint64_t now = gdl_clock_us();

    gdl_platform_status(&host);
    if (!was.mode || strcmp(was.mode, host.mode) != 0 || was.width != host.width ||
        was.height != host.height)
        printf("gdl_smoke: screen %s %dx%d\n", host.mode, host.width, host.height);
    if (host.suspends != was.suspends || host.resumes != was.resumes || host.wakes != was.wakes)
        printf("gdl_smoke: lifecycle: %u suspends, %u resumes, %u wakes; clock step %llu us\n",
               host.suspends, host.resumes, host.wakes, (unsigned long long)(now - last_us));
    was = host;
    last_us = now;
}

static void draw_host(void)
{
    DWORD mode = strcmp(host.mode, "docked") == 0     ? 0xFFFF00FF
                 : strcmp(host.mode, "handheld") == 0 ? 0xFF00FFFF
                                                      : 0xFF808080;
    unsigned dots = host.resumes < 8 ? host.resumes : 8;

    rect(440, 12, 24, 24, mode);
    rect(470, 12, 150.0f * (host.width < 1920 ? host.width : 1920) / 1920, 24, 0xFFFFFFFF);
    for (unsigned i = 0; i < dots; i++)
        rect(440 + 12.0f * i, 40, 8, 8, 0xFFFFFFFF);
    rect(470, 52, 150.0f * motors[0][0] / 65535, 8, 0xFFFF8000);
    rect(470, 64, 150.0f * motors[0][1] / 65535, 8, 0xFFFF8000);
}

/* LT and RT are the left and right motors, sent when they change. */
static void rumble(int port, HANDLE h, const XINPUT_GAMEPAD *g)
{
    XINPUT_FEEDBACK fb;
    WORD left = (WORD)(g->bAnalogButtons[XINPUT_GAMEPAD_LEFT_TRIGGER] * 257);
    WORD right = (WORD)(g->bAnalogButtons[XINPUT_GAMEPAD_RIGHT_TRIGGER] * 257);

    if (left == motors[port][0] && right == motors[port][1])
        return;
    if (!left != !motors[port][0] || !right != !motors[port][1])
        printf("gdl_smoke: rumble: port %d left %u right %u\n", port, left, right);
    memset(&fb, 0, sizeof(fb));
    fb.Rumble.wLeftMotorSpeed = left;
    fb.Rumble.wRightMotorSpeed = right;
    if (XInputSetState(h, &fb) != ERROR_SUCCESS)
        printf("gdl_smoke: rumble: port %d XInputSetState failed\n", port);
    motors[port][0] = left;
    motors[port][1] = right;
}

static void crash_now(const char *why)
{
    volatile int *volatile p = (volatile int *)8;

    printf("gdl_smoke: crash test (%s): writing to address 8\n", why);
    fflush(stdout);
    *p = 1;
}

/* BACK and both stick clicks held for a second. */
static void crash_combo(int port, const XINPUT_GAMEPAD *g)
{
    static unsigned held[4];
    const WORD combo = XINPUT_GAMEPAD_BACK | XINPUT_GAMEPAD_LEFT_THUMB | XINPUT_GAMEPAD_RIGHT_THUMB;

    held[port] = (g->wButtons & combo) == combo ? held[port] + 1 : 0;
    if (held[port] == GDL_FRAME_RATE)
        crash_now("pad combo");
}

static void host_frame(uint64_t frame, HANDLE *handles, const XINPUT_STATE *pads)
{
    static long crash_frame = -1;

    if (crash_frame < 0) {
        const char *v = getenv("GDL_SMOKE_CRASH");
        crash_frame = v && *v ? atol(v) : 0;
    }
    watch_host();
    for (int i = 0; i < 4; i++)
        if (handles[i]) {
            rumble(i, handles[i], &pads[i].Gamepad);
            crash_combo(i, &pads[i].Gamepad);
        }
    if (crash_frame > 0 && frame == (uint64_t)crash_frame)
        crash_now("GDL_SMOKE_CRASH");
}

static void draw(uint64_t frame, const XINPUT_STATE *pads, DWORD connected)
{
    static const TLVertex tri[3] = {{320, 100, 0, 1, 0xFFFF0000},
                                    {480, 380, 0, 1, 0xFF00FF00},
                                    {160, 380, 0, 1, 0xFF0000FF}};

    D3DDevice_Clear(0, NULL, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL,
                    clear_colors[(frame / GDL_FRAME_RATE) % 3], 1.0f, 0);
    D3DDevice_SetVertexShader(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
    D3DDevice_DrawVerticesUP(D3DPT_TRIANGLELIST, 3, tri, sizeof(TLVertex));
    for (int i = 0; i < 4; i++) {
        float x = 40.0f + 150.0f * i, y = 420.0f;
        DWORD c = 0xFF404040;
        if (connected & (1u << i)) {
            const XINPUT_GAMEPAD *g = &pads[i].Gamepad;
            x += g->sThumbLX / 32768.0f * 30.0f;
            y -= g->sThumbLY / 32768.0f * 30.0f;
            c = g->bAnalogButtons[XINPUT_GAMEPAD_A] > 0x20 ? 0xFFFFFFFF : 0xFFFFFF00;
        }
        quad(x, y, 32.0f, c);
    }
}

/* Pixel at D3D coordinates (top-left origin), as 0xRRGGBB. */
static uint32_t pixel(const uint8_t *px, int x, int y)
{
    const uint8_t *p = px + ((H - 1 - y) * W + x) * 4;
    return ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
}

static void check_pattern(void)
{
    static uint8_t px[W * H * 4];
    uint32_t bg, mid;

    if (!gdl_glb_available()) {
        printf("gdl_smoke: video: no GL context, pattern not checked\n");
        return;
    }
    if (gdl_glb_read_back(0, 0, W, H, px) != 0) {
        fail("back buffer read-back failed");
        return;
    }
    bg = pixel(px, 8, 8);
    mid = pixel(px, 320, 287); /* the triangle's centroid */
    printf("gdl_smoke: video: background %06X, triangle centre %06X\n", (unsigned)bg, (unsigned)mid);
    if (bg != 0x0000C0)
        fail("clear colour wrong");
    for (int s = 0; s < 24; s += 8) {
        unsigned c = (mid >> s) & 0xFF;
        if (c < 0x40 || c > 0xC0)
            fail("triangle colours wrong");
    }
}

/* Two seconds of 16-bit stereo: a tone on the left, then on the right. */
static LPDIRECTSOUNDBUFFER start_tone(void)
{
    static int16_t samples[RATE * 2 * 2];
    WAVEFORMATEX f;
    DSBUFFERDESC d;
    LPDIRECTSOUNDBUFFER b = NULL;
    LPDIRECTSOUND ds = NULL;

    for (int i = 0; i < RATE * 2; i++) {
        int16_t v = (int16_t)(3000.0 * sin(2.0 * 3.14159265358979 * 440.0 * i / RATE));
        samples[i * 2] = i < RATE ? v : 0;
        samples[i * 2 + 1] = i < RATE ? 0 : v;
    }
    memset(&f, 0, sizeof(f));
    f.wFormatTag = WAVE_FORMAT_PCM;
    f.nChannels = 2;
    f.nSamplesPerSec = RATE;
    f.wBitsPerSample = 16;
    f.nBlockAlign = 4;
    f.nAvgBytesPerSec = RATE * 4;
    memset(&d, 0, sizeof(d));
    d.dwSize = sizeof(d);
    d.dwBufferBytes = sizeof(samples);
    d.lpwfxFormat = &f;
    if (DirectSoundCreate(NULL, &ds, NULL) != S_OK ||
        IDirectSound_CreateSoundBuffer(ds, &d, &b, NULL) != S_OK || !b) {
        fail("DirectSound buffer not created");
        return NULL;
    }
    if (IDirectSoundBuffer_SetBufferData(b, samples, sizeof(samples)) != S_OK ||
        IDirectSoundBuffer_Play(b, 0, 0, DSBPLAY_LOOPING) != S_OK)
        fail("DirectSound buffer would not play");
    return b;
}

static void check_tone(LPDIRECTSOUNDBUFFER b)
{
    DWORD status = 0, play = 0, write = 0;

    if (!b)
        return;
    IDirectSoundBuffer_GetStatus(b, &status);
    IDirectSoundBuffer_GetCurrentPosition(b, &play, &write);
    printf("gdl_smoke: audio: status %lu, play cursor %lu\n", (unsigned long)status,
           (unsigned long)play);
    if (!(status & DSBSTATUS_PLAYING))
        fail("tone not playing");
    else if (play == 0)
        fail("mixer did not advance the tone");
}

int main(int argc, char **argv)
{
    D3DPRESENT_PARAMETERS pp;
    D3DDevice *dev = NULL;
    LPDIRECTSOUNDBUFFER tone;
    HANDLE handles[4] = {0};
    XINPUT_STATE pads[4];
    DWORD connected = 0, seen = 0;
    unsigned face_down[4] = {0};
    int quit = 0;

    (void)argc;
    (void)argv;
    SDL_SetMainReady();
    gdl_config_load();
    if (gdl_platform_init() != 0) {
        printf("gdl_smoke: FAIL (platform init)\n");
        return 1;
    }

    /* The back buffer the Xbox game asks for; Swap ends the platform frame. */
    memset(&pp, 0, sizeof(pp));
    pp.BackBufferWidth = W;
    pp.BackBufferHeight = H;
    pp.BackBufferFormat = D3DFMT_A8R8G8B8;
    pp.EnableAutoDepthStencil = 1;
    pp.AutoDepthStencilFormat = D3DFMT_D24S8;
    if (Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, 0x40, &pp, &dev) != S_OK)
        fail("D3D device not created");
    D3D__RenderState[D3DRS_LIGHTING] = 0;
    D3DDevice_SetRenderState_ZEnable(D3DZB_FALSE);
    D3DDevice_SetRenderState_CullMode(D3DCULL_NONE);
    D3D__TextureState[0][D3DTSS_COLOROP] = D3DTOP_SELECTARG2;
    D3D__TextureState[0][D3DTSS_COLORARG2] = D3DTA_DIFFUSE;
    D3D__TextureState[0][D3DTSS_ALPHAOP] = D3DTOP_SELECTARG2;
    D3D__TextureState[0][D3DTSS_ALPHAARG2] = D3DTA_DIFFUSE;

    XInitDevices(0, NULL);
    tone = start_tone();

    while (!quit && gdl_platform_poll()) {
        uint64_t frame = gdl_clock_frame();
        DWORD now = XGetDevices(XDEVICE_TYPE_GAMEPAD);

        for (int i = 0; i < 4; i++) {
            DWORD bit = 1u << i;
            if ((now & bit) && !handles[i]) {
                handles[i] = XInputOpen(XDEVICE_TYPE_GAMEPAD, (DWORD)i, XDEVICE_NO_SLOT, NULL);
                if (handles[i] && !(seen & bit))
                    printf("gdl_smoke: pad: port %d connected\n", i);
                seen |= bit;
            } else if (!(now & bit) && handles[i]) {
                XInputClose(handles[i]);
                handles[i] = NULL;
                printf("gdl_smoke: pad: port %d removed\n", i);
            }
            memset(&pads[i], 0, sizeof(pads[i]));
            if (handles[i] && XInputGetState(handles[i], &pads[i]) == ERROR_SUCCESS) {
                static const char face[4] = {'A', 'B', 'X', 'Y'};
                WORD b = pads[i].Gamepad.wButtons;
                for (int k = 0; k < 4; k++) {
                    int down = pads[i].Gamepad.bAnalogButtons[k] > 0x20;
                    if (down && !(face_down[i] & (1u << k)))
                        printf("gdl_smoke: pad: port %d %c\n", i, face[k]);
                    face_down[i] = down ? face_down[i] | (1u << k) : face_down[i] & ~(1u << k);
                }
                if ((b & XINPUT_GAMEPAD_START) && (b & XINPUT_GAMEPAD_BACK))
                    quit = 1;
            }
        }
        connected = 0;
        for (int i = 0; i < 4; i++)
            if (handles[i])
                connected |= 1u << i;

        host_frame(frame, handles, pads);
        draw(frame, pads, connected);
        draw_host();
        if (frame == 0)
            check_pattern();
        if (frame == CHECK_FRAME) {
            check_tone(tone);
            verdict();
        }
        D3DDevice_Swap(0);
        if (gdl_config.max_frames && gdl_clock_frame() >= (uint64_t)gdl_config.max_frames)
            break;
    }
    if (!verdict_done) {
        if (gdl_clock_frame() > 1)
            check_tone(tone);
        verdict();
    }
    printf("gdl_smoke: %llu frames, pads seen 0x%lX, %d GL programs\n",
           (unsigned long long)gdl_clock_frame(), (unsigned long)seen, gdl_glb_program_count);
    if (tone)
        IDirectSoundBuffer_Stop(tone);
    gdl_d3d_shutdown();
    gdl_platform_shutdown();
    return failure[0] ? 1 : 0;
}
