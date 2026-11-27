// bigape\g3dmath3d.cpp's vector and matrix classes, cut down to what the
// matched code uses, with the PDB's layouts (t.txt vec4_s, mat44_s). Every
// file that uses them includes this one header, so each is defined once.
//
// g3dmath3d.cpp itself expands the constructors inline; code\g3dmain.cpp
// calls the out-of-line copies (the retail link folded each into one body:
// symbols_manual.txt). A unit that calls them defines G3DMATH3D_CALLS
// before including this header.
#ifndef BIGAPE_G3DMATH3D_H
#define BIGAPE_G3DMATH3D_H

struct vec4_s {
    union {
        struct {
            float x, y, z, w;
        } s;
        float r[4];
    };
};

struct mat44_s {
    union {
        vec4_s row[4];
        float r[4][4];
    };
};

#ifdef G3DMATH3D_CALLS

class vec4 : public vec4_s {
public:
    vec4();
    vec4(float x, float y, float z);
    vec4(float x, float y, float z, float w);
};

class mat44 : public mat44_s {
public:
    mat44();
    mat44(const mat44 &m);
    mat44 &operator=(const mat44 &m);
    mat44 &identity();
};

#else

class vec4 : public vec4_s {
public:
    vec4() {}
    vec4(float x, float y, float z)
    {
        s.x = x;
        s.y = y;
        s.z = z;
        s.w = 1.0f;
    }
};

class mat44 : public mat44_s {
public:
    mat44() {}
    mat44(const mat44 &m) { *this = m; }
    mat44 &operator=(const mat44 &m);
};

#endif

class Math3D_B {
public:
    static mat44 CreateFrustum(const float kLeft, const float kRight, const float kBottom, const float kTop,
                               const float kZNear, const float kZFar);
    static mat44 CreateOrtho(const float kLeft, const float kRight, const float kBottom, const float kTop,
                             const float kZNear, const float kZFar);
};

#endif
