/* The port's own OpenGL 3.3 core loader: the types, the constants and the
 * functions the renderer uses, loaded through SDL_GL_GetProcAddress. The
 * values are the public numbers from the OpenGL 3.3 core specification.
 *
 * GDL_GLES (Android, docs/android.md): the same table over OpenGL ES 3.2,
 * which has every function and constant here with the same numbers, except
 * glDepthRange and glClearDepth, which take floats there (glDepthRangef,
 * glClearDepthf); the loader puts double-taking shims in their place.
 *
 * Functions are called through one table, `GLF(Name)` for glName, so these
 * declarations never clash with a system <GL/gl.h>. Don't include both in
 * one file.
 */
#ifndef GDL_GL_H
#define GDL_GL_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32) && !defined(_WIN64)
#define GDL_GLAPI __stdcall
#else
#define GDL_GLAPI
#endif

typedef unsigned int GLenum;
typedef unsigned char GLboolean;
typedef unsigned int GLbitfield;
typedef void GLvoid;
typedef int GLint;
typedef int GLsizei;
typedef unsigned int GLuint;
typedef unsigned char GLubyte;
typedef float GLfloat;
typedef double GLdouble;
typedef char GLchar;
typedef ptrdiff_t GLintptr;
typedef ptrdiff_t GLsizeiptr;
typedef struct __GLsync *GLsync;
typedef unsigned long long GLuint64;

#define GL_FALSE 0
#define GL_TRUE 1
#define GL_NONE 0
#define GL_ZERO 0
#define GL_ONE 1
#define GL_NO_ERROR 0
#define GL_COMPRESSED_RGBA_BPTC_UNORM 0x8E8C

#define GL_POINTS 0x0000
#define GL_LINES 0x0001
#define GL_LINE_LOOP 0x0002
#define GL_LINE_STRIP 0x0003
#define GL_TRIANGLES 0x0004
#define GL_TRIANGLE_STRIP 0x0005
#define GL_TRIANGLE_FAN 0x0006

#define GL_NEVER 0x0200
#define GL_ALWAYS 0x0207
#define GL_SRC_ALPHA 0x0302
#define GL_ONE_MINUS_SRC_ALPHA 0x0303
#define GL_FRONT 0x0404
#define GL_BACK 0x0405
#define GL_FRONT_AND_BACK 0x0408
#define GL_CW 0x0900
#define GL_CCW 0x0901
#define GL_CULL_FACE 0x0B44
#define GL_DEPTH_TEST 0x0B71
#define GL_STENCIL_TEST 0x0B90
#define GL_DITHER 0x0BD0
#define GL_BLEND 0x0BE2
#define GL_SCISSOR_TEST 0x0C11
#define GL_UNPACK_ALIGNMENT 0x0CF5
#define GL_PACK_ALIGNMENT 0x0D05
#define GL_TEXTURE_2D 0x0DE1
#define GL_UNSIGNED_BYTE 0x1401
#define GL_UNSIGNED_SHORT 0x1403
#define GL_UNSIGNED_INT 0x1405
#define GL_FLOAT 0x1406
#define GL_KEEP 0x1E00
#define GL_RGBA 0x1908
#define GL_VENDOR 0x1F00
#define GL_RENDERER 0x1F01
#define GL_VERSION 0x1F02
#define GL_NEAREST 0x2600
#define GL_LINEAR 0x2601
#define GL_NEAREST_MIPMAP_NEAREST 0x2700
#define GL_LINEAR_MIPMAP_NEAREST 0x2701
#define GL_NEAREST_MIPMAP_LINEAR 0x2702
#define GL_LINEAR_MIPMAP_LINEAR 0x2703
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_REPEAT 0x2901
#define GL_FUNC_ADD 0x8006
#define GL_CLAMP_TO_BORDER 0x812D
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_TEXTURE_MAX_LEVEL 0x813D
#define GL_MIRRORED_REPEAT 0x8370
#define GL_TEXTURE_BORDER_COLOR 0x1004
#define GL_RGBA8 0x8058
#define GL_TEXTURE0 0x84C0
#define GL_ARRAY_BUFFER 0x8892
#define GL_ELEMENT_ARRAY_BUFFER 0x8893
#define GL_STREAM_DRAW 0x88E0
#define GL_MAP_WRITE_BIT 0x0002
#define GL_MAP_INVALIDATE_RANGE_BIT 0x0004
#define GL_MAP_INVALIDATE_BUFFER_BIT 0x0008
#define GL_MAP_UNSYNCHRONIZED_BIT 0x0020
#define GL_MAP_PERSISTENT_BIT 0x0040
#define GL_MAP_COHERENT_BIT 0x0080
#define GL_SYNC_GPU_COMMANDS_COMPLETE 0x9117
#define GL_ALREADY_SIGNALED 0x911A
#define GL_TIMEOUT_EXPIRED 0x911B
#define GL_CONDITION_SATISFIED 0x911C
#define GL_SYNC_FLUSH_COMMANDS_BIT 0x0001
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_VERTEX_SHADER 0x8B31
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_INFO_LOG_LENGTH 0x8B84
#define GL_COLOR_BUFFER_BIT 0x00004000
#define GL_DEPTH_BUFFER_BIT 0x00000100
#define GL_STENCIL_BUFFER_BIT 0x00000400
#define GL_READ_FRAMEBUFFER 0x8CA8
#define GL_READ_FRAMEBUFFER_BINDING 0x8CAA
#define GL_DRAW_FRAMEBUFFER_BINDING 0x8CA6
#define GL_MAX_TEXTURE_SIZE 0x0D33
#define GL_MAX_RENDERBUFFER_SIZE 0x84E8
#define GL_RGB 0x1907
#define GL_DRAW_FRAMEBUFFER 0x8CA9
#define GL_FRAMEBUFFER 0x8D40
#define GL_RENDERBUFFER 0x8D41
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#define GL_COLOR_ATTACHMENT0 0x8CE0
#define GL_DEPTH_STENCIL_ATTACHMENT 0x821A
#define GL_DEPTH24_STENCIL8 0x88F0
#define GL_MAX_SAMPLES 0x8D57
#define GL_TEXTURE_MAX_ANISOTROPY 0x84FE
#define GL_MAX_TEXTURE_MAX_ANISOTROPY 0x84FF

/* X(return type, name without "gl", parameter list) */
#define GDL_GL_FUNCS(X)                                                                          \
    X(const GLubyte *, GetString, (GLenum name))                                                 \
    X(GLenum, GetError, (void))                                                                  \
    X(void, GetIntegerv, (GLenum name, GLint *v))                                                \
    X(void, Enable, (GLenum cap))                                                                \
    X(void, Disable, (GLenum cap))                                                               \
    X(void, Viewport, (GLint x, GLint y, GLsizei w, GLsizei h))                                  \
    X(void, Scissor, (GLint x, GLint y, GLsizei w, GLsizei h))                                   \
    X(void, DepthRange, (GLdouble n, GLdouble f))                                                \
    X(void, ClearColor, (GLfloat r, GLfloat g, GLfloat b, GLfloat a))                            \
    X(void, ClearDepth, (GLdouble d))                                                            \
    X(void, ClearStencil, (GLint s))                                                             \
    X(void, Clear, (GLbitfield mask))                                                            \
    X(void, ColorMask, (GLboolean r, GLboolean g, GLboolean b, GLboolean a))                     \
    X(void, DepthMask, (GLboolean flag))                                                         \
    X(void, DepthFunc, (GLenum func))                                                            \
    X(void, BlendFunc, (GLenum s, GLenum d))                                                     \
    X(void, BlendEquation, (GLenum mode))                                                        \
    X(void, BlendColor, (GLfloat r, GLfloat g, GLfloat b, GLfloat a))                            \
    X(void, CullFace, (GLenum mode))                                                             \
    X(void, FrontFace, (GLenum mode))                                                            \
    X(void, StencilFunc, (GLenum func, GLint ref, GLuint mask))                                  \
    X(void, StencilOp, (GLenum sf, GLenum zf, GLenum zp))                                        \
    X(void, StencilMask, (GLuint mask))                                                          \
    X(void, PixelStorei, (GLenum p, GLint v))                                                    \
    X(void, ReadPixels, (GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum t, void *p))   \
    X(void, Finish, (void))                                                                      \
    X(void, GenTextures, (GLsizei n, GLuint *t))                                                 \
    X(void, DeleteTextures, (GLsizei n, const GLuint *t))                                        \
    X(void, BindTexture, (GLenum target, GLuint t))                                              \
    X(void, ActiveTexture, (GLenum unit))                                                        \
    X(void, TexParameteri, (GLenum target, GLenum p, GLint v))                                   \
    X(void, TexParameterfv, (GLenum target, GLenum p, const GLfloat *v))                         \
    X(void, CompressedTexImage2D, (GLenum target, GLint level, GLenum ifmt, GLsizei w, GLsizei h, \
                                   GLint b, GLsizei size, const void *p))                        \
    X(void, TexImage2D, (GLenum target, GLint level, GLint ifmt, GLsizei w, GLsizei h, GLint b,  \
                         GLenum fmt, GLenum type, const void *p))                                \
    X(void, GenBuffers, (GLsizei n, GLuint *b))                                                  \
    X(void, DeleteBuffers, (GLsizei n, const GLuint *b))                                         \
    X(void, BindBuffer, (GLenum target, GLuint b))                                               \
    X(void, BufferData, (GLenum target, GLsizeiptr size, const void *data, GLenum usage))        \
    X(void, BufferSubData, (GLenum target, GLintptr off, GLsizeiptr size, const void *data))     \
    X(void *, MapBufferRange, (GLenum target, GLintptr off, GLsizeiptr len, GLbitfield access)) \
    X(GLboolean, UnmapBuffer, (GLenum target))                                                   \
    X(GLsync, FenceSync, (GLenum condition, GLbitfield flags))                                   \
    X(GLenum, ClientWaitSync, (GLsync sync, GLbitfield flags, GLuint64 timeout))                 \
    X(void, DeleteSync, (GLsync sync))                                                           \
    X(void, GenVertexArrays, (GLsizei n, GLuint *a))                                             \
    X(void, DeleteVertexArrays, (GLsizei n, const GLuint *a))                                    \
    X(void, BindVertexArray, (GLuint a))                                                         \
    X(void, EnableVertexAttribArray, (GLuint i))                                                 \
    X(void, DisableVertexAttribArray, (GLuint i))                                                \
    X(void, VertexAttribPointer, (GLuint i, GLint size, GLenum type, GLboolean norm,             \
                                  GLsizei stride, const void *p))                                \
    X(void, VertexAttrib4f, (GLuint i, GLfloat x, GLfloat y, GLfloat z, GLfloat w))              \
    X(void, DrawArrays, (GLenum mode, GLint first, GLsizei count))                               \
    X(void, DrawElements, (GLenum mode, GLsizei count, GLenum type, const void *idx))            \
    X(void, DrawElementsBaseVertex, (GLenum mode, GLsizei count, GLenum type, const void *idx,   \
                                     GLint base))                                                \
    X(GLuint, CreateShader, (GLenum type))                                                       \
    X(void, ShaderSource, (GLuint s, GLsizei n, const GLchar *const *src, const GLint *len))     \
    X(void, CompileShader, (GLuint s))                                                           \
    X(void, GetShaderiv, (GLuint s, GLenum p, GLint *v))                                         \
    X(void, GetShaderInfoLog, (GLuint s, GLsizei max, GLsizei *len, GLchar *log))                \
    X(void, DeleteShader, (GLuint s))                                                            \
    X(GLuint, CreateProgram, (void))                                                             \
    X(void, AttachShader, (GLuint p, GLuint s))                                                  \
    X(void, BindAttribLocation, (GLuint p, GLuint i, const GLchar *name))                        \
    X(void, LinkProgram, (GLuint p))                                                             \
    X(void, GetProgramiv, (GLuint p, GLenum e, GLint *v))                                        \
    X(void, GetProgramInfoLog, (GLuint p, GLsizei max, GLsizei *len, GLchar *log))               \
    X(void, DeleteProgram, (GLuint p))                                                           \
    X(void, UseProgram, (GLuint p))                                                              \
    X(GLint, GetUniformLocation, (GLuint p, const GLchar *name))                                 \
    X(void, Uniform1i, (GLint loc, GLint v))                                                     \
    X(void, Uniform1iv, (GLint loc, GLsizei n, const GLint *v))                                  \
    X(void, Uniform1f, (GLint loc, GLfloat v))                                                   \
    X(void, Uniform3fv, (GLint loc, GLsizei n, const GLfloat *v))                                \
    X(void, Uniform4fv, (GLint loc, GLsizei n, const GLfloat *v))                                \
    X(void, UniformMatrix3fv, (GLint loc, GLsizei n, GLboolean t, const GLfloat *v))             \
    X(void, UniformMatrix4fv, (GLint loc, GLsizei n, GLboolean t, const GLfloat *v))             \
    X(void, GenFramebuffers, (GLsizei n, GLuint *f))                                             \
    X(void, DeleteFramebuffers, (GLsizei n, const GLuint *f))                                    \
    X(void, BindFramebuffer, (GLenum target, GLuint f))                                          \
    X(GLenum, CheckFramebufferStatus, (GLenum target))                                           \
    X(void, FramebufferTexture2D, (GLenum target, GLenum att, GLenum textarget, GLuint t,        \
                                   GLint level))                                                 \
    X(void, FramebufferRenderbuffer, (GLenum target, GLenum att, GLenum rbt, GLuint rb))         \
    X(void, GenRenderbuffers, (GLsizei n, GLuint *r))                                            \
    X(void, DeleteRenderbuffers, (GLsizei n, const GLuint *r))                                   \
    X(void, BindRenderbuffer, (GLenum target, GLuint r))                                         \
    X(void, RenderbufferStorage, (GLenum target, GLenum ifmt, GLsizei w, GLsizei h))             \
    X(void, RenderbufferStorageMultisample, (GLenum target, GLsizei samples, GLenum ifmt,        \
                                             GLsizei w, GLsizei h))                              \
    X(void, BlitFramebuffer, (GLint sx0, GLint sy0, GLint sx1, GLint sy1, GLint dx0, GLint dy0,  \
                              GLint dx1, GLint dy1, GLbitfield mask, GLenum filter))

typedef struct GdlGlFuncs {
#define GDL_GL_MEMBER(ret, name, args) ret(GDL_GLAPI *name) args;
    GDL_GL_FUNCS(GDL_GL_MEMBER)
#undef GDL_GL_MEMBER
} GdlGlFuncs;

extern GdlGlFuncs gdl_glf;
#define GLF(name) (gdl_glf.name)

/* Loads every function with SDL_GL_GetProcAddress for the current context.
 * Returns 0 when all of them were found; otherwise prints the first missing
 * name and returns -1 (and the table must not be used). */
int gdl_gl_load(void);
/* 1 once gdl_gl_load succeeded. */
int gdl_gl_loaded(void);

#ifdef GDL_GLES
/* The context's ES minor version: 2, or 0 where only ES 3.0 was had (the
 * Android emulator on a Mac). And 1 where GL_CLAMP_TO_BORDER works (ES
 * 3.2, or GL_EXT/OES_texture_border_clamp); else edges clamp instead. */
extern int gdl_gles_minor, gdl_gles_border;
#endif

#ifdef __cplusplus
}
#endif

#endif /* GDL_GL_H */
