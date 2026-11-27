/* Force-included before every port and game file (-include / /FI).
 *
 * The original is 32-bit little-endian x86 built with MSVC 7.0 (XDK 4242).
 * This header gives the game code what that compiler and the XDK headers
 * gave it, without any XDK header: fixed-width types, the MSVC calling
 * convention keywords, and the pointer-size checks for the 32-bit-first
 * build. Keep it small; anything bigger goes in a shim header.
 */
#ifndef GDL_PORT_COMPAT_H
#define GDL_PORT_COMPAT_H

#ifdef __cplusplus
#include <cstddef>
#include <cstdint>
#else
#include <stddef.h>
#include <stdint.h>
#endif

/* Calling conventions. They are real on 32-bit x86 (MSVC, or GCC/Clang
 * with -m32) and mean nothing on x86-64 or arm64. */
#if defined(_MSC_VER)
/* MSVC knows them all. */
#elif defined(__i386__)
#define __cdecl __attribute__((cdecl))
#define __stdcall __attribute__((stdcall))
#define __fastcall __attribute__((fastcall))
#define __thiscall __attribute__((thiscall))
#else
#define __cdecl
#define __stdcall
#define __fastcall
#define __thiscall
#endif

#ifndef _MSC_VER
#define __forceinline inline __attribute__((always_inline))
/* MSVC's 64-bit integer keyword, which the decomp's headers use. */
#define __int64 long long
#define __declspec(x)
#endif

/* The decomp's _MSC_VER checks pick the Xbox compiler's matching-build
 * branches; tools/scripts/gen_game.py renames them GDL_XBOX_MSVC. Only the
 * 32-bit x86 MSVC build is that compiler's kind; 64-bit MSVC (the Windows
 * game build, docs/pc64.md) takes GCC's branches, as on the Switch. */
#if defined(_MSC_VER) && defined(_M_IX86)
#define GDL_XBOX_MSVC _MSC_VER
#endif

/* GDL_PTR32 is 1 when pointers are 4 bytes, as on the Xbox. The 32-bit
 * build loads disc data in place; the 64-bit builds go through the layout
 * tables (docs/architecture.md). */
#if UINTPTR_MAX == 0xFFFFFFFFu
#define GDL_PTR32 1
#else
#define GDL_PTR32 0
#endif

#if defined(__cplusplus)
#define GDL_STATIC_ASSERT(c, m) static_assert(c, m)
#else
#define GDL_STATIC_ASSERT(c, m) _Static_assert(c, m)
#endif

GDL_STATIC_ASSERT(sizeof(int) == 4, "game code assumes 4-byte int");
GDL_STATIC_ASSERT(sizeof(short) == 2, "game code assumes 2-byte short");

/* `long` is 4 bytes on MSVC. LP64 hosts (macOS, Linux) widen it, so the
 * generator rewrites game `long` to gdl_long. */
typedef int32_t gdl_long;
typedef uint32_t gdl_ulong;

#endif /* GDL_PORT_COMPAT_H */
