/* code\game\clock.c: the frame clock. The whole retail file
 * (0x2C700-0x2C940); ClockIRQ1ms is an empty stub folded elsewhere. */

extern unsigned int vb_elapsed;
extern float SPF;
extern unsigned int cpu_ticks;
extern float FPS;
extern unsigned int vb_elapsed_ctl;
extern int AFrame;
extern int ITime;
extern unsigned int ticks_elapsed;
extern float ATime;
extern volatile float Time; /* the original reloads it after every store */

extern unsigned __int64 AuxLevels;
extern unsigned __int64 AuxEdges;
extern volatile unsigned int vb_counter; /* counted by the vblank handler */
extern int optmenu_active;
extern int messagebox_state;
extern int game_mode;

unsigned int pbGetCPUTime(void);

/* The file's .bss (0x134394-0x1343B0), in the original's order. */
static unsigned int last_timer_count = 0;
static float last_frame_time = 0;
static unsigned int last_vb_counter = 0;
static unsigned int last_ticks = 0;
static unsigned int aframe_frac = 0;
unsigned int paused = 0; /* a global; type not in the PDB */

void ClockOncePerFrame(void)
{
    static int steptime = 0;
    int pause = 0;
    int step = 0;
    if (AuxLevels & 0x8) {
        pause = 1;
        if (AuxEdges & 0x800000000) {
            pause = 0;
            step = 1;
            steptime = 0;
        } else if (AuxLevels & 0x800000000) {
            if (steptime >= 60) {
                pause = 0;
                steptime -= 4;
            } else
                steptime += vb_elapsed_ctl;
        }
    }
    if ((AuxLevels & 0x4) && game_mode == 0x4010)
        pause = 1;
    vb_elapsed_ctl = vb_elapsed = vb_counter - last_vb_counter;
    last_vb_counter = vb_counter;
    cpu_ticks = pbGetCPUTime();
    ticks_elapsed = cpu_ticks - last_ticks;
    last_ticks = cpu_ticks;
    if (optmenu_active == 0 && messagebox_state == 0 && (!pause || step)) {
        if (step || vb_elapsed > 60 || vb_elapsed <= 0) {
            vb_elapsed = 2;
            SPF = 1.0f / 30.0f;
            FPS = 30.0f;
            ticks_elapsed = 10000000;
        } else {
            SPF = vb_elapsed * (1.0f / 60.0f);
            FPS = 1.0f / SPF;
        }
    } else {
        vb_elapsed = 0;
        if (optmenu_active != 100)
            ticks_elapsed = 0;
        SPF = 0.0f;
        FPS = 30.0f;
    }
    if (ticks_elapsed > 300000000)
        ticks_elapsed = 10000000;
    if (!pause && !optmenu_active) {
        Time += SPF;
        if (Time > 18000.0f)
            Time -= 18000.0f;
        ITime = (int)(Time * 1000.0f + 0.5f);
        ATime = Time;
        AFrame++;
        last_frame_time = Time;
    } else if (pause) {
        last_frame_time = Time;
    } else {
        last_frame_time = Time;
    }
}

void ResetClock(void)
{
    ITime = 0;
    Time = 0.0f;
    ATime = 0.0f;
    AFrame = 0;
    aframe_frac = 0;
    FPS = 0.0f;
    SPF = 0.0f;
    last_frame_time = 0.0f;
}
