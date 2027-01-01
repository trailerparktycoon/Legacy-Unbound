/* The other console for test_net_start.c (net_start_peer.c). */
#ifndef GDL_XAPI_NET_START_PEER_H
#define GDL_XAPI_NET_START_PEER_H

/* Sets it in the C library's copy of the environment, which gdl_setting
 * reads (SDL_setenv's is another on Windows). */
void peer_setenv(const char *name, const char *value);

/* PEER_LOST: the start fails with the session's saves already loaded: the
 * joiner goes silent as they are sent, or the host's saves lack this
 * console's characters. PEER_FINE: the session starts. */
enum { PEER_LOST, PEER_FINE };

/* gdl_net_start as the host with one joiner, or as a joiner (player 2).
 * recs: the other console's n characters (gdl_charrec.h). 1 when the
 * session started. */
int peer_run_host(int how, const unsigned char *recs, int n);
int peer_run_join(int how, const unsigned char *recs, int n);

#endif
