/* code\game\controls.c, serve_mtap to PlayerControls. Not a unit itself: the
 * controls units include it, cc.py drops the functions outside each unit's
 * range, and statics.txt exports the statics the other units and the asm call.
 * The register-argument statics (CheckSpecials, setAnalogButton, joyReadPad,
 * joyGetStatus, MtapOpenPort) take their registers only with their callers
 * in the TU, so the file carries their callers; PlayerControls and
 * joyGetStatus are drafts no unit covers yet. The PS2 pad and multitap calls go by the names
 * of the folded fakelib stubs that symbols.txt gives their addresses. */
#include "shared/gdl_static.h"
#include <math.h>
#include <string.h>
#include "shared/playercontrol.h"
#include "game/controls.h"

typedef struct JoyButtonStatus {
    unsigned char flags;
    unsigned char value;
} JoyButtonStatus;

typedef struct SPSTEP {
    unsigned int buttons; /* bit 15: any of them, bit 14: none of them */
    int minframes;
    int maxframes;        /* -1 ends the move; 0 means 6 */
} SPSTEP;

typedef struct SPECIAL {
    int type;
    int joyonly;
    SPSTEP data[16];
} SPECIAL; /* 0xC8 */

typedef struct VibratorInfo {
    int on;
    int time;
} VibratorInfo;

/* controls.c data (src/bss and src/data units). */
extern unsigned int sw_cnt[4][12];
extern unsigned int plr_sw_idx[4];
extern SPMOVE SpecialMoves[4][13];
extern float JoyAng[7][7];
extern float JoyMag[7][7];
extern unsigned int plr_levels[4];
extern int aiPadLastState[4];
extern unsigned char abHasActuator[4];
extern int updated;
extern unsigned int plr_sw_cnt[4];
extern unsigned int aallPadDmaBuffer[4][16];
extern int aiPadTermID[4];
extern unsigned int old_plr_levels[4];
extern unsigned int right_jstick[4];
extern unsigned int plr_repedges[4];
extern unsigned int sw_idx[4][12];
extern unsigned int plr_edges[4];
extern int controller_lost;
extern int controls_poll_mtap;
extern int joy_timeout[4];
extern int mtap_port_open[2];
extern int joy_port_open[8];
extern volatile int joy_port_busy;
extern int joy_port_state;
extern int mtap_lib;
extern int ctrls_initialized;
extern int ctrls_mutex;
extern int disable_player_controls;
extern int rep_speed[14];
extern int joy_remap[4];
extern int joy_assigned[4];
extern int joy_connected[4];
extern int aiPadPhase[4];
extern int aiPadType[4];
extern SPECIAL SpecialData[13];
extern unsigned int remap[10][4][2];
extern float magval[5];
extern int angidx[16];
extern float vibe_inten[5];

/* The communal control arrays. Their PDB names don't follow one PDB->XBE
 * delta, so they keep lbl_ names here; the names are by use. */
extern unsigned int lbl_00BEAD40[4];
extern VibratorInfo lbl_00BEAD60[4];
extern unsigned int lbl_00BEAD80[4];
extern int lbl_00BEAD90[2];
extern unsigned int lbl_00BEADA0[4];
extern float lbl_00BEAEB0[4];
extern unsigned int lbl_00BEAEC0[4];
extern unsigned int lbl_00BEAED0[4];
extern unsigned int lbl_00BEAEE0;
extern int lbl_00BEAEE8[2];
/* The high word of OptionEdges (0xBEAEF0, 8 bytes): JoyAnyLevel. */
#define lbl_00BEAEF4 (((unsigned int *)&OptionEdges)[1])
extern float lbl_00BEAF00[4];
extern int lbl_00BEAF10;
extern unsigned int lbl_00BEAF20[4];
extern float lbl_00BEAF30[4];
extern float lbl_00BEAF40[4];
extern unsigned int lbl_00BEAF50[4];
/* OptionEdges is 8 bytes (main.h); cl 13 reaches its low word through the
 * 4-byte declaration, other compilers get the real size, so the high word
 * (JoyAnyLevel) stays inside the object. */
#ifdef _MSC_VER
extern unsigned int OptionEdges;
#else
extern unsigned __int64 OptionEdges;
#endif
#define OptionOlds lbl_00BEAD40
#define vibrators lbl_00BEAD60
#define JoyLevels lbl_00BEAD80
#define mtap_card_status lbl_00BEAD90
#define pend_levels lbl_00BEADA0
#define JoyFireAng lbl_00BEAEB0
#define JoyRepEdges lbl_00BEAEC0
#define StartEdges lbl_00BEAED0
#define JoyAnyEdge lbl_00BEAEE0
#define mtap_status lbl_00BEAEE8
#define JoyAnyLevel lbl_00BEAEF4
#define JoyFireMag lbl_00BEAF00
#define joy_frame_flag lbl_00BEAF10
#define pend_right lbl_00BEAF20
#define JoyAnalogMag lbl_00BEAF30
#define JoyAnalogAng lbl_00BEAF40
#define JoyEdges lbl_00BEAF50

extern int active_players;
extern int game_mode;
extern int vb_elapsed_ctl;

/* Strings, still asm. */
extern char lbl_0011B150[];
extern char lbl_0011B160[];
extern char lbl_0011B184[];
extern char lbl_0011B1A4[];
extern char lbl_0011BBE0[];
extern char *lbl_0011BE1C[];
extern char lbl_0011BE44[];

/* printf, scePad* and sceMtap* folded into these stubs. */
void AudioEndGame();
void FatalErrorf(char *fmt, ...);
int sceMtapPortOpen();
int sceMtapGetConnection();
int sceGsSyncV();
int sceGsSetDefDrawEnv();
int scePadRead();
int scePadGetState();
int scePadInfoMode();
int scePadSetActDirect();
void G3DReadControlPadStates(void);

void ClearPlayerControl(int idx, int inactive_frames);
void ControlsUpdate(void);
void serve_vibes(void);
void InitMemCard(void);
void ReadControls(void);
void print_edges(void);

void serve_mtap(int dopoll)
{
    int i;
    joy_port_state = 100;
    for (i = 0; i < 2; i++) {
        while (joy_port_busy)
            ;
        joy_port_busy = 1;
        if (sceMtapPortOpen(i) && mtap_status[i] != 2) {
            mtap_status[i] = 2;
            controller_lost &= ~0xF00;
            AudioEndGame(lbl_0011B1A4, i);
            if (sceMtapPortOpen(i + 2) && sceMtapPortOpen(i + 2))
                mtap_card_status[i] = 2;
        }
        joy_port_busy = 0;
    }
    joy_port_state = 199;
}

static int dir_edge(int _new, int _old, int mask, int shift)
{
    int d = (_new >> shift) & mask;
    if (d && !(_old & (mask << shift)))
        return d << shift;
    return 0;
}

void calc_analog_stick(int l, int r, int u, int d, float *ang, float *mag)
{
    double x, y, m;
    int t;
    t = d > u ? d : -u;
    y = t;
    t = l > r ? l : -r;
    y *= 1.0 / 255.0;
    x = t * (1.0 / 255.0);
    *ang = atan2(x, y);
    m = sqrt(x * x + y * y);
    *mag = m < 1.0 ? m : 1.0;
}

GDL_STATIC void ClearControls(void)
{
    int i;
    for (i = 0; i < 4; i++) {
        right_jstick[i] = 0;
        old_plr_levels[i] = 0;
    }
    for (i = 0; i < 4; i++) {
        plr_repedges[i] = 0;
        plr_edges[i] = 0;
        plr_levels[i] = 0;
    }
}

static void InitSpecialMoves(int plyridx)
{
    int i;
    for (i = 0; i < 13; i++) {
        SpecialMoves[plyridx][i].stage = 0;
        SpecialMoves[plyridx][i].frames = 0;
    }
}

/* Non-matching (controls.2.c): the pointer at .frames (fr[-1] is the stage)
 * gives cl's induction pointer; stack-slot order and the frames++ block's
 * placement still differ. */
static int CheckSpecials(int plyridx, int levels)
{
    int lvl, i, res = 0;
    SPMOVE *moves = SpecialMoves[plyridx];
    for (i = 0; i < sizeof(SpecialData) / sizeof(SpecialData[0]); i++) {
        int *fr = &moves[i].frames;
        if (SpecialData[i].joyonly)
            lvl = levels & 0xFF;
        else
            lvl = levels;
        for (;;) {
            int stage = fr[-1];
            unsigned int b = SpecialData[i].data[stage].buttons;
            int any = (b >> 15) & 1;
            int none = (b >> 14) & 1;
            b &= ~0x8000;
            if (stage >= 16)
                FatalErrorf(lbl_0011BBE0, i, stage, 16);
            if (b != 0xFFF) {
                if (lvl == b || (any && (lvl & b)) || (none && !(lvl & b))) {
                    int max = SpecialData[i].data[stage].maxframes;
                    if (max != -1) {
                        (*fr)++;
                        if (!max)
                            max = 6;
                        if (*fr > max) {
                            fr[-1] = 0;
                            *fr = 0;
                        }
                        break;
                    }
                } else {
                    int f = *fr;
                    *fr = 0;
                    if (f < SpecialData[i].data[stage].minframes) {
                        fr[-1] = 0;
                        break;
                    }
                    fr[-1]++;
                    continue;
                }
            }
            res = SpecialData[i].type;
            if (res) {
                InitSpecialMoves(plyridx);
                return res;
            }
            break;
        }
    }
    return res;
}

#define BTN_EDGE(n, o, m) (((n) & (m)) && !((o) & (m)) ? ((n) & (m)) : 0)

void ReadControls(void)
{
    int sw;
    unsigned int sve_plr_levels[4];
    int i;
    unsigned int dir, old_dir;
    unsigned int lvl, old, edges;
    int scheme, b;

    for (i = 0; i < 4; i++)
        sve_plr_levels[i] = plr_levels[i];
    for (i = 0; i < 4; i++)
        old_plr_levels[i] = plr_levels[i];
    if (ctrls_initialized) {
        if (!updated)
            return;
        updated = 0;
        for (i = 0; i < 4; i++) {
            plr_levels[i] = pend_levels[i];
            right_jstick[i] = pend_right[i];
        }
    } else {
        for (i = 0; i < 4; i++) {
            right_jstick[i] = 0;
            plr_levels[i] = 0;
        }
    }
    joy_port_state = 300;
    ctrls_mutex = 1;
    if (mtap_lib)
        if (controls_poll_mtap)
            serve_mtap(1);
        else
            serve_mtap(0);
    OptionEdges = 0;
    JoyAnyLevel = 0;
    JoyAnyEdge = 0;
    for (i = 0; i < 4; i++) {
        sw = joy_remap[i];
        if (sw == -1)
            sw = i;
        old = sve_plr_levels[sw];
        scheme = PlayerControl[i].scheme;
        lvl = plr_levels[sw];
        old_dir = old & 0xFF;
        dir = lvl & 0xFF;
        if (lvl) {
        for (b = 0; b < 10; b++)
            if ((remap[b][scheme][0] & lvl) || (remap[b][scheme][1] & lvl))
                lvl |= 0x100 << b;
        plr_levels[sw] = lvl;
        edges = BTN_EDGE(lvl, old, 0x40000) | BTN_EDGE(lvl, old, 0x80000) |
                BTN_EDGE(lvl, old, 0x200) | BTN_EDGE(lvl, old, 0x400) |
                BTN_EDGE(lvl, old, 0x100) | BTN_EDGE(lvl, old, 0x8000) |
                BTN_EDGE(lvl, old, 0x10000) | BTN_EDGE(lvl, old, 0x800) |
                BTN_EDGE(lvl, old, 0x1000) | BTN_EDGE(lvl, old, 0x4000) |
                BTN_EDGE(lvl, old, 0x2000) | BTN_EDGE(lvl, old, 0x20000) |
                BTN_EDGE(lvl, old, 0x200000) | BTN_EDGE(lvl, old, 0x100000) |
                BTN_EDGE(lvl, old, 0x800000) | BTN_EDGE(lvl, old, 0x400000) |
                BTN_EDGE(lvl, old, 0x8000000) | BTN_EDGE(lvl, old, 0x1000000) |
                BTN_EDGE(lvl, old, 0x2000000) | BTN_EDGE(lvl, old, 0x4000000) |
                BTN_EDGE(lvl, old, 0x20000000) | BTN_EDGE(lvl, old, 0x10000000) |
                BTN_EDGE(lvl, old, 0x80000000) | BTN_EDGE(lvl, old, 0x40000000) |
                dir_edge(dir, old_dir, 3, 0) | dir_edge(dir, old_dir, 3, 2) |
                dir_edge(dir, old_dir, 3, 4) | dir_edge(dir, old_dir, 3, 6);
        plr_edges[sw] = edges;
        plr_repedges[sw] = edges;
        if (lvl && lvl == sve_plr_levels[sw]) {
            plr_sw_cnt[sw] += vb_elapsed_ctl;
            if (plr_sw_cnt[sw] >= (unsigned int)rep_speed[plr_sw_idx[sw]]) {
                plr_sw_cnt[sw] -= rep_speed[plr_sw_idx[sw]];
                if (rep_speed[++plr_sw_idx[sw]] <= 0)
                    plr_sw_idx[sw]--;
                plr_repedges[sw] = edges | lvl;
            }
        } else {
            plr_sw_cnt[sw] = 0;
            plr_sw_idx[sw] = 0;
        }
        } else {
            plr_edges[sw] = 0;
            plr_repedges[sw] = 0;
        }
    }
    for (i = 0; i < 2; i++) {
#if defined(_M_IX86)
        lvl = plr_levels[i * 4];
#else
        /* The PS2's two multitap ports, slot 0 of each. plr_levels has 4
         * entries on the Xbox, so the second read is past its end, in
         * aiPadLastState[0], the .bss word that follows it there. Other
         * compilers lay the .bss out differently: GCC on the Switch puts
         * JoyMag after it, whose 1.0f (0x3F800000) has bit 0x2000000 set,
         * so JoyAnyLevel had it from the first read and GauntletMain went
         * into test_movies, which never reads the controls again
         * (hardware run 34: no frames after frame 5). Read what the Xbox
         * reads. */
        lvl = i ? (unsigned int)aiPadLastState[0] : plr_levels[0];
#endif
        old = OptionOlds[i];
        edges = (lvl ^ old) & lvl;
        JoyLevels[i] = lvl;
        JoyEdges[i] = edges;
        JoyRepEdges[i] = edges;
        if (lvl && lvl == old) {
            sw_cnt[i][0] += vb_elapsed_ctl;
            if ((int)sw_cnt[i][0] >= rep_speed[sw_idx[i][0]]) {
                sw_cnt[i][0] -= rep_speed[sw_idx[i][0]];
                if (rep_speed[++sw_idx[i][0]] <= 0)
                    sw_idx[i][0]--;
                JoyRepEdges[i] = edges | lvl;
            }
        } else {
            sw_cnt[i][0] = 0;
            sw_idx[i][0] = 0;
        }
        JoyAnyEdge |= edges;
        JoyAnyLevel |= lvl;
        OptionEdges |= JoyRepEdges[i];
        OptionOlds[i] = lvl;
    }
    for (i = 0; i < 4; i++) {
        pend_right[i] = 0;
        pend_levels[i] = 0;
    }
    ctrls_mutex = 0;
    joy_port_state = 399;
}

GDL_STATIC void InitJoyAng(void)
{
    int j, k;
    float a, b;
    for (j = 0, a = -3.0f; j < 7; j++, a += 1.0) {
        for (k = 0, b = 3.0f; k < 7; k++, b -= 1.0) {
            if (a == 0 && b == 0)
                JoyAng[j][k] = 0;
            else if (a == 0)
                JoyAng[j][k] = b > 0 ? 1.570796327 : -1.570796327;
            else if (b == 0)
                JoyAng[j][k] = a > 0 ? 0.0 : 3.141592654;
            else
                JoyAng[j][k] = atan2(b, a);
            JoyMag[j][k] = magval[(int)sqrt(a * a + b * b)];
        }
    }
}

void print_edges(void)
{
    int i, b;
    for (i = 0; i < 4; i++)
        if (PlayerControl[i].edges)
            for (b = 8; b <= 17; b++)
                if (PlayerControl[i].edges & (1 << b))
                    AudioEndGame(lbl_0011BE44, i, lbl_0011BE1C[b - 8]);
}

void ClearPlayerControl(int idx, int inactive_frames)
{
    PlayerControl[idx].inactive = inactive_frames;
    PlayerControl[idx].levels = 0;
    PlayerControl[idx].edges = 0;
    PlayerControl[idx].repedges = 0;
    PlayerControl[idx].special = 0;
    PlayerControl[idx].lastspecial = 0;
    PlayerControl[idx].specialdelay = 0;
    PlayerControl[idx].joyang = 0.0f;
    PlayerControl[idx].joymag = 0.0f;
    PlayerControl[idx].fireang = 0.0f;
    PlayerControl[idx].firemag = 0.0f;
}

void ClearAllPlayerControls(int inactive_frames)
{
    int i;
    if (inactive_frames < 0) {
        ClearControls();
        inactive_frames = -inactive_frames;
    }
    for (i = 0; i < 4; i++) {
        StartEdges[i] = 0;
        JoyRepEdges[i] = 0;
    }
    for (i = 0; i < 4; i++) {
        JoyEdges[i] = 0;
        JoyLevels[i] = 0;
    }
    for (i = 0; i < 4; i++)
        ClearPlayerControl(i, inactive_frames);
    JoyAnyLevel = 0;
    JoyAnyEdge = 0;
    OptionEdges = 0;
}

void InitPlayerControls(void)
{
    int i;
    for (i = 0; i < 4; i++)
        OptionOlds[i] = 0;
    memset(sw_cnt, 0, sizeof(sw_cnt));
    memset(sw_idx, 0, sizeof(sw_idx));
    disable_player_controls = 0;
    for (i = 0; i < 4; i++) {
        InitSpecialMoves(i);
        ClearPlayerControl(i, 0);
        PlayerControl[i].scheme = 0;
        PlayerControl[i].rumble = 2;
        PlayerControl[i].autoaim = 1;
        PlayerControl[i].autoattack = 1;
    }
    InitJoyAng();
}

void ResetPlayerControls(void)
{
    int i;
    for (i = 0; i < 4; i++)
        OptionOlds[i] = 0;
    memset(sw_cnt, 0, sizeof(sw_cnt));
    memset(sw_idx, 0, sizeof(sw_idx));
    disable_player_controls = 0;
    for (i = 0; i < 4; i++)
        ClearPlayerControl(i, 0);
}

void DisablePlayerControls(void)
{
    ResetPlayerControls();
    ClearAllPlayerControls(4);
    disable_player_controls = 1;
}

void EnablePlayerControls(void)
{
    ResetPlayerControls();
    ClearAllPlayerControls(4);
}

static void setDigitalButton(JoyButtonStatus *pjbs, int ispressed)
{
    pjbs->flags = 1;
    pjbs->value = ispressed ? 0xFF : 0;
}

static void setMissingButton(JoyButtonStatus *pjbs)
{
    pjbs->flags = 0;
    pjbs->value = 0;
}

GDL_STATIC void setAnalogButton(JoyButtonStatus *pjbs, int value)
{
    pjbs->flags = 3;
    if (value <= 0)
        value = 0;
    else if (value >= 0xFF)
        value = 0xFF;
    else
        value = (unsigned char)value;
    pjbs->value = value;
}

#define DIGITAL(n, byte, bit) setDigitalButton(&pbuttonlist[n], ~(rdata[byte] >> (bit)) & 1)

GDL_STATIC int joyReadPad(int port, JoyButtonStatus *pbuttonlist)
{
    unsigned char rdata[0x20];
    int slot = port & 3;
    int mtap = port / 4;

    if (!aiPadType[port])
        return -1;
    if (!joy_port_open[slot + mtap * 4])
        return 0;
    if (!scePadRead(mtap, slot, rdata))
        return 0;
    if (rdata[0])
        return 0;
    if (aiPadTermID[port]) {
        if (aiPadTermID[port] != rdata[1]) {
            aiPadTermID[port] = 0;
            return -1;
        }
    } else
        aiPadTermID[port] = rdata[1];
    if (!pbuttonlist)
        return 1;
    if (aiPadType[port] == 5) {
        setAnalogButton(&pbuttonlist[1], rdata[8]);
        setAnalogButton(&pbuttonlist[0], rdata[9]);
        setAnalogButton(&pbuttonlist[2], rdata[10]);
        setAnalogButton(&pbuttonlist[3], rdata[11]);
        setAnalogButton(&pbuttonlist[12], rdata[12]);
        setAnalogButton(&pbuttonlist[11], rdata[13]);
        setAnalogButton(&pbuttonlist[13], rdata[14]);
        setAnalogButton(&pbuttonlist[10], rdata[15]);
        DIGITAL(18, 3, 3);
        DIGITAL(19, 3, 1);
        DIGITAL(8, 3, 2);
        DIGITAL(9, 3, 0);
        DIGITAL(20, 2, 3);
        DIGITAL(23, 2, 2);
        DIGITAL(22, 2, 1);
        DIGITAL(21, 2, 0);
    } else {
        DIGITAL(0, 2, 7);
        DIGITAL(3, 2, 6);
        DIGITAL(1, 2, 5);
        DIGITAL(2, 2, 4);
        DIGITAL(20, 2, 3);
        DIGITAL(23, 2, 2);
        DIGITAL(22, 2, 1);
        DIGITAL(21, 2, 0);
        DIGITAL(10, 3, 7);
        DIGITAL(13, 3, 6);
        DIGITAL(11, 3, 5);
        DIGITAL(12, 3, 4);
        DIGITAL(18, 3, 3);
        DIGITAL(8, 3, 2);
        DIGITAL(19, 3, 1);
        DIGITAL(9, 3, 0);
    }
    if (aiPadType[port] == 4) {
        setMissingButton(&pbuttonlist[4]);
        setMissingButton(&pbuttonlist[5]);
        setMissingButton(&pbuttonlist[6]);
        setMissingButton(&pbuttonlist[7]);
        setMissingButton(&pbuttonlist[14]);
        setMissingButton(&pbuttonlist[15]);
        setMissingButton(&pbuttonlist[16]);
        setMissingButton(&pbuttonlist[17]);
        return 1;
    }
    setAnalogButton(&pbuttonlist[4], (0x80 - rdata[6]) * 2);
    setAnalogButton(&pbuttonlist[5], (rdata[6] - 0x80) * 2);
    setAnalogButton(&pbuttonlist[6], (0x80 - rdata[7]) * 2);
    setAnalogButton(&pbuttonlist[7], (rdata[7] - 0x80) * 2);
    setAnalogButton(&pbuttonlist[14], (0x80 - rdata[4]) * 2);
    setAnalogButton(&pbuttonlist[15], (rdata[4] - 0x80) * 2);
    setAnalogButton(&pbuttonlist[16], (0x80 - rdata[5]) * 2);
    setAnalogButton(&pbuttonlist[17], (rdata[5] - 0x80) * 2);
    return 1;
}

static unsigned char joyGetStatus(int idx, JoyButtonStatus *pbuttonlist)
{
    int state;
    unsigned char actalign[6];
    int id;
    int mtap = idx / 4;
    int slot = idx & 3;
    int phase, bit, r;

    if ((mtap_status[mtap] == 3 && slot > 0) || !joy_port_open[slot + mtap * 4])
        return 0;
    joy_port_state = 700;
    if (joy_port_busy)
        return 0;
    joy_port_busy = 1;
    if (!idx)
        G3DReadControlPadStates();
    state = scePadGetState(mtap, slot);
    phase = aiPadPhase[idx];
    bit = 1 << idx;
    if (!state) {
        joy_connected[idx] = 0;
        if (active_players & bit) {
            phase = 0;
            if (++joy_timeout[idx] >= 10)
                controller_lost |= bit;
        }
    } else {
        controller_lost &= ~bit;
        joy_timeout[idx] = 0;
        if (joy_connected[idx] < 2)
            joy_connected[idx]++;
    }
    switch (phase) {
    case 0:
        aiPadType[idx] = 0;
        abHasActuator[idx] = 0;
        if (state != 6 && state != 2)
            break;
        id = scePadInfoMode(mtap, slot, 1, 0);
        if (!id)
            break;
        r = scePadInfoMode(mtap, slot, 2, 0);
        if (r > 0)
            id = r;
        switch (id) {
        case 2:
            aiPadType[idx] = 4;
            phase = 0x63;
            break;
        case 4:
            aiPadType[idx] = 1;
            phase = 0x28;
            break;
        case 5:
            aiPadType[idx] = 3;
            phase = 0x63;
            break;
        case 7:
            aiPadType[idx] = 2;
            phase = 0x46;
            break;
        default:
            aiPadType[idx] = 1;
            phase = 0x63;
            break;
        }
        break;
    case 0x28:
        if (!scePadInfoMode(mtap, slot, 4, -1)) {
            phase = 0x63;
            break;
        }
        phase = 0x29;
    case 0x29:
        if (sceGsSetDefDrawEnv(mtap, slot, 1, 3) == 1)
            phase++;
        break;
    case 0x2A:
        if (sceGsSetDefDrawEnv(mtap, slot) == 1)
            phase = 0x29;
        if (!sceGsSetDefDrawEnv(mtap, slot))
            phase = 0;
        break;
    case 0x46:
        if (!sceGsSetDefDrawEnv(mtap, slot, -1, 0))
            phase = 0x4B;
        actalign[0] = 0;
        actalign[1] = 1;
        memset(&actalign[2], 0xFF, 4);
        if (sceGsSyncV(mtap, slot, actalign))
            phase++;
        break;
    case 0x47:
        if (scePadGetState(mtap, slot) != 5) {
            abHasActuator[idx] = 1;
            phase = 0x4B;
        }
        break;
    case 0x4B:
        phase = sceGsSetDefDrawEnv(mtap, slot) == 1 ? 0x4C : 0x63;
        break;
    case 0x4C:
        if (sceGsSyncV(mtap, slot) == 1)
            phase = 0x4D;
        break;
    case 0x4D:
        if (sceGsSetDefDrawEnv(mtap, slot) == 1)
            phase = 0x4C;
        if (!sceGsSetDefDrawEnv(mtap, slot)) {
            aiPadType[idx] = 5;
            phase = 0x63;
        }
        break;
    default:
        if (state != 7 && (state == 6 || state == 2)) {
            r = joyReadPad(idx, pbuttonlist);
            if (r < 0)
                phase = 0;
            if (r > 0) {
                aiPadLastState[idx] = state;
                joy_port_state = 798;
                aiPadPhase[idx] = phase;
                joy_port_busy = 0;
                return 1;
            }
        }
        break;
    }
    aiPadLastState[idx] = state;
    joy_port_state = 799;
    aiPadPhase[idx] = phase;
    joy_port_busy = 0;
    return 0;
}

void joyBeginShake(int portnum, float intensity)
{
    unsigned char actdirect[6];
    if (joy_port_busy)
        return;
    memset(actdirect, 0, sizeof(actdirect));
    actdirect[0] = 0;
    actdirect[1] = (unsigned char)(intensity * 255.0f);
    scePadSetActDirect(portnum / 4, portnum & 3, actdirect);
}

static void joyEndShake(int portnum)
{
    unsigned char actdirect[6];
    if (joy_port_busy)
        return;
    memset(actdirect, 0, sizeof(actdirect));
    scePadSetActDirect(portnum / 4, portnum & 3, actdirect);
}

void do_vibe(int p, int amt, int ticks)
{
    int rumble = PlayerControl[p].rumble;
    if (rumble) {
        amt = amt + rumble - 2;
        if (amt < 0)
            return;
        if (amt > 4)
            amt = 4;
        joyBeginShake(joy_remap[p], vibe_inten[amt]);
        vibrators[p].on = 1;
        vibrators[p].time = ticks;
    }
}

int assign_controller(int ctrl)
{
    int i;
    if (controller_lost)
        return -1;
    if (joy_assigned[ctrl] >= 0)
        return joy_assigned[ctrl];
    if (mtap_status[0] != 2 && mtap_status[1] != 2 && ctrl % 4 == 0 &&
        joy_remap[ctrl / 4] < 0) {
        i = ctrl / 4;
        joy_remap[i] = ctrl;
        joy_assigned[ctrl] = i;
        active_players |= 1 << i;
        return i;
    }
    i = ctrl % 4;
    if (joy_remap[i] == -1) {
        joy_remap[i] = ctrl;
        joy_assigned[ctrl] = i;
        active_players |= 1 << i;
        return i;
    }
    for (i = 0; i < 4; i++)
        if (joy_remap[i] == -1) {
            joy_remap[i] = ctrl;
            joy_assigned[ctrl] = i;
            active_players |= 1 << i;
            return i;
        }
    return -1;
}

GDL_STATIC void MtapOpenPort(int i, int init)
{
    int r;
    if (!mtap_lib || mtap_status[i] == 1)
        return;
    while (joy_port_busy)
        ;
    joyGetStatus(i * 4, 0);
#if defined(_M_IX86)
    if (mtap_status[i] == 2 || aiPadLastState[i * 4])
        return;
#else
    /* The PS2's two multitap ports, slot 0 of each. aiPadLastState has 4
     * entries on the Xbox, so for port 1 the original reads past its end,
     * the word that follows it in .bss there: abHasActuator's 4 bytes.
     * Read those. */
    if (mtap_status[i] == 2 ||
        (i ? (abHasActuator[0] | abHasActuator[1] | abHasActuator[2] | abHasActuator[3])
           : aiPadLastState[0]))
        return;
#endif
    joy_port_busy = 1;
    joy_port_state = 1001;
    if (!mtap_port_open[i]) {
        r = sceMtapPortOpen(i);
        mtap_port_open[i] = 1;
    } else
        r = 1;
    joy_port_state = 1002;
    if (r) {
        r = sceMtapPortOpen(i);
        joy_port_state = 1003;
        if (r) {
            mtap_status[i] = 2;
            controller_lost &= ~0xF00;
            AudioEndGame(lbl_0011B150, i);
            joy_port_state = 1013;
            sceMtapPortOpen(i + 2);
            if (sceMtapPortOpen(i + 2))
                mtap_card_status[i] = 2;
        }
    }
    joy_port_state = 1099;
    joy_port_busy = 0;
}

GDL_STATIC void init_controls(void)
{
    int i, port, slot;
    controller_lost = 0;
    controls_poll_mtap = 0;
    for (i = 0; i < 2; i++)
        mtap_card_status[i] = mtap_status[i] = 3;
    sceGsSyncV(0);
    if (mtap_lib < 0) {
        mtap_lib = 0;
        AudioEndGame(lbl_0011B160);
    } else
        mtap_lib = sceGsSyncV();
    if (!mtap_lib) {
        mtap_status[0] = 1;
        mtap_status[1] = 1;
        mtap_card_status[0] = 1;
        mtap_card_status[1] = 1;
    } else
        for (i = 0; i < 2; i++)
            MtapOpenPort(i, 1);
    for (i = 0; i < 4; i++) {
        port = i / 4;
        slot = i & 3;
        if (!joy_port_open[slot + port * 4]) {
            if (sceMtapGetConnection(port, slot, aallPadDmaBuffer[slot + port * 4]))
                joy_port_open[slot + port * 4] = 1;
            else
                AudioEndGame(lbl_0011B184, port, slot);
        }
    }
    for (i = 0; i < 4; i++) {
        aiPadTermID[i] = 0;
        aiPadLastState[i] = 0;
    }
    memset(abHasActuator, 0, sizeof(abHasActuator));
}

void InitControls(void)
{
    init_controls();
    ClearControls();
    InitMemCard();
    ctrls_initialized = 1;
}

/* The pad readers ControlsUpdate inlines. The PDB has them (get_dir,
 * get_analog_dir and get_button as globals); the linker dropped the
 * unreferenced copies, so they are static here. A button is absent
 * (flags bit 0 clear), digital or analog (bit 1, value is the pressure). */
static int padIsAnalog(int port)
{
    return aiPadType[port] >= 2 && (aiPadType[port] <= 3 || aiPadType[port] == 5);
}

static int padHasStick(int port)
{
    return aiPadType[port] >= 2 && (aiPadType[port] <= 3 || aiPadType[port] == 5);
}

static int get_dir(JoyButtonStatus *list, int dpad)
{
    if (list->flags & 1) {
        if (list->flags & 2) {
            if (dpad) {
                if (list->value > 0x20)
                    return 3;
            } else if (list->value > 0x80)
                return 3;
            else if (list->value > 0x70)
                return 2;
            else if (list->value > 0x60)
                return 1;
        } else
            return list->value ? 3 : 0;
    }
    return 0;
}

static int get_analog_dir(JoyButtonStatus *list)
{
    if (list->flags & 1) {
        if (list->flags & 2)
            return list->value;
        return list->value ? 0xFF : 0;
    }
    return 0;
}

static int get_button(int idx, JoyButtonStatus *list)
{
    if (list[idx].flags & 1) {
        if (list[idx].flags & 2)
            return list[idx].value > 5;
        return list[idx].value != 0;
    }
    return 0;
}

void ControlsUpdate(void)
{
    JoyButtonStatus but_list[24];
    int i;
    int start, scheme, select;
    int lfng_hi, lfng_lo, rfng_hi, rfng_lo;
    int dpad_left, dpad_right, dpad_up, dpad_down;
    int insertion;
    int left1, right1, up1, down1;
    int left2, right2, up2, down2;
    int analog, stick, b10, b11, b12, b13;
    int l, r, u, d;
    int plyr;

    if (!ctrls_initialized || ctrls_mutex || joy_port_busy)
        return;
    joy_frame_flag++;
    updated = 1;
    joy_port_state = 200;
    for (i = 0; i < 4; i++) {
        if (!joyGetStatus(i, but_list))
            continue;
        plyr = joy_assigned[i];
        insertion = 0;
        if (joy_connected[i] == 1) {
            if (game_mode == 0x8000 || (game_mode > 0x8007 && game_mode <= 0x8009))
                insertion = 2;
            else
                insertion = 1;
        }
        start = get_button(20, but_list) || insertion == 1;
        select = get_button(21, but_list);
        if (plyr >= 0)
            scheme = PlayerControl[plyr].scheme;
        else
            scheme = 0;
        analog = padIsAnalog(i);
        stick = padHasStick(i);
        dpad_left = get_dir(&but_list[0], 1);
        dpad_right = get_dir(&but_list[1], 1);
        dpad_up = get_dir(&but_list[2], 1);
        dpad_down = get_dir(&but_list[3], 1);
        if (stick) {
            left1 = get_dir(&but_list[4], 0);
            right1 = get_dir(&but_list[5], 0);
            up1 = get_dir(&but_list[6], 0);
            down1 = get_dir(&but_list[7], 0);
            left2 = get_dir(&but_list[14], 0);
            right2 = get_dir(&but_list[15], 0);
            up2 = get_dir(&but_list[16], 0);
            down2 = get_dir(&but_list[17], 0);
        } else {
            left1 = 0;
            right1 = 0;
            up1 = 0;
            down1 = 0;
            left2 = 0;
            right2 = 0;
            up2 = 0;
            down2 = 0;
        }
        if (scheme == 3 && (left2 || right2 || up2 || down2)) {
            left1 = left2;
            right1 = right2;
            up1 = up2;
            down1 = down2;
        }
        lfng_lo = get_button(9, but_list);
        lfng_hi = get_button(8, but_list);
        rfng_lo = get_button(19, but_list);
        rfng_hi = get_button(18, but_list);
        b12 = get_button(12, but_list);
        b11 = get_button(11, but_list);
        b13 = get_button(13, but_list) || insertion == 2;
        b10 = get_button(10, but_list);
        pend_right[i] |= (((down2 << 2 | up2) << 2 | right2) << 2) | left2;
        pend_levels[i] |= ((((((((((((((((((dpad_down != 0)) << 1 | (dpad_up != 0)) << 1 | (dpad_right != 0)) << 1 | (dpad_left != 0)) << 1 | b12) << 1 | b10) << 1 | b13) << 1 | b11) << 1 | rfng_lo) << 1 | rfng_hi) << 1 | lfng_lo) << 1 | lfng_hi) << 1 | select) << 1 | start) << 12 | down1) << 2 | up1) << 2 | right1) << 2 | left1;
        if (analog) {
            l = get_analog_dir(&but_list[4]);
            r = get_analog_dir(&but_list[5]);
            u = get_analog_dir(&but_list[6]);
            d = get_analog_dir(&but_list[7]);
            calc_analog_stick(l, r, u, d, &JoyAnalogAng[i], &JoyAnalogMag[i]);
            l = get_analog_dir(&but_list[14]);
            r = get_analog_dir(&but_list[15]);
            u = get_analog_dir(&but_list[16]);
            d = get_analog_dir(&but_list[17]);
            calc_analog_stick(l, r, u, d, &JoyFireAng[i], &JoyFireMag[i]);
            if (scheme == 3 && JoyFireMag[i] != 0) {
                JoyAnalogMag[i] = JoyFireMag[i];
                JoyAnalogAng[i] = JoyFireAng[i];
            }
        } else {
            JoyAnalogAng[i] = 0;
            JoyAnalogMag[i] = 0;
            JoyFireAng[i] = 0;
            JoyFireMag[i] = 0;
        }
    }
    joy_port_state = 299;
}

static void vibe_off(int p)
{
    vibrators[p].time = 0;
    vibrators[p].on = 0;
    joyEndShake(joy_remap[p]);
}

void serve_vibes(void)
{
    int i;
    for (i = 0; i < 4; i++) {
        if (vibrators[i].on && --vibrators[i].time < 0)
            vibe_off(i);
    }
}

void vibrators_off(void)
{
    int i;
    for (i = 0; i < 4; i++) {
        if (vibrators[i].on)
            vibe_off(i);
    }
}

void PlayerControls(void)
{
    int i, sw;
    unsigned int r;

    ControlsUpdate();
    joy_frame_flag = 0;
    if (disable_player_controls) {
        for (i = 0; i < 4; i++)
            ClearPlayerControl(i, 0);
        return;
    }
    joy_port_state = 400;
    ReadControls();
    serve_vibes();
    for (i = 0; i < 4; i++) {
        sw = joy_remap[i];
        if (sw != -1 && !PlayerControl[i].inactive) {
            unsigned int lvl;
            int x, y;
            lvl = plr_levels[sw];
            PlayerControl[i].edges = plr_edges[sw];
            PlayerControl[i].repedges = plr_repedges[sw];
            PlayerControl[i].levels = lvl;
            y = angidx[(lvl >> 4) & 0xF];
            x = angidx[lvl & 0xF];
            if (JoyAnalogMag[sw] > 0.33) {
                PlayerControl[i].joyang = JoyAnalogAng[sw];
                PlayerControl[i].joymag = JoyAnalogMag[sw];
            } else {
                PlayerControl[i].joyang = JoyAng[y][x];
                PlayerControl[i].joymag = JoyMag[y][x];
            }
        if (PlayerControl[i].scheme == 2) {
                if (JoyFireMag[sw] > 0.5) {
                    PlayerControl[i].fireang = JoyFireAng[sw];
                    PlayerControl[i].firemag = JoyFireMag[sw];
                } else if ((r = right_jstick[sw]) != 0) {
                    y = angidx[(r >> 4) & 0xF];
                    x = angidx[r & 0xF];
                    PlayerControl[i].fireang = JoyAng[y][x];
                    PlayerControl[i].firemag = JoyMag[y][x];
                } else
                    PlayerControl[i].firemag = 0;
            }
        } else {
            if (PlayerControl[i].inactive)
                PlayerControl[i].inactive--;
            PlayerControl[i].levels = 0;
            PlayerControl[i].edges = 0;
            PlayerControl[i].repedges = 0;
            PlayerControl[i].joyang = 0;
            PlayerControl[i].joymag = 0;
            PlayerControl[i].fireang = 0;
            PlayerControl[i].firemag = 0;
        }
        if (PlayerControl[i].specialdelay > 0) {
            PlayerControl[i].special = 0;
            PlayerControl[i].specialdelay--;
        } else
            PlayerControl[i].special = CheckSpecials(i, JoyLevels[i]);
        if (PlayerControl[i].special) {
            PlayerControl[i].specialdelay = 10;
            PlayerControl[i].lastspecial = PlayerControl[i].special;
        }
    }
    print_edges();
    AudioEndGame();
    joy_port_state = 499;
}
