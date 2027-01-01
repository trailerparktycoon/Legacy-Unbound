/* Updates from the project's GitHub releases (docs/updater.md): the build's
 * version, the release feed, SHA-256 and SHA256SUMS, and HTTP that follows
 * redirects by hand so a token never reaches the download host. Plain C,
 * no SDL: the PC launcher and gdl.nro both link it (src/update). */
#ifndef GDL_UPDATE_H
#define GDL_UPDATE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- versions ---- */

/* The version this build was configured with (-DGDL_VERSION), without a
 * leading v: "dev" for every build that isn't a release. */
const char *gdl_version(void);
/* The release feed the build was configured with (GDL_UPDATE_URL, else
 * GDL_UPDATE_REPO's releases/latest on api.github.com). */
const char *gdl_update_default_url(void);
/* The version updates compare against: GDL_UPDATE_CURRENT when set (tests),
 * else gdl_version(). */
const char *gdl_update_current(void);

/* Dotted integers ("1.2.0", "v1.2"), up to 4 parts: the count, or -1 when
 * the string is anything else ("dev", "1.2-rc1"). */
int gdl_version_parse(const char *s, int parts[4]);
int gdl_version_is_release(const char *s);
/* <0, 0 or >0 as a is older, the same or newer than b (missing parts are
 * 0); -2 when either isn't a release version. */
int gdl_version_compare(const char *a, const char *b);

/* ---- SHA-256 ---- */

typedef struct GdlSha256 {
    uint32_t h[8];
    uint64_t bytes;
    unsigned char buf[64];
    size_t n;
} GdlSha256;
void gdl_sha256_init(GdlSha256 *s);
void gdl_sha256_update(GdlSha256 *s, const void *data, size_t n);
void gdl_sha256_final(GdlSha256 *s, unsigned char out[32]);
/* Lower-case hex of 32 bytes. */
void gdl_sha256_hex(const unsigned char d[32], char out[65]);
/* A file's hash, as hex; 0 on success. */
int gdl_sha256_file(const char *path, char hex[65]);

/* SHA256SUMS ("<hex>  <name>" or "<hex> *<name>" lines, as sha256sum
 * writes them): name's hash, lower-case, in hex. 0 when it is listed. */
int gdl_sums_lookup(const char *text, const char *name, char hex[65]);

/* ---- the release feed ---- */

#define GDL_UPDATE_MAX_ASSETS 32
#define GDL_UPDATE_NOTES_MAX 6144

typedef struct GdlUpdateAsset {
    char name[128];
    char url[768];     /* browser_download_url */
    char api_url[768]; /* url: the API's copy (a token's route to a private repo) */
    long long size;
} GdlUpdateAsset;

typedef struct GdlRelease {
    char tag[64];      /* tag_name */
    char version[64];  /* the tag without a leading v */
    char page[512];    /* html_url: the release's page, for notify mode */
    char notes[GDL_UPDATE_NOTES_MAX]; /* body, as gdl_release_notes's lines ("" when none) */
    int nassets;
    GdlUpdateAsset assets[GDL_UPDATE_MAX_ASSETS];
} GdlRelease;

/* GitHub's releases/latest JSON: tag_name, html_url, body (into notes)
 * and assets[] (name, browser_download_url, url, size); everything else
 * is skipped. 0 on success. */
int gdl_release_parse(const char *json, size_t n, GdlRelease *r);
const GdlUpdateAsset *gdl_release_asset(const GdlRelease *r, const char *name);
/* A release's notes (Markdown) as the update pages show them
 * (src/update/update_notes.c): one line per paragraph or list item, "# "
 * before a heading (or a paragraph that is one bold line), "- " or "1. "
 * before an item ("  " before that when nested), an empty line between
 * blocks, and "**" around bold. Links keep their text, images, comments
 * and tags are dropped. Cut at a whole line to fit cap. Its length. */
size_t gdl_release_notes(const char *md, char *out, size_t cap);

/* ---- HTTP ---- */

/* Progress: bytes so far and the total (-1 unknown). Nonzero cancels. */
typedef int (*GdlHttpProgress)(void *user, long long got, long long total);

/* GET url, following up to 8 redirects by hand. token (may be NULL) goes,
 * as "Authorization: Bearer", only to https://api.github.com, never to
 * another host a redirect names. The body goes to the file save_path when
 * given (written to save_path.part, renamed when complete), else to
 * *body (malloc'd, NUL-terminated, at most 8 MB). 0 on success, else why
 * in err. */
int gdl_http_get(const char *url, const char *accept, const char *token, const char *save_path, char **body,
                 size_t *len, GdlHttpProgress progress, void *user, char *err, int errsz);
/* One request to url with no redirects followed and no token: a POST of
 * data (n bytes) when data is given, else a GET. headers are more header
 * lines ("Name: value\r\n" each; may be NULL). *status is the HTTP status
 * (0 when there was no answer) and *body (malloc'd, NUL-terminated, at
 * most 64 KB) the answer whatever its status, so an error's own text can
 * be read. 0 when an answer came, else why in err. The problem reports
 * (src/report) send with it. */
int gdl_http_post(const char *url, const char *headers, const void *data, size_t n, int *status, char **body,
                  size_t *len, char *err, int errsz);
/* The same with any method (GET, POST, PUT, DELETE: data goes with a POST
 * or PUT), an answer body of at most max bytes (0: 64 KB) and, when
 * want_header is given, that answer header's value in header_out ("" when
 * there is none). Cross-save (src/report/sync_net.c) uses it. */
int gdl_http_request(const char *method, const char *url, const char *headers, const void *data, size_t n,
                     size_t max, const char *want_header, char *header_out, size_t header_n, int *status,
                     char **body, size_t *len, char *err, int errsz);
/* Whether a token may go to url: https and the host api.github.com. */
int gdl_http_token_allowed(const char *url);
/* Whether this build has HTTP at all (the Switch without switch-curl
 * hasn't). */
int gdl_http_available(void);
/* Releases what HTTP set up (libcurl's global state and, on the Switch,
 * its TLS service), so nothing the process handed a system service
 * outlives it. Call before exiting; the next gdl_http_get sets it up
 * again. */
void gdl_http_cleanup(void);

/* ---- updating ---- */

/* The feed: GDL_UPDATE_URL ([update] url), else the built-in one. The
 * token: GDL_UPDATE_TOKEN, else the first line of update-token.txt in
 * user_dir; NULL when neither. */
const char *gdl_update_url(const char *setting);
/* What an update does once the player says yes: "apply" (download,
 * check, swap in) or "notify" (point at the release page, for releases
 * without binaries). The GDL_UPDATE_MODE environment variable (tests),
 * else setting (gdl.ini no longer has one, so callers' lookups find only
 * that variable), else the build's (CMake GDL_UPDATE_MODE). */
const char *gdl_update_mode(const char *setting);
int gdl_update_notify_only(const char *setting);
const char *gdl_update_token(const char *user_dir);

/* Fetches the feed. 0 on success, with *newer set when its version is
 * newer than gdl_update_current() (never for a dev build). */
int gdl_update_fetch(const char *url, const char *token, GdlRelease *r, int *newer, char *err, int errsz);
/* The release's SHA256SUMS, malloc'd; NULL with err set when it has none. */
char *gdl_update_fetch_sums(const GdlRelease *r, const char *token, char *err, int errsz);
/* Downloads one asset to dest and checks it against sums: 0 when its hash
 * is listed and matches; otherwise dest is removed and err says why. */
int gdl_update_download(const GdlRelease *r, const char *sums, const char *name, const char *dest,
                        const char *token, GdlHttpProgress progress, void *user, char *err, int errsz);
/* A program replacing itself (gdl.nro): the release's SHA256SUMS, then
 * asset name downloaded and checked to self + ".new". Writes nothing but
 * that file (and its .part while downloading). 0 on success. */
int gdl_update_self_download(const GdlRelease *r, const char *name, const char *self, const char *token,
                             GdlHttpProgress progress, void *user, char *err, int errsz);
/* Puts newfile in target's place: target to target.old, newfile to
 * target, then target.old removed when it can be (a running program's
 * file is removed on its next start). Puts target back if the move fails.
 * 0 on success. */
int gdl_update_replace(const char *target, const char *newfile, char *err, int errsz);

/* The Linux folder build (src/update/update_linux.c; Linux only): the
 * release's tarball downloaded into install_dir/.legacy-unbound-update/,
 * checked against SHA256SUMS, unpacked with the system's tar and its
 * entries checked; then gdl, gdl-launcher, lib/ and the licence texts it
 * has are swapped in, everything put back if one fails. Nothing else in
 * install_dir (the disc, gdl.iso, saves, settings) is touched. applied
 * lists the names installed. 0 on success. */
#define GDL_UPDATE_LINUX_ASSET "legacy-unbound-linux-x86_64.tar.gz"
int gdl_update_linux_apply(const GdlRelease *r, const char *install_dir, const char *token,
                           GdlHttpProgress progress, void *user, char *applied, int appliedsz, char *err, int errsz);
/* What an earlier update left: its folder, with a swap that was cut off put
 * back, and what 0.9.8 and older left in install_dir/update/ (only the
 * names they made). Does nothing while another process is updating. */
void gdl_update_linux_cleanup(const char *install_dir);

#ifdef __cplusplus
}
#endif

#endif
