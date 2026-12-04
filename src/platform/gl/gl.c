/* OpenGL 3.3 core renderer entry points for the SDL layer. The Direct3D 8
 * layer (src/platform/xdk/gfx) draws into its own framebuffer object; each
 * frame end presents that to the window, or clears when no device exists. */
#include "gdl_platform.h"
#include "gdl_gl.h"

#include <stdio.h>
#include <stdlib.h>

/* src/platform/xdk/gfx: blits the device's back buffer into the window's
 * framebuffer. Returns 0 when there is no device yet. */
int gdl_d3d_present(int width, int height);

static int ready;

int gdl_gl_init(void)
{
    const char *version;

    if (gdl_gl_load() != 0)
        return -1;
    version = (const char *)GLF(GetString)(GL_VERSION);
    if (!version) {
        fprintf(stderr, "gdl: GL context has no version string\n");
        return -1;
    }
    fprintf(stderr, "gdl: GL %s (%s)\n", version, (const char *)GLF(GetString)(GL_RENDERER));
    ready = 1;
    return 0;
}

int gdl_gl_ready(void)
{
    return ready;
}

void gdl_gl_begin_frame(int width, int height)
{
    if (gdl_d3d_present(width, height))
        return;
    GLF(BindFramebuffer)(GL_FRAMEBUFFER, 0);
    GLF(Viewport)(0, 0, width, height);
    GLF(ClearColor)(0.0f, 0.0f, 0.0f, 1.0f);
    GLF(Clear)(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
}

int gdl_gl_read_window(void *rgb, int width, int height)
{
    GLint read_fb = 0;

    if (!ready || !rgb || width <= 0 || height <= 0)
        return -1;
    GLF(GetIntegerv)(GL_READ_FRAMEBUFFER_BINDING, &read_fb);
    GLF(BindFramebuffer)(GL_READ_FRAMEBUFFER, 0);
    GLF(PixelStorei)(GL_PACK_ALIGNMENT, 1);
    GLF(ReadPixels)(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, rgb);
    GLF(PixelStorei)(GL_PACK_ALIGNMENT, 4);
    GLF(BindFramebuffer)(GL_READ_FRAMEBUFFER, (GLuint)read_fb);
    return 0;
}

unsigned gdl_gl_swap_begin(void)
{
    GLint was = 0;

    if (!ready)
        return 0;
    GLF(GetIntegerv)(GL_DRAW_FRAMEBUFFER_BINDING, &was);
    if (was)
        GLF(BindFramebuffer)(GL_DRAW_FRAMEBUFFER, 0);
    return (unsigned)was;
}

void gdl_gl_swap_end(unsigned was)
{
    if (ready && was)
        GLF(BindFramebuffer)(GL_DRAW_FRAMEBUFFER, (GLuint)was);
}

int gdl_gl_save_window(const char *path, int width, int height)
{
    unsigned char *px;
    FILE *f = NULL;
    int y;

    if (!ready || width <= 0 || height <= 0)
        return -1;
    px = (unsigned char *)malloc((size_t)width * height * 3);
    if (!px)
        return -1;
    if (gdl_gl_read_window(px, width, height) == 0)
        f = fopen(path, "wb");
    if (f) {
        fprintf(f, "P6\n%d %d\n255\n", width, height);
        for (y = height - 1; y >= 0; y--)
            fwrite(px + (size_t)y * width * 3, 1, (size_t)width * 3, f);
        fclose(f);
    }
    free(px);
    return f ? 0 : -1;
}
