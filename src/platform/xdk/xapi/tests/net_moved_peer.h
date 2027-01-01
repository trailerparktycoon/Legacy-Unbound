/* Both consoles' network side for test_net_moved.c (net_moved_peer.c). */
#ifndef GDL_XAPI_NET_MOVED_PEER_H
#define GDL_XAPI_NET_MOVED_PEER_H

/* The game the new host has: frames 0 to MOVED_LAST. Player 3 first joined
 * at frame 50, saved its character at MOVED_SAVE and dropped after it. */
#define MOVED_LAST 300
#define MOVED_SAVE 100

/* Sets it in the C library's copy of the environment, which gdl_setting
 * reads (SDL_setenv's is another on Windows). */
void moved_setenv(const char *name, const char *value);

/* The console that took the host's place, and the server between the two
 * consoles: runs until it is stopped. mode: test_net_moved.c's. */
int moved_host(const char *mode);

/* That in a process of its own, this program's (exe) with "host-<mode>";
 * then this console asks for its game online: 1 it is in, 0 it was refused
 * (gdl_net_refused says how), -1 no answer in 10 s. */
void moved_start(const char *exe, const char *mode);
int moved_join(void);
void moved_stop(void);

/* Frame n of the game this console is in, as the game's loop: 0 once it
 * plays live (the host's log has ended). In it, whether `port` saves. */
int moved_frame(unsigned n);
int moved_saves(int port);

#endif
