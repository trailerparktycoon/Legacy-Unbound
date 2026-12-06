/* Invite links (include/gdl_invite.h): only a link of exactly the right
 * shape gives a room code, and a pasted code or link reads as one. */
#include "gdl_invite.h"

#include <stdio.h>
#include <string.h>

static int bad;

static void url(const char *in, const char *want)
{
    char code[7];
    int ok = gdl_invite_parse(in, code);
    if (ok != (want != NULL) || (want && strcmp(code, want) != 0) || (!want && code[0])) {
        printf("FAIL gdl_invite_parse(\"%s\") = %d \"%s\"\n", in ? in : "(null)", ok, code);
        bad = 1;
    }
}

static void text(const char *in, const char *want)
{
    char code[7];
    int ok = gdl_invite_from_text(in, code);
    if (ok != (want != NULL) || (want && strcmp(code, want) != 0)) {
        printf("FAIL gdl_invite_from_text(\"%s\") = %d \"%s\"\n", in ? in : "(null)", ok, code);
        bad = 1;
    }
}

int main(void)
{
    char link[96];

    url("legacy-unbound://join/K7QX2M", "K7QX2M");
    url("legacy-unbound://join/k7qx2m/", "K7QX2M");
    url("LEGACY-UNBOUND://JOIN/K7QX2M", "K7QX2M");
    url("legacy-unbound://join/K7QX2M//", NULL);
    url("legacy-unbound://join/K7QX2", NULL);
    url("legacy-unbound://join/K7QX2MM", NULL);
    url("legacy-unbound://join/K7QX2O", NULL); /* O isn't a code letter */
    url("legacy-unbound://join/K7QX2M?x=1", NULL);
    url("legacy-unbound://join/K7QX2M --GDL_NET_SERVER=evil", NULL);
    url("legacy-unbound://host/K7QX2M", NULL);
    url("legacy-unbound:join/K7QX2M", NULL);
    url("https://legacy-unbound.duckdns.org/join/K7QX2M", NULL);
    url("", NULL);
    url(NULL, NULL);

    text("K7QX2M", "K7QX2M");
    text("  k7qx2m\n", "K7QX2M");
    text("legacy-unbound://join/K7QX2M", "K7QX2M");
    text("https://legacy-unbound.duckdns.org/join/K7QX2M", "K7QX2M");
    text("http://Legacy-Unbound.DuckDNS.org/join/k7qx2m/", "K7QX2M");
    text("https://example.com/join/K7QX2M", NULL);
    text("https://legacy-unbound.duckdns.org/join/K7QX2M/extra", NULL);
    text("K7QX2", NULL);
    text("hello there", NULL);
    text("", NULL);
    text(NULL, NULL);

    gdl_invite_link("K7QX2M", link, sizeof link);
    if (strcmp(link, GDL_INVITE_WEB "K7QX2M") != 0) {
        printf("FAIL gdl_invite_link: %s\n", link);
        bad = 1;
    }
    gdl_invite_link("K7QX2M", link, 10);
    if (link[0]) {
        printf("FAIL gdl_invite_link into a short buffer: %s\n", link);
        bad = 1;
    }
    printf(bad ? "test_invite: FAIL\n" : "test_invite: PASS\n");
    return bad;
}
