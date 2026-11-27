// bigape\g3dmath3d.cpp: the out-of-line vector constructors that store two,
// three and four floats, mat44::identity, and mat44's copy, the out-of-line
// operator= that /OPT:ICF merged with the identical copy constructor (the
// projection builders return through it). Math3D_B::CreateFrustum and
// CreateOrtho, next in the image, are a non-matching unit: g3dmath3d.2.cpp.
// The classes are cut down to what these use, with the PDB's layouts (t.txt).
//
// The retail link folded identical bodies into one (symbols_manual.txt):
// vec3's three-float constructor also serves vec4's (0x19 bytes each in the
// PDB; neither touches w), and the empty constructors are the one copy at
// 0x11550 (code\g3dmain.cpp). The Xbox build defines each kept body once,
// under the name symbols.txt makes primary; other compilers fold nothing by
// name, so the end of the file gives the folded names their own bodies.
#define G3DMATH3D_CALLS
#include "bigape/g3dmath3d.h"

#ifndef G3D_VEC3_S_DEFINED
#define G3D_VEC3_S_DEFINED
struct vec3_s {
    union {
        struct {
            float x, y, z;
        } s;
        float r[3];
    };
};

struct vec2_s {
    union {
        struct {
            float x, y;
        } s;
        float r[2];
    };
};
#endif

class vec2 : public vec2_s {
public:
    vec2(float x, float y);
};

class vec3 : public vec3_s {
public:
    vec3(float x, float y, float z);
};

vec2::vec2(float x, float y)
{
    s.x = x;
    s.y = y;
}

vec3::vec3(float x, float y, float z)
{
    s.x = x;
    s.y = y;
    s.z = z;
}

vec4::vec4(float x, float y, float z, float w)
{
    s.x = x;
    s.y = y;
    s.z = z;
    s.w = w;
}

mat44 &mat44::identity()
{
    r[0][1] = r[0][2] = r[0][3] = r[1][0] = r[1][2] = r[1][3] = r[2][0] = r[2][1] = r[2][3] = r[3][0] =
        r[3][1] = r[3][2] = 0.0f;
    r[0][0] = r[1][1] = r[2][2] = r[3][3] = 1.0f;
    return *this;
}

mat44 &mat44::operator=(const mat44 &m)
{
    row[0] = m.row[0];
    row[1] = m.row[1];
    row[2] = m.row[2];
    row[3] = m.row[3];
    return *this;
}

#ifndef _MSC_VER
// The folded names (Xbox: vec3's body at 0xAC090, the empty constructor at
// 0x11550, operator= at 0xAC110).
vec4::vec4(float x, float y, float z)
{
    s.x = x;
    s.y = y;
    s.z = z;
}

vec4::vec4()
{
}

mat44::mat44()
{
}

mat44::mat44(const mat44 &m)
{
    *this = m;
}
#endif
