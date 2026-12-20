/* Cross-save's codes, state and decision (gdl_sync.h); no network. The
 * requests are tested against a local service by tools/scripts/sync_e2e.py. */
#include "gdl_replace.h"
#include "gdl_sync.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(c)                                                                                                     \
    do {                                                                                                             \
        if (!(c)) {                                                                                                  \
            printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c);                                            \
            failures++;                                                                                              \
        }                                                                                                            \
    } while (0)

/* A rename that won't replace a file that exists, as the Switch's SD card
 * (newlib over FAT, EEXIST). */
static int no_replace(const char *from, const char *to)
{
    FILE *f = fopen(to, "rb");
    if (f) {
        fclose(f);
        return -1;
    }
    return rename(from, to);
}

int main(int argc, char **argv)
{
    char out[64], k1[GDL_SYNC_KEY + 1], k2[GDL_SYNC_KEY + 1];
    const char *dir = argc > 1 ? argv[1] : ".";
    GdlSyncState st = {7, 0x1234abcdul}, got;

    /* Typed codes read as the service reads them. */
    CHECK(gdl_sync_norm("k7qm-3xra", 8, out) && !strcmp(out, "K7QM3XRA"));
    CHECK(gdl_sync_norm(" K7QM 3XRO ", 8, out) && !strcmp(out, "K7QM3XR0"));
    CHECK(gdl_sync_norm("LLII0000", 8, out) && !strcmp(out, "11110000"));
    CHECK(!gdl_sync_norm("K7QM3XR", 8, out));
    CHECK(!gdl_sync_norm("K7QM3XRAA", 8, out));
    CHECK(!gdl_sync_norm("K7QM3XRU", 8, out)); /* no U */
    CHECK(!gdl_sync_norm("K7QM3XR!", 8, out));
    CHECK(!gdl_sync_norm(NULL, 8, out));
    gdl_sync_shown("K7QM3XRA", out, sizeof out);
    CHECK(!strcmp(out, "K7QM-3XRA"));
    gdl_sync_shown("8D2KXQ7MNP4RT0VW3YZ6", out, sizeof out);
    CHECK(!strcmp(out, "8D2KX-Q7MNP-4RT0V-W3YZ6"));
    CHECK(gdl_sync_norm(out, GDL_SYNC_KEY, k1) && !strcmp(k1, "8D2KXQ7MNP4RT0VW3YZ6"));

    /* New keys: 20 of the alphabet, not the same twice. */
    CHECK(gdl_sync_new_key(k1) == 0 && gdl_sync_new_key(k2) == 0);
    CHECK(strlen(k1) == GDL_SYNC_KEY && gdl_sync_norm(k1, GDL_SYNC_KEY, out) && !strcmp(out, k1));
    CHECK(strcmp(k1, k2) != 0);

    /* The state file. */
    CHECK(gdl_sync_state_save(dir, &st) == 0);
    gdl_sync_state_load(dir, &got);
    CHECK(got.rev == 7 && got.hash == 0x1234abcdul);
    /* ... again over the last one, as every sync after a device's first
     * does: with a rename that won't replace it too (the Switch). This
     * was the 0.9.8 device check's "A's exit: Another device changed these
     * saves": the state stayed at its first revision, so pushes were
     * refused as stale. */
    st.rev = 8;
    CHECK(gdl_sync_state_save(dir, &st) == 0);
    gdl_sync_state_load(dir, &got);
    CHECK(got.rev == 8);
    for (long long r = 9; r < 12; r++) {
        st.rev = r;
        CHECK(gdl_sync_state_save_with(dir, &st, no_replace) == 0);
        gdl_sync_state_load(dir, &got);
        CHECK(got.rev == r && got.hash == 0x1234abcdul);
    }
    {
        char p[1100], t[1110];
        FILE *f;
        snprintf(p, sizeof p, "%s/replace-test.txt", dir);
        snprintf(t, sizeof t, "%s.tmp", p);
        for (int i = 0; i < 2; i++) {
            f = fopen(t, "w");
            CHECK(f != NULL);
            if (f) {
                fprintf(f, "%d", i);
                fclose(f);
            }
            CHECK(gdl_replace_with(t, p, no_replace) == 0);
            f = fopen(p, "r");
            CHECK(f && fgetc(f) == '0' + i);
            if (f)
                fclose(f);
        }
        CHECK(gdl_replace_with(t, p, no_replace) == -1); /* no tmp: p stays */
        f = fopen(p, "r");
        CHECK(f != NULL);
        if (f)
            fclose(f);
        remove(p);
    }
    st.rev = 7;
    gdl_sync_state_load("no-such-folder-here", &got);
    CHECK(got.rev == 0 && got.hash == 0);

    /* The decision. last: revision 7, saves H. */
    st.rev = 7;
    st.hash = 100;
    CHECK(gdl_sync_decide(&st, 7, 100, 100) == GDL_SYNC_DO_NOTHING);
    CHECK(gdl_sync_decide(&st, 7, 100, 101) == GDL_SYNC_DO_PUSH);  /* played here */
    CHECK(gdl_sync_decide(&st, 8, 102, 100) == GDL_SYNC_DO_TAKE);  /* played there */
    CHECK(gdl_sync_decide(&st, 8, 102, 101) == GDL_SYNC_DO_ASK);   /* both */
    CHECK(gdl_sync_decide(&st, 8, 101, 101) == GDL_SYNC_DO_ADOPT); /* both, the same way */
    CHECK(gdl_sync_decide(&st, -1, 0, 100) == GDL_SYNC_DO_GONE);   /* turned off elsewhere */
    st.rev = 0;
    st.hash = 0;
    CHECK(gdl_sync_decide(&st, -1, 0, 100) == GDL_SYNC_DO_PUSH); /* a new key */
    CHECK(gdl_sync_decide(&st, 3, 102, 0) == GDL_SYNC_DO_TAKE);  /* joining with no saves */
    CHECK(gdl_sync_decide(&st, 3, 102, 100) == GDL_SYNC_DO_ASK); /* joining with other saves */
    CHECK(gdl_sync_decide(&st, 3, 100, 100) == GDL_SYNC_DO_ADOPT);

    if (failures) {
        printf("sync: %d check(s) failed\n", failures);
        return 1;
    }
    printf("sync: ok\n");
    return 0;
}
