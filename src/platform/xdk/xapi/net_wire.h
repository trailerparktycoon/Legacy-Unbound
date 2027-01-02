/* LAN netplay's packets (net.c, docs/netplay.md): the header every
 * datagram starts with, the byte writer and reader, and the sizes that
 * keep every datagram within NETW_MAX bytes. Plain C with no sockets, so
 * tests/test_net.c can check it on its own.
 *
 * PROTO 2's header, 15 bytes:
 *
 *   "GDLN" | proto (2) | type | peer | session key (64 bits, little end)
 *
 * peer is the sender's player port: 0 for the host, 1-3 for a joiner once
 * the host let it in, NETW_NO_PEER before. The session key is the host's
 * random number, given to a joiner in the welcome; a packet with another
 * key is dropped without a word. The first six bytes ("GDLN", proto, type)
 * stay where they are in every protocol, so a console can always tell an
 * older or newer one apart and say why it can't play with it. */
#ifndef GDL_NET_WIRE_H
#define GDL_NET_WIRE_H

#include "gdl_net.h"

#include <stddef.h>
#include <stdint.h>

#define NETW_PROTO 7
#define NETW_MAX 1200    /* bytes a datagram may have: fits any path's MTU, tunnels and all */
#define NETW_HEADER 15   /* "GDLN", proto, type, peer, key */
#define NETW_PAD_BYTES 18
#define NETW_PORTS 4
#define NETW_NO_PEER 0xFF
#define NETW_CHUNK 1000  /* save bytes per T_BLOB */
/* Online, every game packet goes through the server behind a 4-byte
 * prefix ('R', room handle, peer; server/proto.go), so it may have
 * NETW_MAX - NETW_RELAY_PREFIX bytes and the datagram stays within
 * NETW_MAX. */
#define NETW_RELAY_PREFIX 4

/* The types. Their numbers are as in protocol 1. */
enum {
    T_FIND = 1, T_HERE, T_HELLO, T_WELCOME, T_REJECT, T_BLOB, T_BLOBACK, T_START, T_INPUT, T_MERGED, T_BYE,
    /* Online, straight between two consoles (not through the server): a
     * try at a direct path, and its answer (docs/online.md). */
    T_PUNCH, T_PUNCH_ACK,
    /* In the lobby, the host to each joiner and back: a sequence number
     * and the host's clock (echoed), the round trip the host has for it
     * (ms, 0xFFFF unknown) and the delay it would pick now; for the delay
     * in T_START. */
    T_PING, T_PONG,
    /* In the lobby (docs/netplay.md, "The lobby"): a joiner says whether
     * it is ready (one byte, 0 or 1), on a change and every half second;
     * the host sends each joiner who is in, who is ready and each link's
     * signal (NETW_ROSTER_BYTES), every quarter second. */
    T_READY, T_ROSTER,
    /* In the lobby, a joiner to the host: its own characters as checked
     * records (savestore.h), in chunks as T_BLOB's, and the host's answer,
     * the first chunk it still needs. Never files. */
    T_CHARS, T_CHARSACK,
    /* The mesh (docs/netplay.md, "The mesh"): a joiner to each other
     * joiner, straight (a LAN) or through the server (online), its own
     * pads for the frames that one hasn't acknowledged
     * (NETW_PEERPADS_HEAD, then the pads), every frame; in the lobby with
     * no pads, every quarter second, for the round trip. The pads are
     * hints for that player's prediction only: the host's T_MERGED stays
     * the only thing that makes a frame final. */
    T_PEERPADS,
    /* Host migration (docs/netplay.md, "Host migration"): between the
     * joiners once the host is gone, NETW_MIGRATE_HEAD (what, the term
     * claimed, the host it replaces, the sender's last final frame); an
     * ACK adds NETW_MIGRATE_ACK_HEAD and merged frames as in T_MERGED. */
    T_MIGRATE,
    /* Joining mid-game (protocol 6; docs/netplay.md, "Joining mid-game"):
     * the welcome ends with a 1 when the game is under way. Then the
     * host to the console joining, once its saves are there, what it
     * needs to start (NETW_LATE_BYTES); the session's log in chunks (the
     * offset, the host's last final frame, the length, the bytes) and its
     * answer (the log bytes it has, the frame it plays, its last final
     * frame); the frame it joins at and the delay then. And to every other
     * joiner, the characters it brings (the seat, a serial, then as
     * T_BLOB's), with their answer (the seat, the serial, the next chunk). */
    T_LATE, T_LOG, T_LOGACK, T_LATEGO,
    T_SEATRECS, T_SEATACK,
    /* Quick chat (net_chat.h): a phrase a player said, in a session. From
     * the player to the host and to the joiners it has a direct path to;
     * the host passes it on to the rest. Outside the game: it touches no
     * pad, frame or state. A build without it drops it as any type it
     * doesn't know. */
    T_CHAT,
    /* The live copy (protocol 7; docs/rollback.md, "Live copy"): the host
     * puts its game into a console whose game came apart from it. T_MERGED
     * names the copy point (NETW_MERGED_COPY_BYTES at its end), so no
     * console can run past it before it knows. At that frame's end the
     * console being copied to sends the 8-byte hash of each 4 KB page of
     * its canonical image (src/game/canon.c), the host sends what it needs
     * to make the host's image (T_PAGES: a map of the host's pages, each
     * the copied console's page with the same hash or one that follows,
     * then those pages), both in NETW_CHUNK chunks that T_PAGEACK
     * acknowledges (NETW_COPY_HEAD, then the bytes; the ack: the serial,
     * the type acknowledged, the first chunk still wanted). T_COPYDONE:
     * NETW_COPYDONE_BYTES, from a copied console its result, from any other
     * that it waits at the copy point, and from the host the end, after
     * which every console plays on. */
    T_PAGEHASH, T_PAGES, T_PAGEACK, T_COPYDONE,
    /* With each hello, just before it: the newest of the NETW_KNOWS_* this
     * console knows (one byte). Apart from the hello, whose end an older
     * build reads to the byte; one without it drops it as any type it
     * doesn't know. */
    T_KNOWS
};
/* What a build knows that one with the same network protocol, and so the
 * same net id, may not. FIRST_SEAT (0.9.10): the first host's place can be
 * given to a console joining mid-game once its host is gone
 * (docs/netplay-joining.md, 3). In T_KNOWS, and from each joiner in the game
 * at the end of every T_INPUT. */
enum { NETW_KNOWS_FIRST_SEAT = 1 };
/* T_MERGED's copy point: the copy's serial (0 none), the frame, the ports
 * copied to (mask). */
#define NETW_MERGED_COPY_BYTES (1 + 4 + 1)
/* T_PAGEHASH and T_PAGES: the serial, the whole length, the chunk, then up
 * to NETW_CHUNK bytes. */
#define NETW_COPY_HEAD (1 + 4 + 4)
/* The serial, what (NETW_COPY_*), the image's hash. */
#define NETW_COPYDONE_BYTES (1 + 1 + 8)
enum { NETW_COPY_OK = 1, NETW_COPY_FAILED, NETW_COPY_WAITING, NETW_COPY_LATE, NETW_COPY_RESUME };
/* T_LATE: the session's first delay, its first players (mask), the start
 * saves' hash, rollback and its window, difficulty and multiplayer mode,
 * then the start saves' length within the saves sent. */
#define NETW_LATE_BYTES (1 + 1 + 8 + 1 + 1 + 1 + 1 + 4)
#define NETW_LOG_HEAD (4 + 4 + 2)
enum { NETW_MIGRATE_VOTE = 1, NETW_MIGRATE_CLAIM, NETW_MIGRATE_ACK, NETW_MIGRATE_HANDOFF };
/* VOTE from a console joining mid-game whose first frame is still to come:
 * after the head, that frame (4 bytes). */
/* HANDOFF (Best connection hosts): from the host, after the head, the
 * port that is to be the host and, for each port, the merged frames that
 * one has (the host's ack of it). */
#define NETW_MIGRATE_HANDOFF_BYTES (1 + NETW_PORTS * 4)
/* T_INPUT, protocol 5: after the pads, this joiner's round trip to each
 * port's joiner (ms; as T_READY's), for Best connection hosts. */
#define NETW_INPUT_MESH_BYTES (NETW_PORTS * 2)
#define NETW_MIGRATE_HEAD (1 + 1 + 1 + 4)
/* raise to, raise frame, desync frame, first, count */
#define NETW_MIGRATE_ACK_HEAD (1 + 4 + 4 + 4 + 1)
/* T_PEERPADS: the frame through which the sender has the receiver's pads
 * (its ack), the sender's clock (ms, 16 bits), the last clock it heard
 * from the receiver and how long ago (ms; 0xFFFF none yet), so the
 * receiver has the round trip; then first and count as in T_INPUT. */
#define NETW_PEERPADS_HEAD (4 + 2 + 2 + 2 + 4 + 1)
#define NETW_PING_BYTES (4 + 8 + 2 + 1)
/* T_ROSTER: the ports in (mask), the ready ones (mask), then for each port
 * its round trip to the host (ms, 0xFFFF unknown), loss (%, 0xFF unknown)
 * and path (GDL_NET_PATH_*, or NETW_PATH_LAN). */
#define NETW_ROSTER_BYTES (1 + 1 + NETW_PORTS * 4)
/* After the room's settings (NETW_ROOM_BYTES), protocol 4: for each joiner
 * port 1-3 two addresses (IPv4 in network order, then the port low byte
 * first, as the server's): on a LAN where the host hears it from, online
 * its public and local ones as the server gave them; zeros for none. The
 * joiners send each other their pads there (online once a punch made a
 * direct path). Then for each joiner its round trip to each joiner port
 * 1-3 as it last reported it in T_READY. */
#define NETW_ROSTER_MESH_BYTES (3 * 12 + 3 * 3 * 2)
/* Then, only from a host that took the place over: port 0's two addresses,
 * as those (the first host's seat, given to another player or its own after
 * a handover). */
#define NETW_ROSTER_FIRST_BYTES 12
/* T_READY, protocol 4: after ready and the serial, this joiner's round
 * trip to each port 0-3's joiner (ms; 0xFFFF unknown or none, 0xFFFE online
 * with no direct path). */
#define NETW_READY_MESH_BYTES (NETW_PORTS * 2)
#define NETW_PATH_LAN 3

/* Signal bars for a link (the lobby's cards): 4 under 40 ms, 3 under 80, 2
 * under 150, else 1; one fewer with more than 2% loss (never under 1). 0
 * when the round trip isn't known yet; loss < 0 unknown. */
int netw_bars(int ping_ms, int loss_pct);

/* A lobby ping's round trip (us) from its pong, given how long the ping
 * and pong may have waited in the two consoles' sockets while they were
 * busy (`held`, us). Under NETW_PING_CLEAN_US the sample is exact (*clean
 * 1). Up to NETW_PING_HELD_MAX_US the network counts as half of what they
 * could have waited. Past that, one console stalled (a load, a window
 * being moved) and the sample says nothing about the network: dropped
 * (returns UINT32_MAX). Before this, a 4.4 s stall in a LAN lobby counted
 * as a 2.2 s round trip and the delay went to its cap. */
#define NETW_PING_CLEAN_US 3000u
#define NETW_PING_HELD_MAX_US 100000u
uint32_t netw_ping_sample(uint64_t rtt_us, uint64_t held_us, int *clean);
/* T_REJECT's reasons. PLAYING: the host is mid-game and can't take a player
 * now (docs/netplay.md "Rejoining"). KEPT: it could, but the only place is
 * kept for a player who lost the connection; the minutes follow (u8). */
enum { NETW_REJECT_BUILD = 1, NETW_REJECT_FULL = 2, NETW_REJECT_PROTO = 3, NETW_REJECT_PLAYING = 4,
       NETW_REJECT_REMOVED = 5, NETW_REJECT_SETTING = 6, NETW_REJECT_LOCKED = 7, NETW_REJECT_KEPT = 8 };
/* The room's settings at the end of T_ROSTER (include/gdl_net.h's
 * GdlNetRoom): a serial that changes with every change, the flags (1
 * listed, 2 locked), the most players, the difficulty, the multiplayer mode
 * and the name's two words (16 bits each) and number. T_READY's second
 * byte is the serial its joiner saw: a ready for older settings counts as
 * not ready. */
#define NETW_ROOM_BYTES (1 + 1 + 1 + 1 + 1 + 2 + 2 + 1)
/* A room name's words (netw_room_name): two lists of NETW_NAME_WORDS. */
#define NETW_NAME_WORDS 32
void netw_room_name(unsigned a, unsigned b, unsigned n, char *out, size_t cap);
/* T_BYE's reasons. LOBBY: the host ended the game and is back in its lobby
 * (the room kept), so the others can join again. REGROUP: the games came
 * apart and no live copy brought them back: the host goes back to its
 * lobby and every joiner joins it again by itself, no save written. */
enum { NETW_BYE_LEFT = 1, NETW_BYE_HOST_ENDED, NETW_BYE_DESYNC, NETW_BYE_DROPPED, NETW_BYE_CANCEL, NETW_BYE_LOBBY,
       NETW_BYE_REMOVED, NETW_BYE_HANDOVER, NETW_BYE_REGROUP };

/* What comes after the header, at most. */
/* ack, desync frame, lead, raise delay (low 4 bits; the high 4: the term,
 * host migration's takeovers so far, modulo 16), raise frame (from first,
 * signed), first, count */
#define NETW_MERGED_HEAD (4 + 4 + 1 + 1 + 2 + 4 + 1)
#define NETW_MERGED_FRAME(players) (1 + (players) * NETW_PAD_BYTES)
#define NETW_INPUT_HEAD (4 + 4 + 8 + 4 + 1)   /* ack, hash frame, hash, first, count */
#define NETW_BLOB_HEAD (4 + 2 + 2 + 2)        /* total, chunk, chunks, length */
#define NETW_HELLO_BUILD 127                  /* the build string's bytes at most */

typedef struct NetBuf {
    unsigned char b[NETW_MAX];
    size_t n;    /* written so far */
    int full;    /* a write didn't fit: the packet must not go out */
    size_t lim;  /* bytes allowed, at most NETW_MAX (netw_header sets NETW_MAX) */
    const unsigned char *r;
    size_t left; /* still to read */
    int bad;     /* a read ran past the end */
} NetBuf;

typedef struct NetHeader {
    unsigned proto, type, peer;
    uint64_t key;
} NetHeader;

void netw_p8(NetBuf *o, unsigned v);
void netw_p16(NetBuf *o, unsigned v);
void netw_p32(NetBuf *o, uint32_t v);
void netw_p64(NetBuf *o, uint64_t v);
void netw_pbytes(NetBuf *o, const void *p, size_t n);
unsigned netw_g8(NetBuf *i);
unsigned netw_g16(NetBuf *i);
uint32_t netw_g32(NetBuf *i);
uint64_t netw_g64(NetBuf *i);
void netw_ppad(NetBuf *o, const GdlNetPad *p);
void netw_gpad(NetBuf *i, GdlNetPad *p);

/* Starts a packet: the header. */
void netw_header(NetBuf *o, unsigned type, unsigned peer, uint64_t key);
/* Reads a received datagram's header into *h and leaves *i at what
 * follows. 1 for this protocol's packet; 0 for none of ours (too short,
 * not "GDLN"); -1 for another protocol's, with h->proto and h->type set
 * (the rest is that protocol's). */
int netw_parse(NetBuf *i, const void *data, size_t n, NetHeader *h);
/* The host's answer to a protocol 1 joiner, in protocol 1, so the console
 * with the old build says why it can't join: to its T_FIND a T_HERE (so it
 * says hello), to its T_HELLO a T_REJECT, which it shows as "the host has
 * another build". Its length; 0 for any other type. */
size_t netw_proto1_answer(unsigned char *out, size_t cap, unsigned type);

/* Bytes still free in a packet being written. */
size_t netw_room(const NetBuf *o);

#endif
