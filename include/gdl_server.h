/* The online servers a build uses when [net] server in gdl.ini doesn't name
 * another (docs/online.md, "Servers"): the project's public gdl-relay, by
 * its DNS names (host:port; looked up when online play starts). To build
 * with your own server as the default, change these lines. Players can
 * still set [net] server (or GDL_NET_SERVER), one server or several by
 * commas; off or empty there turns online play off. */
#ifndef GDL_SERVER_H
#define GDL_SERVER_H

/* The first and main one: [net] server is written out with this, and that
 * value means "the build's list" below, so a later build's backups reach
 * players whose gdl.ini has it. */
#define GDL_DEFAULT_SERVER "legacy-unbound.duckdns.org:47475"

/* The build's servers in the order tried, by commas: a server that doesn't
 * answer within 3 seconds gives way to the next, and the one that last gave
 * a room is tried first next time. The second is the same server by a
 * backup name at another DNS provider (Dynu), for when DuckDNS is down;
 * server/deploy/dns_update.py points both at the VM. */
#define GDL_DEFAULT_SERVERS GDL_DEFAULT_SERVER ",legacy-unbound.webredirect.org:47475"

#endif
