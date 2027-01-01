/* Who a frame waits for, and who left or came (docs/netplay.md, "Who
 * everyone is waiting for"): the words, and what a joiner can tell from
 * what it hears. Plain C with no sockets, so tests/test_net.c checks it on
 * its own; net.c asks.
 *
 * The host merges everyone's pads, so it knows whose are missing. A joiner
 * is never told (no packet says it) and works it out: every joiner's pads
 * also come straight here (the mesh), and a host that is heard, has this
 * console's pads and still finishes no frame is waiting for a player too. */
#ifndef GDL_NET_WHO_H
#define GDL_NET_WHO_H

#include <stddef.h>
#include <stdint.h>

/* A player's packets are "straight here until the wait" when the last came
 * at most this long before the last finished frame: a direct path that was
 * dead already says nothing about who is late. */
#define NETWHO_DIRECT_US 1000000u
/* No frame finished for this long before a player was out: the host held
 * the game for them (it drops a silent player after 4 s at least). */
#define NETWHO_LOST_US 2000000u

/* Who a joiner's frame waits for, after "Waiting for ": "the host",
 * "player 3", "players 3, 4" or "another player".
 *   host_ok  the host waits for a player too (above)
 *   in       the other joiners in the game, a bit a port
 *   late     those of them whose pads came straight here until the wait,
 *            and this frame's haven't
 * With none known late it is "another player": one with no direct path, one
 * the host alone stopped hearing, or one just coming in. */
void netwho_waiting(char *out, size_t n, int host_ok, unsigned in, unsigned late);

/* Whether a player who is out lost the connection (1) or left (0), as a
 * joiner tells it: stuck_us since the last finished frame, quiet_us since
 * the player's own packets last came straight here (UINT64_MAX when they
 * don't). */
int netwho_lost(uint64_t stuck_us, uint64_t quiet_us);

#endif
