/* Invite links (docs/online.md, "Invite links"): a host on the build's own
 * server copies GDL_INVITE_WEB plus the room's code; that page opens
 * GDL_INVITE_SCHEME "://join/" plus the code, which the launcher is
 * registered to open (launcher/lc_links.c), and the launcher starts the
 * game straight into that room. Header-only, for the launcher and the game.
 *
 * Everything that comes in through a link is checked here: a room code is
 * exactly six of the server's letters (server/proto.go's CodeAlphabet), and
 * nothing else from a link is ever used. */
#ifndef GDL_INVITE_H
#define GDL_INVITE_H

#include <string.h>

#include "gdl_server.h"

#define GDL_INVITE_SCHEME "legacy-unbound"
/* The page an invite link opens (server/report/join.go), on the default
 * server's name: a build with its own server changes both. */
#define GDL_INVITE_WEB "https://legacy-unbound.duckdns.org/join/"
#define GDL_INVITE_LETTERS "ABCDEFGHJKMNPQRSTUVWXYZ23456789"

/* Six code letters at s (either case; lower case is raised), into code[7].
 * 1 when they are, 0 otherwise. */
static inline int gdl_invite_code6(const char *s, char *code)
{
    for (int i = 0; i < 6; i++) {
        char c = s[i];
        if (c >= 'a' && c <= 'z')
            c = (char)(c - 'a' + 'A');
        if (!c || !strchr(GDL_INVITE_LETTERS, c))
            return 0;
        code[i] = c;
    }
    code[6] = 0;
    return 1;
}

static inline int gdl_invite_prefix(const char *s, const char *p)
{
    for (; *p; s++, p++) {
        char c = *s >= 'A' && *s <= 'Z' ? (char)(*s - 'A' + 'a') : *s;
        if (c != *p)
            return 0;
    }
    return 1;
}

/* An invite URL, as the system hands it to the launcher: exactly
 * "legacy-unbound://join/CODE", with at most one "/" after (browsers add
 * one), the scheme and "join" in either case. The room's code into
 * code[7]; 1 when url is one, else 0 (and code is "", nothing used). */
static inline int gdl_invite_parse(const char *url, char *code)
{
    static const char head[] = GDL_INVITE_SCHEME "://join/";
    code[0] = 0;
    if (!url || !gdl_invite_prefix(url, head))
        return 0;
    url += sizeof head - 1;
    if (!gdl_invite_code6(url, code) || (url[6] && strcmp(url + 6, "/") != 0)) {
        code[0] = 0;
        return 0;
    }
    return 1;
}

/* What a player pasted into Join online: a code, an invite URL or the web
 * link (GDL_INVITE_WEB's, http or https), with spaces around it. 1 with
 * the code in code[7]. */
static inline int gdl_invite_from_text(const char *text, char *code)
{
    static const char web[] = GDL_INVITE_WEB;
    char t[96];
    size_t n;
    const char *s;

    code[0] = 0;
    if (!text)
        return 0;
    while (*text == ' ' || *text == '\t' || *text == '\r' || *text == '\n')
        text++;
    n = strlen(text);
    if (n >= sizeof t)
        return 0;
    memcpy(t, text, n + 1);
    while (n > 0 && (t[n - 1] == ' ' || t[n - 1] == '\t' || t[n - 1] == '\r' || t[n - 1] == '\n'))
        t[--n] = 0;
    if (n == 6)
        return gdl_invite_code6(t, code);
    if (gdl_invite_parse(t, code))
        return 1;
    s = t;
    if (gdl_invite_prefix(s, "http://"))
        s += 7;
    else if (gdl_invite_prefix(s, "https://"))
        s += 8;
    else
        return 0;
    if (!gdl_invite_prefix(s, web + 8)) /* after "https://" */
        return 0;
    s += sizeof web - 1 - 8;
    if (!gdl_invite_code6(s, code) || (s[6] && strcmp(s + 6, "/") != 0)) {
        code[0] = 0;
        return 0;
    }
    return 1;
}

/* The web link for a room's code, into out. */
static inline void gdl_invite_link(const char *code, char *out, size_t n)
{
    size_t w = sizeof(GDL_INVITE_WEB) - 1;
    if (n < w + 7) {
        if (n)
            out[0] = 0;
        return;
    }
    memcpy(out, GDL_INVITE_WEB, w);
    memcpy(out + w, code, 6);
    out[w + 6] = 0;
}

#endif
