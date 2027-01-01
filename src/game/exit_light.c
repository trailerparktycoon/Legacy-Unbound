/* Textures stopped at their edges, where the game lets every one wrap and
 * the filter mixes in the opposite edge (LU #6).
 *
 * The light over an open exit or portal, at its top and bottom
 * (src/game/patches.txt, pbDrawObject).
 *
 * The light is a picture book: one model a frame, EXIT_ACTIVE4F02 to F16 in
 * the Tower's items and EXIT_ACTIV12F02 and so on in the other realms',
 * swapped by the items' ANIM.PS2. */
#include <string.h>

#include "xdk/d3d8.h"

static void address_v(DWORD how)
{
    D3D__TextureState[0][D3DTSS_ADDRESSV] = how;
}

/* Before a model is drawn, with its name (or NULL); after it, with NULL. */
void gdl_exit_light(const char *name)
{
    static int on;
    static DWORD before; /* how the texture was addressed */

    if (name && strncmp(name, "EXIT_ACTIV", 10) == 0) {
        if (!on)
            before = D3D__TextureState[0][D3DTSS_ADDRESSV];
        address_v(D3DTADDRESS_CLAMPTOEDGE);
        on = 1;
    } else if (on) {
        address_v(before);
        on = 0;
    }
}

/* A picture on the screen that shows its texture once, or part of it
 * (patches.txt, DrawBlit). The game stops a quarter of a texel short of the
 * right and bottom edges, enough where a pixel is a texel; drawn larger, the
 * last row took a share of the first: a dark line across the shop's scrolls,
 * where the two halves of their picture meet. once: 1 before it is drawn, 0
 * after. */
void gdl_blit_edges(int once)
{
    static int on;
    static DWORD before[2];

    if (once && !on) {
        before[0] = D3D__TextureState[0][D3DTSS_ADDRESSU];
        before[1] = D3D__TextureState[0][D3DTSS_ADDRESSV];
        D3D__TextureState[0][D3DTSS_ADDRESSU] = D3DTADDRESS_CLAMPTOEDGE;
        D3D__TextureState[0][D3DTSS_ADDRESSV] = D3DTADDRESS_CLAMPTOEDGE;
        on = 1;
    } else if (!once && on) {
        D3D__TextureState[0][D3DTSS_ADDRESSU] = before[0];
        D3D__TextureState[0][D3DTSS_ADDRESSV] = before[1];
        on = 0;
    }
}
