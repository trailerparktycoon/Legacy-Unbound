/* Why an online game couldn't be joined or hosted, for the start screen to
 * say (net.c's gdl_net_refused; docs/online.md, "Results"): each answer the
 * server gives has its own words, and so have no answer and a room that
 * closes under the lobby. The server is a socket of this test's, played
 * from the lobby hook, which gdl_net_start calls every few milliseconds. */
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET sock_t;
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
typedef int sock_t;
#endif

#include "gdl_net.h"
#include "gdl_platform.h"

#include <SDL.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"

enum { HOST = 1, JOINER };
/* The server's packets (server/proto.go). */
enum { CREATE = 1, ROOM, JOIN, PEER, ERROR_ };
#define NOT_MEMBER 7 /* "the server no longer knows this console's room" */

static sock_t server;
static char server_at[32];
static int answer; /* the ERROR to a CREATE or JOIN; NOT_MEMBER: the room is given, then closed */

static void server_open(void)
{
    struct sockaddr_in a;
    socklen_t n = sizeof a;
#ifdef _WIN32
    WSADATA w;
    u_long on = 1;
    CHECK(WSAStartup(MAKEWORD(2, 2), &w) == 0);
#endif
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    server = socket(AF_INET, SOCK_DGRAM, 0);
    CHECK(bind(server, (struct sockaddr *)&a, sizeof a) == 0);
    CHECK(getsockname(server, (struct sockaddr *)&a, &n) == 0);
#ifdef _WIN32
    ioctlsocket(server, FIONBIO, &on);
#else
    fcntl(server, F_SETFL, O_NONBLOCK);
#endif
    snprintf(server_at, sizeof server_at, "127.0.0.1:%u", (unsigned)ntohs(a.sin_port));
}

static void server_say(const struct sockaddr_in *to, int type, const char *p, int n)
{
    char b[32] = {'G', 'D', 'L', 'S', 1};

    b[5] = (char)type;
    memcpy(b + 6, p, (size_t)n);
    sendto(server, b, 6 + n, 0, (const struct sockaddr *)to, sizeof *to);
}

static int server_plays(const GdlNetLobby *l)
{
    char b[1500];
    struct sockaddr_in from;
    socklen_t fn = sizeof from;

    (void)l;
    for (; recvfrom(server, b, sizeof b, 0, (struct sockaddr *)&from, &fn) >= 6; fn = sizeof from) {
        char e = (char)answer;
        if (memcmp(b, "GDLS", 4) != 0 || (b[5] != CREATE && b[5] != JOIN))
            continue;
        if (answer == NOT_MEMBER) {
            if (b[5] == CREATE) /* code, key, handle */
                server_say(&from, ROOM, "K7QX2M\1\2\3\4\5\6\7\10\1\0", 16);
            else /* handle, place, key */
                server_say(&from, PEER, "\1\0\1\1\2\3\4\5\6\7\10", 11);
        }
        server_say(&from, ERROR_, &e, 1);
    }
    return GDL_NET_KEEP;
}

static void put(const char *name, const char *value)
{
#ifdef _WIN32
    _putenv_s(name, value); /* getenv's copy, which SDL_setenv leaves as it was */
#else
    setenv(name, value, 1);
#endif
}

static GdlNetRoom made; /* the room settings the last lobby had */
static int room_seen(const GdlNetLobby *l)
{
    made = l->room;
    return server_plays(l);
}

/* A try to host or join: the title that says how it went, or "" for none. */
static const char *try_it(int mode, const char *at, int error)
{
    const char *line = NULL, *title;

    answer = error;
    put("GDL_NET_SERVER", at);
    gdl_net_set_online(mode == HOST ? "" : "K7QX2M");
    gdl_net_configure(mode);
    CHECK_EQ(gdl_net_start(), 0);
    CHECK(!gdl_net_active());
    title = gdl_net_refused(&line);
    CHECK((title != NULL) == (line != NULL && *line));
    return title ? title : "";
}

int main(void)
{
    static const struct {
        int mode, error;
        const char *title;
    } cases[] = {
        {JOINER, 1, "The game is full"},
        {JOINER, 2, "That room isn't open"},
        {JOINER, 3, "The host is on a different version"},
        {JOINER, 4, "Too many tries"},
        {JOINER, 8, "The online server is busy"},
        {JOINER, 9, "Too many players on this network"},
        {JOINER, 10, "You were removed by the host"},
        {JOINER, 12, "The host closed this game"},
        {JOINER, NOT_MEMBER, "The room has closed"},
        {HOST, 4, "Too many tries"},
        {HOST, 6, "Too many rooms on this network"},
        {HOST, 8, "The online server is busy"},
        {HOST, NOT_MEMBER, "Your room has closed"},
    };

    server_open();
    /* A host back from a game has the room it had: listed, closed, for two.
     * Once that room is closed, the next one it makes in the same run is a
     * new one: private, open, for four. */
    put("GDL_NET_ROOM_SET", "1,1,2,2,0,7,8,9,1");
    gdl_net_lobby_hook = room_seen;
    try_it(HOST, server_at, NOT_MEMBER);
    CHECK(made.listed && made.locked && made.max_players == 2 && made.best_host);
    try_it(HOST, server_at, NOT_MEMBER);
    CHECK(!made.listed && !made.locked && made.max_players == 4 && !made.best_host);
    put("GDL_NET_ROOM_SET", "");
    gdl_net_lobby_hook = server_plays;
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        const char *got = try_it(cases[i].mode, server_at, cases[i].error);
        if (strcmp(got, cases[i].title) != 0)
            fprintf(stderr, "error %d: \"%s\", not \"%s\"\n", cases[i].error, got, cases[i].title);
        CHECK(strcmp(got, cases[i].title) == 0);
        /* Only a code with no room asks for the code again. */
        CHECK_EQ(gdl_net_no_room(), cases[i].error == 2);
    }
    /* A server that can't be found (port 0: nothing is looked up or sent). */
    CHECK(strcmp(try_it(JOINER, "nowhere:0", 0), "The online server doesn't answer") == 0);
    CHECK(strcmp(try_it(HOST, "nowhere:0", 0), "The online server doesn't answer") == 0);
    CHECK_EQ(gdl_net_no_room(), 0);
    return check_result("net_refused");
}
