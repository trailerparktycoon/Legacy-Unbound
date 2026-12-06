/* OpenGL 3.3 core function loader (gdl_gl.h), and OpenGL ES 3.2's with
 * GDL_GLES. */
#include "gdl_gl.h"

#include <SDL.h>
#include <stdio.h>
#include <string.h>

GdlGlFuncs gdl_glf;
static int loaded;

#ifdef GDL_GLES
int gdl_gles_minor = 2, gdl_gles_border = 1;

/* ES has only the float forms. */
static void(GDL_GLAPI *depth_rangef)(GLfloat n, GLfloat f);
static void(GDL_GLAPI *clear_depthf)(GLfloat d);

static void GDL_GLAPI es_depth_range(GLdouble n, GLdouble f)
{
    depth_rangef((GLfloat)n, (GLfloat)f);
}

static void GDL_GLAPI es_clear_depth(GLdouble d)
{
    clear_depthf((GLfloat)d);
}

static void *es_proc(const char *name)
{
    void *p;
    if (strcmp(name, "glDepthRange") == 0) {
        p = SDL_GL_GetProcAddress("glDepthRangef");
        memcpy(&depth_rangef, &p, sizeof(p));
        return p ? (void *)es_depth_range : NULL;
    }
    if (strcmp(name, "glClearDepth") == 0) {
        p = SDL_GL_GetProcAddress("glClearDepthf");
        memcpy(&clear_depthf, &p, sizeof(p));
        return p ? (void *)es_clear_depth : NULL;
    }
    return SDL_GL_GetProcAddress(name);
}
#define GDL_GL_PROC es_proc
#else
#define GDL_GL_PROC SDL_GL_GetProcAddress
#endif

int gdl_gl_load(void)
{
    GdlGlFuncs f;
    void *p;

    memset(&f, 0, sizeof(f));
#define GDL_GL_LOAD(ret, name, args)                                       \
    p = GDL_GL_PROC("gl" #name);                                           \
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
