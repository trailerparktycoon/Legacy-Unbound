/* A character as it crosses the network in a netplay session
 * (docs/netplay.md, "Each player's own characters").
 *
 * The body is the game's own save record, P_SAVE (decomp
 * include/shared/player.h, 0x2A74 bytes): the bytes after the signature in
 * a U:\<slot>\Game.xsv. It holds only numbers, flags and an 8-byte name; no
 * pointers, paths or code. Every console that holds a record from another
 * console passes it through gdl_char_clamp first, so each index, count and
 * float the game reads from it is within what the game itself can produce,
 * and the result is the same bytes on every platform.
 *
 * On the wire a record is a 16-byte header and the body:
 *   0  "GDLC"
 *   4  u16 version (GDL_CHAR_VERSION)
 *   6  u8  seat of the console that owns it (0 the host, 1 to 3 joiners)
 *   7  u8  the save slot it is in, the owner's own (0 to 7)
 *   8  u32 body size (GDL_CHAR_SIZE)
 *  12  u32 FNV-1a of the body
 * all little-endian. */
#ifndef GDL_CHARREC_H
#define GDL_CHARREC_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GDL_CHAR_SIZE 0x2A74u
#define GDL_CHAR_HEADER 16u
#define GDL_CHAR_RECORD (GDL_CHAR_HEADER + GDL_CHAR_SIZE)
#define GDL_CHAR_VERSION 1u
#define GDL_CHAR_SLOTS 8

/* Brings every field of a P_SAVE image within the game's limits, in place.
 * Returns how many fields it changed: 0 for anything the game wrote. (A
 * player's own saves go through this too, into a session or a .lus file
 * and back to the disk: a limit below the game's loses progress.)
 * Clamping a clamped record changes nothing. */
unsigned gdl_char_clamp(unsigned char save[GDL_CHAR_SIZE]);

/* What 0.9.8 and earlier made of the same save, in place. They held some
 * fields below what the game gives them: a world's crystals to 99 and
 * vibration to Low, and, out of a player's sight, very long counts and
 * amounts, and the mark of a character not saved before. */
void gdl_char_cut_098(unsigned char save[GDL_CHAR_SIZE]);

/* The record for a body: clamps a copy, then writes header and body to out. */
void gdl_char_pack(unsigned char out[GDL_CHAR_RECORD], const unsigned char save[GDL_CHAR_SIZE],
                   unsigned seat, unsigned slot);

/* Reads a record: 0 and the clamped body, seat and slot, or a negative
 * reason with nothing written to save:
 *   -1 too short or too long, -2 not a record, -3 another version,
 *   -4 the body doesn't match its check, -5 seat or slot out of range. */
int gdl_char_unpack(const unsigned char *rec, size_t len, unsigned char save[GDL_CHAR_SIZE],
                    unsigned *seat, unsigned *slot);

/* The character's name as text (up to 8 characters), for logs and the lobby. */
void gdl_char_name(const unsigned char save[GDL_CHAR_SIZE], char out[9]);

/* The game's options (T:\GameOptions.opt, PREFS: eight little-endian
 * ints) within the game's limits, in place; how many fields changed. */
#define GDL_PREFS_SIZE 32u
unsigned gdl_prefs_clamp(unsigned char prefs[GDL_PREFS_SIZE]);

/* The level the game shows for a class's experience (its ExpToLevel). */
int gdl_char_level(int32_t exp);

#ifdef __cplusplus
}
#endif

#endif
