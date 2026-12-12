/* A sync key's steps (saves_sync.h). */
#include "saves_sync.h"
#include "gdl_platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *saves_sync_key(void)
{
    const char *k = gdl_setting("GDL_SYNC_KEY");
    return k ? k : "";
}

int saves_sync_set_key(const char *user, const char *key)
{
    GdlSyncState st = {0, 0};

    gdl_sync_state_save(user, &st);
    return gdl_setting_save("GDL_SYNC_KEY", key ? key : "");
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

/* The state after this device's saves are the server's revision rev. */
static void note(SavesSync *r, long long rev)
{
    GdlSyncState st;

    gdl_lus_read(r->user, r->here);
    st.rev = rev;
    st.hash = gdl_lus_hash(r->here);
    r->rev = rev;
    if (gdl_sync_state_save(r->user, &st) != 0)
        fprintf(stderr, "gdl: sync: couldn't write sync-state.txt in %s\n", r->user);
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
        if (pr != GDL_LUS_OK) {
            snprintf(r->err, sizeof r->err, "The server's saves didn't read right (%s).", gdl_lus_error(pr));
            return fail(r, SAVES_SYNC_FAILED);
        }
        r->their_rev = nr;
        if (r->push_only)
            return fail(r, SAVES_SYNC_LATER);
        return fail(r, SAVES_SYNC_ASK);
    }
    if (rc == GDL_SYNC_NONE && rev > 0) {
        saves_sync_set_key(r->user, "");
        return fail(r, SAVES_SYNC_GONE);
    }
    if (rc != GDL_SYNC_OK)
        return from_request(r, rc);
    note(r, nr);
    return fail(r, SAVES_SYNC_PUSHED);
}

/* The server's saves in place of this device's (a backup first). */
static int take(SavesSync *r, long long rev)
{
    if (gdl_lus_apply(r->user, r->theirs, r->io, r->backup, sizeof r->backup, r->err, sizeof r->err) != 0)
        return fail(r, SAVES_SYNC_FAILED);
    note(r, rev);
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

int saves_sync_run(SavesSync *r)
{
    GdlSyncState last;
    unsigned char *buf = NULL;
    size_t n = 0;
    long long srv = -1;
    unsigned long hh, sh = 0;
    int rc;

    if (alloc(r) != 0)
        return fail(r, SAVES_SYNC_FAILED);
    if (!r->key[0]) {
        snprintf(r->err, sizeof r->err, "Sync is off.");
        return fail(r, SAVES_SYNC_OFF);
    }
    gdl_sync_state_load(r->user, &last);
    gdl_lus_read(r->user, r->here);
    hh = gdl_lus_hash(r->here);
    rc = gdl_sync_pull(r->url, r->key, &buf, &n, &srv, r->err, sizeof r->err);
    if (rc == GDL_SYNC_NONE)
        srv = -1;
    else if (rc != GDL_SYNC_OK)
        return from_request(r, rc);
    if (buf) {
        int pr = gdl_lus_parse(buf, n, r->theirs);
        free(buf);
        if (pr != GDL_LUS_OK) {
            snprintf(r->err, sizeof r->err, "The server's saves didn't read right (%s).", gdl_lus_error(pr));
            return fail(r, SAVES_SYNC_FAILED);
        }
        sh = gdl_lus_hash(r->theirs);
    }
    r->their_rev = srv;
    r->rev = last.rev;
    switch (gdl_sync_decide(&last, srv, sh, hh)) {
    case GDL_SYNC_DO_NOTHING:
        return fail(r, SAVES_SYNC_SAME);
    case GDL_SYNC_DO_ADOPT:
        note(r, srv);
        return fail(r, SAVES_SYNC_SAME);
    case GDL_SYNC_DO_PUSH:
        return push(r, srv < 0 ? 0 : srv);
    case GDL_SYNC_DO_TAKE:
        if (r->push_only)
            return fail(r, SAVES_SYNC_LATER);
        return take(r, srv);
    case GDL_SYNC_DO_GONE:
        saves_sync_set_key(r->user, "");
        return fail(r, SAVES_SYNC_GONE);
    default:
        return fail(r, r->push_only ? SAVES_SYNC_LATER : SAVES_SYNC_ASK);
    }
}

int saves_sync_resolve(SavesSync *r, int keep_here)
{
    r->err[0] = 0;
    r->backup[0] = 0;
    if (!r->here || !r->theirs)
        return fail(r, SAVES_SYNC_FAILED);
    if (!keep_here)
        return take(r, r->their_rev);
    /* The other device's set, kept here in backups before it's replaced. */
    if (gdl_lus_backup(r->user, r->theirs, r->backup, sizeof r->backup) != 0) {
        snprintf(r->err, sizeof r->err,
                 "The other device's saves couldn't be kept in backups first, so nothing was changed.");
        return fail(r, SAVES_SYNC_FAILED);
    }
    return push(r, r->their_rev);
}

int saves_sync_turn_on(SavesSync *r)
{
    if (alloc(r) != 0)
        return fail(r, SAVES_SYNC_FAILED);
    if (gdl_sync_new_key(r->key) != 0) {
        snprintf(r->err, sizeof r->err, "This device couldn't make a random key.");
        return fail(r, SAVES_SYNC_FAILED);
    }
    {
        GdlSyncState st = {0, 0};
        gdl_sync_state_save(r->user, &st);
    }
    gdl_lus_read(r->user, r->here);
    push(r, 0);
    if (r->result != SAVES_SYNC_PUSHED)
        return r->result;
    if (gdl_setting_save("GDL_SYNC_KEY", r->key) != 0) {
        gdl_sync_forget(r->url, r->key, r->err, sizeof r->err);
        snprintf(r->err, sizeof r->err, "The sync key couldn't be written to gdl.ini, so sync stays off.");
        return fail(r, SAVES_SYNC_FAILED);
    }
    return r->result;
}

int saves_sync_join(SavesSync *r, const char *code_or_key)
{
    char key[GDL_SYNC_KEY + 1], code[GDL_SYNC_CODE + 1];
    int rc;

    if (alloc(r) != 0)
        return fail(r, SAVES_SYNC_FAILED);
    if (gdl_sync_norm(code_or_key, GDL_SYNC_KEY, key)) {
        /* Typed by hand. */
    } else if (gdl_sync_norm(code_or_key, GDL_SYNC_CODE, code)) {
        rc = gdl_sync_paired(r->url, code, key, r->err, sizeof r->err);
        if (rc != GDL_SYNC_OK)
            return fail(r, rc == GDL_SYNC_OFF ? SAVES_SYNC_OFF : SAVES_SYNC_FAILED);
    } else {
        snprintf(r->err, sizeof r->err, "A pairing code is 8 letters and numbers, a sync key 20.");
        return fail(r, SAVES_SYNC_FAILED);
    }
    snprintf(r->key, sizeof r->key, "%s", key);
    if (saves_sync_set_key(r->user, key) != 0) {
        snprintf(r->err, sizeof r->err, "The sync key couldn't be written to gdl.ini.");
        return fail(r, SAVES_SYNC_FAILED);
    }
    saves_sync_run(r);
    if (r->result == SAVES_SYNC_GONE)
        snprintf(r->err, sizeof r->err, "That sync key has no saves on the server.");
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
        snprintf(r->err, sizeof r->err, "gdl.ini couldn't be written.");
        return fail(r, SAVES_SYNC_FAILED);
    }
    r->key[0] = 0;
    return fail(r, SAVES_SYNC_SAME);
}

const char *saves_sync_text(const SavesSync *r)
{
    switch (r->result) {
    case SAVES_SYNC_SAME:
        return "Your saves are up to date.";
    case SAVES_SYNC_PUSHED:
        return "This device's saves went to the server.";
    case SAVES_SYNC_TOOK:
        return "Your saves from your other device are here now. The ones this device had are in backups.";
    case SAVES_SYNC_ASK:
        return "Both devices changed these saves since they last synced.";
    case SAVES_SYNC_LATER:
        return "Another device changed these saves: the next start syncs them.";
    case SAVES_SYNC_GONE:
        return "This sync key has no saves on the server any more (sync was turned off on another device, or "
               "nothing synced for 90 days), so sync is off here too.";
    case SAVES_SYNC_OFF:
        return r->err[0] ? r->err : "Cross-save is off.";
    default:
        return r->err[0] ? r->err : "The sync didn't work.";
    }
}
