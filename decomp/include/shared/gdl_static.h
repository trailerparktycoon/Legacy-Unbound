/* GDL_STATIC marks a file static that config/xbox/statics.txt exports
 * (docs/build.md, "Statics"). cl compiles it as static, so the code
 * matches, and cc.py makes the symbol external afterwards for the asm in
 * other units. Other compilers see no keyword: the definition is global,
 * and C in other units links to it directly, as there is no cc.py step. */
#ifndef SHARED_GDL_STATIC_H
#define SHARED_GDL_STATIC_H

#ifdef _MSC_VER
#define GDL_STATIC static
#else
#define GDL_STATIC
#endif

#endif
