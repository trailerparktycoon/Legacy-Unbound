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

static GdlSyncHash hashes(unsigned long hash, unsigned long hash_098)
{
    GdlSyncHash h;
    h.hash = hash;
    h.hash_098 = hash_098;
    return h;
}

/* Saves 0.9.8 would have left alone: both hashes the same. */
static int decide(const GdlSyncState *last, long long rev, unsigned long server, unsigned long here)
{
    return gdl_sync_decide(last, rev, hashes(server, server), hashes(here, here));
}

/* ... and one where the new file can't be put in place at all. */
static int no_rename_of_tmp(const char *from, const char *to)
{
    size_t n = strlen(from);
    return n > 4 && !strcmp(from + n - 4, ".tmp") ? -1 : rename(from, to);
}

/* Every state a device can be in against every answer, over small numbers:
 * what gdl_sync_decide does without asking never replaces saves it hasn't
 * been told are the older ones, and never any by none. */
static void walk_decide(void)
{
    static const unsigned long hash[] = {0, 1, 2, 3}; /* 0: no saves */
    int n = 0, did[6] = {0};

    for (long long lr = 0; lr <= 4; lr++)
        for (int lh = 0; lh < 4; lh++)
            for (long long sr = -1; sr <= 5; sr++)
                for (int sh = 0; sh < 4; sh++)
                    for (int hh = 0; hh < 4; hh++) {
                        GdlSyncState last = {0, 0, 0};
                        int act;
                        last.rev = lr;
                        last.hash = hash[lh];
                        if (sr == 0 || (sr < 0 && sh) || (lr == 0 && lh))
                            continue; /* the service never answers revision 0; none has no saves; 0 is "never synced" */
                        act = decide(&last, sr, hash[sh], hash[hh]);
                        CHECK(act >= 0 && act < 6);
                        n++;
                        did[act]++;
                        /* The key only counts as gone when it was there. */
                        CHECK((act == GDL_SYNC_DO_GONE) == (sr < 0 && lr > 0));
                        if (sr < 0)
                            continue;
                        /* Nothing to move: the same saves both sides, noted. */
                        CHECK((act == GDL_SYNC_DO_NOTHING || act == GDL_SYNC_DO_ADOPT) == (sh == hh));
                        if (act == GDL_SYNC_DO_NOTHING)
                            CHECK(sr == lr && sh == lh);
                        /* The server's saves replaced: only the ones this
                         * device last had, and never by none. */
                        if (act == GDL_SYNC_DO_PUSH && sh != 0)
                            CHECK(sr == lr && sh == lh && hh != 0);
                        /* These saves replaced: only when they are the ones
                         * last synced, by newer ones, and never by none. */
                        if (act == GDL_SYNC_DO_TAKE && hh != 0)
                            CHECK(sr > lr && hh == lh && sh != 0);
                        /* No question where there is nothing to choose. */
                        if (act == GDL_SYNC_DO_ASK)
                            CHECK(sh != hh && (sh != 0 || lh != 0) && (hh != 0 || lh != 0));
                    }
    CHECK(n > 1000);
    for (int i = 0; i < 6; i++)
        CHECK(did[i] > 0);
}

static void put_text(const char *path, const char *text, size_t n)
{
    FILE *f = fopen(path, "wb");

    CHECK(f != NULL);
    if (f) {
        CHECK(fwrite(text, 1, n, f) == n);
        CHECK(fclose(f) == 0);
    }
}

/* sync-state.txt cut anywhere, damaged, another version's, and the game
 * closed in the middle of writing it. */
static void walk_state(const char *dir)
{
    static const char *const bad[] = {
        "revision 7\n", "saves 1\n", "revision 7\nsaves \n", "revision x\nsaves 1\n", "revision -7\nsaves 1\n",
        "revision 7 8\nsaves 1\n", "revision 99999999999999999999\nsaves 1\n", "revision 7\nsaves 1ffffffff\n",
        "revision 7\nsaves 1\nkey q\n", "revision 7\nsaves 1\nrevision\nrevision 0\n", "revision 0\nsaves 1\n",
        "\xEF\xBB\xBFrevision 7\nsaves 1\n", "<html>\n", "revision  7\nsaves 1\n",
    };
    static const char older[] = "# Cross-save\r\nrevision 7\r\nsaves 0000000a\r\n";
    static char zeros[3000];
    char p[1100], old[1110], whole[512];
    GdlSyncState st = {123456, 0x89abcdeful, 0}, got;
    size_t n;
    FILE *f;

    snprintf(p, sizeof p, "%s/sync-state.txt", dir);
    snprintf(old, sizeof old, "%s.old", p);
    st.key = gdl_sync_key_tag("8D2KXQ7MNP4RT0VW3YZ6");
    CHECK(st.key != 0 && st.key != gdl_sync_key_tag("8D2KXQ7MNP4RT0VW3YZ7") && gdl_sync_key_tag("") == 0);
    CHECK(gdl_sync_state_save(dir, &st) == 0);
    f = fopen(p, "rb");
    n = f ? fread(whole, 1, sizeof whole, f) : 0;
    if (f)
        fclose(f);
    CHECK(n > 40 && n < sizeof whole);
    whole[n] = 0;
    CHECK(!strstr(whole, "8D2KX")); /* never the key itself */
    for (size_t cut = 0; cut <= n; cut++) {
        put_text(p, whole, cut);
        gdl_sync_state_load(dir, &got);
        /* All of it, all but which key (as an older version's), or nothing. */
        CHECK((got.rev == 0 && got.hash == 0 && got.key == 0) ||
              (got.rev == st.rev && got.hash == st.hash && (got.key == st.key || got.key == 0)));
        CHECK(cut < n || got.key == st.key);
    }
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        put_text(p, bad[i], strlen(bad[i]));
        gdl_sync_state_load(dir, &got);
        CHECK(got.rev == 0 && got.hash == 0 && got.key == 0);
    }
    put_text(p, zeros, sizeof zeros);
    gdl_sync_state_load(dir, &got);
    CHECK(got.rev == 0 && got.hash == 0);
    /* An older version's, and an editor's line ends. */
    put_text(p, older, sizeof older - 1);
    gdl_sync_state_load(dir, &got);
    CHECK(got.rev == 7 && got.hash == 10 && got.key == 0);
    /* Closed between the Switch's two renames: the last one is back. */
    CHECK(gdl_sync_state_save(dir, &st) == 0);
    remove(old);
    CHECK(rename(p, old) == 0);
    gdl_sync_state_load(dir, &got);
    CHECK(got.rev == st.rev && got.hash == st.hash);
    /* The second rename refused: the file before is back, whole. */
    st.rev++;
    CHECK(gdl_sync_state_save_with(dir, &st, no_rename_of_tmp) != 0);
    gdl_sync_state_load(dir, &got);
    CHECK(got.rev == st.rev - 1);
    f = fopen(old, "rb");
    CHECK(f == NULL);
    if (f)
        fclose(f);
}

int main(int argc, char **argv)
{
    char out[64], k1[GDL_SYNC_KEY + 1], k2[GDL_SYNC_KEY + 1];
    const char *dir = argc > 1 ? argv[1] : ".";
    GdlSyncState st = {7, 0x1234abcdul, 0}, got;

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

    /* The decision. last: revision 7, saves 100. */
    st.rev = 7;
    st.hash = 100;
    CHECK(decide(&st, 7, 100, 100) == GDL_SYNC_DO_NOTHING);
    CHECK(decide(&st, 7, 100, 101) == GDL_SYNC_DO_PUSH);  /* played here */
    CHECK(decide(&st, 8, 102, 100) == GDL_SYNC_DO_TAKE);  /* played there */
    CHECK(decide(&st, 8, 102, 101) == GDL_SYNC_DO_ASK);   /* both */
    CHECK(decide(&st, 8, 101, 101) == GDL_SYNC_DO_ADOPT); /* both, the same way */
    CHECK(decide(&st, -1, 0, 100) == GDL_SYNC_DO_GONE);   /* turned off elsewhere */
    /* An update from 0.9.8, which cut the saves 200 to 100 on their way out
     * and in, and noted 100. This device's own, still whole: they go up;
     * when the other device has played on since, its saves come down. */
    CHECK(gdl_sync_decide(&st, 7, hashes(100, 100), hashes(200, 100)) == GDL_SYNC_DO_PUSH);
    CHECK(gdl_sync_decide(&st, 8, hashes(102, 102), hashes(200, 100)) == GDL_SYNC_DO_TAKE);
    CHECK(gdl_sync_decide(&st, 7, hashes(200, 100), hashes(200, 100)) == GDL_SYNC_DO_ADOPT);
    /* This device's a cut copy of the server's: the whole ones come down,
     * unless it has played on since. */
    CHECK(gdl_sync_decide(&st, 7, hashes(200, 100), hashes(100, 100)) == GDL_SYNC_DO_TAKE);
    CHECK(gdl_sync_decide(&st, 7, hashes(200, 100), hashes(101, 101)) == GDL_SYNC_DO_PUSH);
    CHECK(gdl_sync_decide(&st, 8, hashes(200, 100), hashes(101, 101)) == GDL_SYNC_DO_ASK);
    st.rev = 0;
    st.hash = 0;
    CHECK(decide(&st, -1, 0, 100) == GDL_SYNC_DO_PUSH); /* a new key */
    CHECK(decide(&st, 3, 102, 0) == GDL_SYNC_DO_TAKE);  /* joining with no saves */
    CHECK(decide(&st, 3, 102, 100) == GDL_SYNC_DO_ASK); /* joining with other saves */
    CHECK(decide(&st, 3, 100, 100) == GDL_SYNC_DO_ADOPT);
    walk_decide();
    walk_state(dir);

    if (failures) {
        printf("sync: %d check(s) failed\n", failures);
        return 1;
    }
    printf("sync: ok\n");
    return 0;
}
