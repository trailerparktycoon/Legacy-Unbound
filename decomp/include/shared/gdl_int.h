/* Integer types for values that hold addresses, for builds where pointers are
 * wider than int (the port's 64-bit hosts). On the Xbox (cl 13.00, 32-bit)
 * uintptr_t and intptr_t are unsigned int and int, so code that uses them in
 * place of the original's casts compiles to the same bytes.
 *
 * GDL_PTR32 is 1 when pointers are 4 bytes. Data loaded from the disc holds
 * 4-byte offsets where the C has pointer fields; the 32-bit builds rebase
 * them in place as the original does, and the others keep the offsets and
 * add the base where they are used. */
#ifndef SHARED_GDL_INT_H
#define SHARED_GDL_INT_H

#if defined(_MSC_VER) && _MSC_VER < 1600
/* No <stdint.h> before VS2010; the guards are the ones <stddef.h> uses. */
#ifndef _INTPTR_T_DEFINED
#ifdef _M_IX86
typedef int intptr_t;
#else
typedef __int64 intptr_t;
#endif
#define _INTPTR_T_DEFINED
#endif
#ifndef _UINTPTR_T_DEFINED
#ifdef _M_IX86
typedef unsigned int uintptr_t;
#else
typedef unsigned __int64 uintptr_t;
#endif
#define _UINTPTR_T_DEFINED
#endif
typedef int int32_t;
typedef unsigned int uint32_t;
#else
#include <stdint.h>
#endif

/* The XDK's 32-bit DWORD/ULONG and LONG/HRESULT, for structs, prototypes and
 * data that the XDK, the platform or a file lays out with 4-byte fields.
 * They are long and unsigned long where long is 4 bytes (the Xbox, any
 * MSVC, 32-bit GCC), so the original's types, C++ names and code stay as
 * they were, and int32_t and uint32_t on LP64 hosts, where long is 8.
 * Where long is 4 bytes they are macros, not typedefs: cl 13.00 laid out
 * adsMoveCookedToSpu's stack frame differently (two slots swapped) when
 * its unit had two more typedefs. */
#if defined(__SIZEOF_LONG__) && __SIZEOF_LONG__ > 4
typedef int32_t gdl_long32;
typedef uint32_t gdl_ulong32;
#else
#define gdl_long32 long
#define gdl_ulong32 unsigned long
#endif

#if defined(_M_IX86) || defined(__i386__) || \
    (defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ == 4)
#define GDL_PTR32 1
#else
#define GDL_PTR32 0
#endif

/* A pointer field of disc data: the pointer on 32-bit builds, the file's
 * 4-byte offset elsewhere. */
#if GDL_PTR32
#define GDL_FILEPTR(type) type *
#else
#define GDL_FILEPTR(type) uint32_t
#endif

/* What a GDL_FILEPTR field points to once its file is set up. The 32-bit
 * builds rebased it in place, so it is the field itself (the same code as
 * the original); elsewhere it is still an offset, from base. GDL_FILEPTR_AT0
 * is for fields where 0 means none, which setup leaves 0 on both. The offset
 * is signed so a field can point back before its base. */
#if GDL_PTR32
#define GDL_FILEPTR_AT(type, base, field) (field)
#define GDL_FILEPTR_AT0(type, base, field) (field)
#else
#define GDL_FILEPTR_AT(type, base, field) \
    ((type *)((char *)(base) + (int32_t)(field)))
#define GDL_FILEPTR_AT0(type, base, field) \
    ((field) ? GDL_FILEPTR_AT(type, base, field) : (type *)0)
#endif

/* Points a GDL_FILEPTR field at ptr, somewhere in the same file as base (0
 * for none, read back with GDL_FILEPTR_AT0): the pointer itself on the
 * 32-bit builds, its offset from base elsewhere. */
#if GDL_PTR32
#define GDL_FILEPTR_SET(base, field, ptr) ((field) = (ptr))
#else
#define GDL_FILEPTR_SET(base, field, ptr) ((field) = gdl_fileptr_off((base), (ptr)))
#endif

/* For 64-bit builds that copy a disc record (its 32-bit layout) into a
 * host struct, field by field: gdl_xcopy copies bytes, GDL_XFIELD one
 * field from the record's offset off (a field of the same size in both
 * layouts), and gdl_xword reads the 4-byte word at off, such as a pointer
 * slot, which the copy widens or rebases. */
#if !GDL_PTR32
#if defined(_MSC_VER)
#define GDL_INLINE __inline
#else
#define GDL_INLINE inline
#endif
static GDL_INLINE void gdl_xcopy(void *dst, const void *src, unsigned int n)
{
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;

    while (n--)
        *d++ = *s++;
}

static GDL_INLINE uint32_t gdl_xword(const void *rec, unsigned int off)
{
    uint32_t w;

    gdl_xcopy(&w, (const char *)rec + off, 4);
    return w;
}

#define GDL_XFIELD(h, rec, off, field) \
    gdl_xcopy(&(h)->field, (const char *)(rec) + (off), sizeof((h)->field))

/* GDL_FILEPTR_SET's offset (ptr evaluated once). */
static GDL_INLINE uint32_t gdl_fileptr_off(const void *base, const void *ptr)
{
    return ptr ? (uint32_t)((const char *)ptr - (const char *)base) : 0;
}
#endif

#endif
