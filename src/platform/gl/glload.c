/* OpenGL 3.3 core function loader (gdl_gl.h). */
#include "gdl_gl.h"

#include <SDL.h>
#include <stdio.h>
#include <string.h>

GdlGlFuncs gdl_glf;
static int loaded;

int gdl_gl_load(void)
{
    GdlGlFuncs f;
    void *p;

    memset(&f, 0, sizeof(f));
#define GDL_GL_LOAD(ret, name, args)                                       \
    p = SDL_GL_GetProcAddress("gl" #name);                                 \
    if (!p) {                                                              \
        fprintf(stderr, "gdl: GL function gl%s missing\n", #name);         \
        return -1;                                                         \
    }                                                                      \
    memcpy(&f.name, &p, sizeof(p));
    GDL_GL_FUNCS(GDL_GL_LOAD)
#undef GDL_GL_LOAD
    gdl_glf = f;
    loaded = 1;
    return 0;
}

int gdl_gl_loaded(void)
{
    return loaded;
}
