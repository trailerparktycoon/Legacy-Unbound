/* A sync key's steps (saves_sync.h). */
#include "saves_sync.h"
#include "gdl_platform.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

const char *saves_sync_key(void)
{
    static char key[GDL_SYNC_KEY + 1];
    const char *k = gdl_setting("GDL_SYNC_KEY");

    if (!k || !*k)
        return "";
    /* Written by hand it may have its dashes; one that isn't a key reads
     * as "?", which every step refuses. */
    if (!gdl_sync_norm(k, GDL_SYNC_KEY, key))
        snprintf(key, sizeof key, "?");
    return key;
}

/* The key in gdl.ini. One that can't be written there is off for this run
 * too: gdl_setting keeps what it was given either way. */
static int save_key(const char *key)
{
    if (gdl_setting_save("GDL_SYNC_KEY", key) == 0)
        return 0;
    gdl_setting_save("GDL_SYNC_KEY", "");
    return -1;
}

int saves_sync_set_key(const char *user, const char *key)
{
    static const GdlSyncState none = {0, 0, 0};
    GdlSyncState was;

    /* The state belongs to the key in gdl.ini. When that key can't be taken
     * out or replaced its state stays too, so the next start knows it for
     * one the server had (GONE), not a new one to send this device's saves
     * under. A new key: the old one's state goes first, so it never speaks
     * for the new one's saves. */
    if ((!key || !key[0]) && save_key("") != 0)
        return -1;
    gdl_sync_state_load(user, &was);
    if (gdl_sync_state_save(user, &none) != 0 && key && key[0])
        return -1;
    if (!key || !key[0] || save_key(key) == 0)
        return 0;
    gdl_sync_state_save(user, &was);
    return -1;
}

void saves_sync_free(SavesSync *r)
{
    free(r->here);
    free(r->theirs);
    r->here = r->theirs = NULL;
}

static int fail(SavesSync *r, int result)
{
    r->result = result;
    return result;
}

static int from_request(SavesSync *r, int rc)
{
    return fail(r, rc == GDL_SYNC_OFF ? SAVES_SYNC_OFF : SAVES_SYNC_FAILED);
}

/* This device's saves, packed. */
static int pack_here(SavesSync *r, unsigned char **buf, size_t *n)
{
    *buf = (unsigned char *)malloc(GDL_LUS_MAX);
    if (!*buf) {
        snprintf(r->err, sizeof r->err, "Out of memory.");
        return -1;
    }
    *n = gdl_lus_pack(r->here, *buf);
    return 0;
}

static int save_state(const SavesSync *r, long long rev, unsigned long hash)
{
    GdlSyncState st;

    st.rev = rev;
    st.hash = hash;
    st.key = gdl_sync_key_tag(r->key);
    if (gdl_sync_state_save(r->user, &st) == 0)
        return 0;
    fprintf(stderr, "gdl: sync: couldn't write sync-state.txt in %s\n", r->user);
    return -1;
}

/* This device and the server's revision rev hold the saves with this hash.
 * Not what the disk holds by now: the game may have saved since. When it
 * can't be written the next sync finds the same saves on both sides, or
 * asks. */
static void note(SavesSync *r, long long rev, unsigned long hash)
{
    r->rev = rev;
    save_state(r, rev, hash);
}

static int bad_saves(SavesSync *r, int why)
{
    if (why == GDL_LUS_E_VERSION)
        snprintf(r->err, sizeof r->err,
                 "The saves on the server come from a newer version of the game. Update this one, then sync again.");
    else
        snprintf(r->err, sizeof r->err,
                 "The saves that came from the server are damaged (%s), so nothing was changed. Try again later.",
                 gdl_lus_error(why));
    return fail(r, SAVES_SYNC_FAILED);
}

static int ask_player(SavesSync *r, int why)
{
    r->why = why;
    return fail(r, r->push_only ? SAVES_SYNC_LATER : SAVES_SYNC_ASK);
}

/* The key has no saves on the server any more. */
static int gone(SavesSync *r)
{
    if (saves_sync_set_key(r->user, "") != 0)
        fprintf(stderr, "gdl: sync: couldn't clear the sync key in gdl.ini\n");
    return fail(r, SAVES_SYNC_GONE);
}

/* 1 when path holds the save read into body, not an older copy of it. */
static int same_save(const char *path, const unsigned char *body)
{
    static const size_t signature = 20; /* a SHA-1, before the body */
    unsigned char b[20 + GDL_CHAR_SIZE + 1];
    FILE *f = fopen(path, "rb");
    size_t n;

    if (!f)
        return 0;
    n = fread(b, 1, sizeof b, f);
    fclose(f);
    if (n != signature + GDL_CHAR_SIZE)
        return 0;
    gdl_char_clamp(b + signature); /* as gdl_lus_read does */
    return memcmp(b + signature, body, GDL_CHAR_SIZE) == 0;
}

/* Those of the slots (bits) the server has a character in. */
static unsigned there(const SavesSync *r, unsigned slots)
{
    for (int s = 0; s < GDL_CHAR_SLOTS; s++)
        if (!r->theirs->present[s])
            slots &= ~(1u << s);
    return slots;
}

/* The slots (bits) whose newest save here can't be read: the folder is
 * there, or the disk can't say, but nothing in it reads as a save, or only
 * the copy of the one before (Game.xsv.bak). A deleted character has no
 * folder. Call it right after r->here is read. */
static unsigned unreadable(const SavesSync *r)
{
    static const char *const dirs[] = {"U", "u"}, *const files[] = {"Game.xsv", "game.xsv", "GAME.XSV"};
    char dir[GDL_LUS_PATH + 32], p[GDL_LUS_PATH + 48];
    unsigned bits = 0;
    struct stat st;

    for (int s = 0; s < GDL_CHAR_SLOTS; s++) {
        int found = 0, newest = 0;
        for (int i = 0; i < 2 && !newest; i++) {
            snprintf(dir, sizeof dir, "%s/%s/0000000000%02X", r->user, dirs[i], '0' + s);
            if (stat(dir, &st) != 0) {
                found |= errno != ENOENT && errno != ENOTDIR;
                continue;
            }
            found = 1;
            for (int k = 0; k < 3 && !newest && r->here->present[s]; k++) {
                snprintf(p, sizeof p, "%s/%s", dir, files[k]);
                newest = same_save(p, r->here->body[s]);
            }
        }
        if (found && !newest)
            bits |= 1u << s;
    }
    return bits;
}

/* A character's experience in every class: it never goes down in the game. */
static long long experience(const unsigned char *body)
{
    long long n = 0;

    for (int c = 0; c < 16; c++) {
        const unsigned char *e = body + 0x10 + c * 0x18; /* P_SAVE atts[c].exp */
        n += (long long)(e[0] | (unsigned long)e[1] << 8 | (unsigned long)e[2] << 16 | (unsigned long)e[3] << 24);
    }
    return n;
}

/* The server's set into this device's backups. */
static int keep_theirs(SavesSync *r, char *path, size_t n)
{
    if (gdl_lus_backup(r->user, r->theirs, path, n) == 0)
        return 0;
    snprintf(r->err, sizeof r->err,
             "The other device's saves couldn't be kept in backups first, so nothing was changed. Free some space on "
             "this device, then sync again.");
    return -1;
}

/* Before this device's saves replace the server's (r->theirs) without a
 * question: what of theirs would be gone, and would the player want that?
 * Playing on never loses a character, so
 *  - one whose newest save here can't be read, or none of theirs being here
 *    any more (the folder lost, a new game begun), asks;
 *  - a character less, or one with less experience than it had, is
 *    probably meant (deleted, put back from a file), so it is sent, with
 *    theirs kept in backups here.
 * -1 to push, else the run's result. */
static int before_push(SavesSync *r, unsigned bad)
{
    int gone = 0, kept = 0, less = 0;
    char path[GDL_LUS_PATH];
    GdlLusSlotInfo a, b;

    if (bad) {
        /* What is saved here later goes on from the older copy, so the
         * question stays until the player picks: a state that is neither
         * side's. */
        save_state(r, r->their_rev, 0);
        return ask_player(r, SAVES_SYNC_WHY_UNREADABLE);
    }
    for (int s = 0; s < GDL_CHAR_SLOTS; s++) {
        if (!r->theirs->present[s])
            continue;
        gdl_lus_slot_info(r->theirs, s, &a);
        gdl_lus_slot_info(r->here, s, &b);
        if (!b.present || strcmp(a.name, b.name) != 0) {
            gone++;
        } else {
            kept++;
            less |= experience(r->here->body[s]) < experience(r->theirs->body[s]);
        }
    }
    if (gone && !kept)
        return ask_player(r, SAVES_SYNC_WHY_NONE_KEPT);
    if (gone || less) {
        if (keep_theirs(r, path, sizeof path) != 0)
            return fail(r, SAVES_SYNC_FAILED);
        fprintf(stderr, "gdl: sync: the server's saves had more than this device's, so they are kept as %s\n", path);
    }
    return -1;
}

/* Push this device's saves over revision rev: PUSHED, or ASK when another
 * device got there first. */
static int push(SavesSync *r, long long rev)
{
    unsigned char *buf, *theirs = NULL;
    size_t n, tn = 0;
    long long nr = 0;
    int rc;

    if (pack_here(r, &buf, &n) != 0)
        return fail(r, SAVES_SYNC_FAILED);
    rc = gdl_sync_push(r->url, r->key, rev, buf, n, &nr, &theirs, &tn, r->err, sizeof r->err);
    free(buf);
    if (rc == GDL_SYNC_STALE) {
        int pr = gdl_lus_parse(theirs, tn, r->theirs);
        free(theirs);
        if (pr != GDL_LUS_OK)
            return bad_saves(r, pr);
        r->their_rev = nr;
        return ask_player(r, SAVES_SYNC_WHY_BOTH);
    }
    if (rc == GDL_SYNC_NONE && rev > 0)
        return gone(r);
    if (rc != GDL_SYNC_OK)
        return from_request(r, rc);
    note(r, nr, gdl_lus_hash(r->here));
    return fail(r, SAVES_SYNC_PUSHED);
}

/* The server's saves in place of this device's (a backup first). */
static int take(SavesSync *r, long long rev)
{
    unsigned long before, after;
    GdlSyncState last;

    gdl_lus_read(r->user, r->here);
    before = gdl_lus_hash(r->here);
    gdl_sync_state_load(r->user, &last);
    /* First a state that is neither side's: closed half way, what is here
     * then never counts as this device's own changes. */
    if (save_state(r, rev, 0) != 0) {
        snprintf(r->err, sizeof r->err,
                 "sync-state.txt couldn't be written next to your saves, so nothing was changed. Free some space "
                 "there, then sync again.");
        return fail(r, SAVES_SYNC_FAILED);
    }
    if (gdl_lus_apply(r->user, r->theirs, r->io, r->backup, sizeof r->backup, r->err, sizeof r->err) != 0) {
        gdl_lus_read(r->user, r->here);
        after = gdl_lus_hash(r->here);
        if (after == before)
            gdl_sync_state_save(r->user, &last);
        return fail(r, SAVES_SYNC_FAILED);
    }
    note(r, rev, gdl_lus_hash(r->theirs));
    *r->here = *r->theirs;
    return fail(r, SAVES_SYNC_TOOK);
}

static int alloc(SavesSync *r)
{
    r->err[0] = 0;
    r->backup[0] = 0;
    if (!r->here)
        r->here = (GdlLus *)calloc(1, sizeof *r->here);
    if (!r->theirs)
        r->theirs = (GdlLus *)calloc(1, sizeof *r->theirs);
    if (!r->here || !r->theirs) {
        snprintf(r->err, sizeof r->err, "Out of memory.");
        return -1;
    }
    return 0;
}

static GdlSyncHash hashes(const GdlLus *b)
{
    GdlSyncHash h;

    h.hash = gdl_lus_hash(b);
    h.hash_098 = gdl_lus_hash_098(b);
    return h;
}

/* joining: r->key is new to this device, and kept only once the server
 * says it has saves. */
static int run(SavesSync *r, int joining)
{
    GdlSyncState last;
    GdlSyncHash here, theirs = {0, 0};
    unsigned char *buf = NULL;
    char key[GDL_SYNC_KEY + 1];
    size_t n = 0;
    long long srv = -1;
    unsigned bad;
    int rc, act;

    if (!r->key[0]) {
        snprintf(r->err, sizeof r->err, "Sync is off.");
        return fail(r, SAVES_SYNC_OFF);
    }
    if (!gdl_sync_norm(r->key, GDL_SYNC_KEY, key)) {
        snprintf(r->err, sizeof r->err,
                 "The sync key in gdl.ini isn't a whole key. Turn sync off on this device, then join again from "
                 "another one.");
        return fail(r, SAVES_SYNC_FAILED);
    }
    gdl_sync_state_load(r->user, &last);
    if (last.key && last.key != gdl_sync_key_tag(r->key))
        memset(&last, 0, sizeof last); /* another key's */
    gdl_lus_read(r->user, r->here);
    bad = unreadable(r);
    here = hashes(r->here);
    rc = gdl_sync_pull(r->url, r->key, &buf, &n, &srv, r->err, sizeof r->err);
    if (rc == GDL_SYNC_NONE)
        srv = -1;
    else if (rc != GDL_SYNC_OK)
        return from_request(r, rc);
    if (joining && srv < 0) {
        r->key[0] = 0;
        snprintf(r->err, sizeof r->err,
                 "That sync key has no saves on the server. Check it on your other device: a key is 20 letters and "
                 "numbers.");
        return fail(r, SAVES_SYNC_GONE);
    }
    if (buf) {
        int pr = gdl_lus_parse(buf, n, r->theirs);
        free(buf);
        if (pr != GDL_LUS_OK)
            return bad_saves(r, pr);
        theirs = hashes(r->theirs);
    }
    if (joining) {
        memset(&last, 0, sizeof last);
        if (saves_sync_set_key(r->user, r->key) != 0) {
            r->key[0] = 0;
            snprintf(r->err, sizeof r->err,
                     "The sync key couldn't be written to gdl.ini, so sync stays off. Free some space on this device, "
                     "then try again.");
            return fail(r, SAVES_SYNC_FAILED);
        }
    }
    r->err[0] = 0;
    r->their_rev = srv;
    r->rev = last.rev;
    act = gdl_sync_decide(&last, srv, theirs, here);
    bad = there(r, bad);
    if (act == GDL_SYNC_DO_PUSH && srv > 0 && (rc = before_push(r, bad)) >= 0)
        return rc;
    switch (act) {
    case GDL_SYNC_DO_NOTHING:
        return fail(r, SAVES_SYNC_SAME);
    case GDL_SYNC_DO_ADOPT:
        note(r, srv, theirs.hash);
        return fail(r, SAVES_SYNC_SAME);
    case GDL_SYNC_DO_PUSH:
        return push(r, srv < 0 ? 0 : srv);
    case GDL_SYNC_DO_TAKE:
        if (r->push_only)
            return ask_player(r, SAVES_SYNC_WHY_BOTH);
        return take(r, srv);
    case GDL_SYNC_DO_GONE:
        return gone(r);
    default:
        return ask_player(r, here.hash == 0       ? SAVES_SYNC_WHY_NONE_HERE
                             : theirs.hash == 0   ? SAVES_SYNC_WHY_NONE_THERE
                             : bad                ? SAVES_SYNC_WHY_UNREADABLE
                             : srv <= last.rev    ? SAVES_SYNC_WHY_OTHER
                                                  : SAVES_SYNC_WHY_BOTH);
    }
}

int saves_sync_run(SavesSync *r)
{
    if (alloc(r) != 0)
        return fail(r, SAVES_SYNC_FAILED);
    return run(r, 0);
}

int saves_sync_resolve(SavesSync *r, int keep_here)
{
    r->err[0] = 0;
    r->backup[0] = 0;
    if (!r->here || !r->theirs) {
        snprintf(r->err, sizeof r->err, "Sync again, then choose.");
        return fail(r, SAVES_SYNC_FAILED);
    }
    if (!keep_here)
        return take(r, r->their_rev);
    /* The other device's set, kept here in backups before it's replaced. */
    if (keep_theirs(r, r->backup, sizeof r->backup) != 0)
        return fail(r, SAVES_SYNC_FAILED);
    return push(r, r->their_rev);
}

int saves_sync_turn_on(SavesSync *r)
{
    if (alloc(r) != 0)
        return fail(r, SAVES_SYNC_FAILED);
    if (r->cancel) {
        snprintf(r->err, sizeof r->err, "Cancelled.");
        return fail(r, SAVES_SYNC_FAILED);
    }
    if (gdl_sync_new_key(r->key) != 0) {
        snprintf(r->err, sizeof r->err, "This device couldn't make a random key.");
        return fail(r, SAVES_SYNC_FAILED);
    }
    gdl_lus_read(r->user, r->here);
    push(r, 0); /* its state names the new key */
    if (r->result == SAVES_SYNC_PUSHED && save_key(r->key) != 0) {
        gdl_sync_forget(r->url, r->key, r->err, sizeof r->err);
        snprintf(r->err, sizeof r->err,
                 "The sync key couldn't be written to gdl.ini, so sync stays off. Free some space on this device, "
                 "then try again.");
        fail(r, SAVES_SYNC_FAILED);
    }
    if (r->result != SAVES_SYNC_PUSHED)
        r->key[0] = 0;
    return r->result;
}

int saves_sync_join(SavesSync *r, const char *code_or_key)
{
    char key[GDL_SYNC_KEY + 1], code[GDL_SYNC_CODE + 1];
    int rc;

    if (alloc(r) != 0)
        return fail(r, SAVES_SYNC_FAILED);
    if (gdl_sync_norm(code_or_key, GDL_SYNC_KEY, key)) {
        /* Typed by hand. run looks it up before it is kept: a key with no
         * saves was mistyped, or sync is off since. */
    } else if (gdl_sync_norm(code_or_key, GDL_SYNC_CODE, code)) {
        rc = gdl_sync_paired(r->url, code, key, r->err, sizeof r->err);
        if (rc != GDL_SYNC_OK)
            return fail(r, rc == GDL_SYNC_OFF ? SAVES_SYNC_OFF : SAVES_SYNC_FAILED);
    } else {
        snprintf(r->err, sizeof r->err, "A pairing code is 8 letters and numbers, a sync key 20.");
        return fail(r, SAVES_SYNC_FAILED);
    }
    snprintf(r->key, sizeof r->key, "%s", key);
    run(r, 1);
    /* Kept only when gdl.ini has it: no answer means trying again here. */
    if ((r->result == SAVES_SYNC_FAILED || r->result == SAVES_SYNC_OFF) && strcmp(saves_sync_key(), key) != 0)
        r->key[0] = 0;
    return r->result;
}

int saves_sync_turn_off(SavesSync *r)
{
    int rc = GDL_SYNC_OK;

    r->err[0] = 0;
    if (r->key[0])
        rc = gdl_sync_forget(r->url, r->key, r->err, sizeof r->err);
    if (rc != GDL_SYNC_OK && rc != GDL_SYNC_NONE)
        return from_request(r, rc);
    if (saves_sync_set_key(r->user, "") != 0) {
        snprintf(r->err, sizeof r->err,
                 "The server's copy is deleted, but gdl.ini couldn't be written. Free some space on this device, then "
                 "turn sync off again.");
        return fail(r, SAVES_SYNC_FAILED);
    }
    r->key[0] = 0;
    return fail(r, SAVES_SYNC_SAME);
}

const char *saves_sync_text(const SavesSync *r)
{
    int later = r->result == SAVES_SYNC_LATER;

    switch (r->result) {
    case SAVES_SYNC_SAME:
        return "Your saves are up to date.";
    case SAVES_SYNC_PUSHED:
        return "This device's saves went to the server.";
    case SAVES_SYNC_TOOK:
        return "Your saves from your other device are here now. The ones this device had are in backups.";
    case SAVES_SYNC_ASK:
    case SAVES_SYNC_LATER:
        switch (r->why) {
        case SAVES_SYNC_WHY_NONE_HERE:
            return later ? "This device has no saves any more, so none were sent: the next start asks which to keep."
                         : "This device has no saves any more, but the server still has them.";
        case SAVES_SYNC_WHY_NONE_THERE:
            return later ? "The server has no saves any more: the next start asks which to keep."
                         : "The server has no saves any more, but this device still has them.";
        case SAVES_SYNC_WHY_NONE_KEPT:
            return later ? "This device has none of the server's characters any more, so nothing was sent: the next "
                           "start asks which to keep."
                         : "This device has none of the characters the server has.";
        case SAVES_SYNC_WHY_UNREADABLE:
            return later ? "A save on this device can't be read, so none were sent: the next start asks which to keep."
                         : "A save on this device can't be read, but the server has it.";
        case SAVES_SYNC_WHY_OTHER:
            return later ? "The server's saves aren't the ones this device last synced: the next start asks which to "
                           "keep."
                         : "The server's saves aren't the ones this device last synced.";
        default:
            return later ? "Another device changed these saves: the next start syncs them."
                         : "Both devices changed these saves since they last synced.";
        }
    case SAVES_SYNC_GONE:
        return "This sync key has no saves on the server any more (sync was turned off on another device, or "
               "nothing synced for 90 days), so sync is off here too.";
    case SAVES_SYNC_OFF:
        return r->err[0] ? r->err : "Cross-save is off.";
    default:
        return r->err[0] ? r->err : "The sync didn't work. Try again later.";
    }
}
