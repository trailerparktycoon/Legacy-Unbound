// bigape\g3dfrustum.cpp: the constructors of Frustum_B (six 16-byte planes,
// then eight 12-byte points) and Frustum_P, which only runs Frustum_B's.
//
// Every member has an empty constructor, and the retail link folded those
// into the one body at 0x11550 (code\g3dmain.cpp). Calls to it resolve to
// the name symbols.txt makes primary there, so the members are typed with
// two of the folded names (g3dlight, gcontrolpad) cut down to their sizes;
// the real member types are vec4 and vec3 (0x10 and 0xC bytes).
class g3dlight {
public:
    g3dlight();
    float v[4];
};

class gcontrolpad {
public:
    gcontrolpad();
    float v[3];
};

class Frustum_B {
public:
    Frustum_B();
    g3dlight p0, p1, p2, p3, p4, p5;
    gcontrolpad v0, v1, v2, v3, v4, v5, v6, v7;
};

class Frustum_P : public Frustum_B {
public:
    Frustum_P();
};

Frustum_B::Frustum_B()
{
}

Frustum_P::Frustum_P()
{
}
