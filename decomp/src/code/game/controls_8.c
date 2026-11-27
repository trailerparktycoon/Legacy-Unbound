/* code\game\controls.c: MtapOpenPort, init_controls, InitControls and
 * ControlsUpdate, serve_vibes,
 * vibrators_off and PlayerControls (0x2FFB0-0x30E00), from controls_whole.c. ControlsUpdate
 * calls the asm joyGetStatus with ebx and inlines the pad readers. */
#include "controls_whole.c"
