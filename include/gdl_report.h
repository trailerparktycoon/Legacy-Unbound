/* Problem reports (docs/report.md): what a player sends when something
 * goes wrong, from the game's start screen or the launcher, on every
 * platform. Plain C, no SDL: the game builds and the launcher link it
 * (src/report).
 *
 * A report is a few text files from the settings folder (the log, the
 * newest crash and desync reports, the settings and the run files), each
 * with the home folder and user name replaced by <home>, plus a header
 * with the version, platform, OS and GPU. Never saves, game or disc files
 * or HD packs: only the names in gdl_report_name_allowed are read.
 *
 * It is packed into a .lur bundle: "LUR1", the manifest's length (32-bit
 * little-endian), the manifest (JSON: format, version, platform, os, gpu,
 * description, files with each name, size and gzip size), then each file
 * as one gzip member. It goes to the report service (server/report) with
 * an HTTPS POST after a small proof of work; the service answers with a
 * code like LU-7K3FQ-9M2XA. When that fails, or reports are off, the
 * bundle is saved in the settings folder instead. */
#ifndef GDL_REPORT_H
#define GDL_REPORT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GDL_REPORT_MAX_FILES 16
#define GDL_REPORT_DESC_MAX 2000   /* characters, not bytes */
#define GDL_REPORT_DEFAULT_URL "https://legacy-unbound.duckdns.org"
#define GDL_REPORT_ISSUES "https://github.com/trailerparktycoon/Legacy-Unbound/issues/new"
/* GitHub refuses longer URLs; the issue link stays under this. */
#define GDL_REPORT_URL_MAX 8000

typedef struct GdlReportFile {
    char name[64];
    char *data; /* redacted text, malloc'd */
    size_t size;
} GdlReportFile;

typedef struct GdlReport {
    char version[32];
    char platform[16]; /* windows, linux, steamdeck, mac or switch */
    char os[128];
    char gpu[160];
    char description[GDL_REPORT_DESC_MAX * 4 + 1]; /* UTF-8 */
    int nfiles;
    GdlReportFile files[GDL_REPORT_MAX_FILES];
    /* What redaction replaces: the home folder and the user's name (empty
     * when not known). Filled by gdl_report_init from the environment. */
    char home[512];
    char user[128];
    char home8[1024], user8[256]; /* Windows: the same in UTF-8, "" when no different */
} GdlReport;

/* ---- what goes in ---- */

/* The running platform's name: "windows", "linux", "steamdeck" (Linux in
 * the Steam Deck's SteamOS), "mac" or "switch". */
const char *gdl_report_platform(void);
/* The OS and its version ("Windows 10.0.26200", "Linux 6.5.0", "Horizon
 * 19.0.1"), into out. */
void gdl_report_os(char *out, size_t n);

/* Empties r and sets the header: version (gdl_version() when NULL), the
 * platform, os (gdl_report_os when NULL) and gpu (may be NULL), and the
 * home folder and user name redaction replaces. */
void gdl_report_init(GdlReport *r, const char *version, const char *gpu);
void gdl_report_free(GdlReport *r);

/* Whether a file of this name may go in a report: report.txt, gdl.log,
 * last-run.log, previous-run.log, gdl.ini, netplay-stats.txt,
 * exit-state.txt, missing.txt, fatal.txt, crash-YYYYMMDD-HHMMSS.txt,
 * crash-tick<n>.txt and desync-<frame>-host|join.txt. The report service
 * checks the same list. */
int gdl_report_name_allowed(const char *name);

/* Adds a file's text (redacted, and only its last part when it is long:
 * logs keep their newest lines). Replaces one of the same name. 0 on
 * success; -1 when the name isn't allowed or there's no room. */
int gdl_report_add(GdlReport *r, const char *name, const char *data, size_t n);

/* Reads the report's files from dirs (NULL-terminated; the first folder
 * that has a name wins): the logs, settings and run files, and the newest
 * 2 crash and 2 desync reports. Then report.txt, the header as text.
 * Returns how many files went in. */
int gdl_report_collect(GdlReport *r, const char *const *dirs);

/* The description the player typed: at most GDL_REPORT_DESC_MAX
 * characters, cut at a character; control characters other than new lines
 * and tabs dropped, and secrets hidden (gdl_report_hide). The home folder
 * and the name stay: the player wrote it. */
void gdl_report_set_description(GdlReport *r, const char *text);

/* Each file's name and size, for the confirm screen. */
int gdl_report_count(const GdlReport *r);
const char *gdl_report_file_name(const GdlReport *r, int i);
size_t gdl_report_file_size(const GdlReport *r, int i);

/* ---- redaction ---- */

/* s with every secret replaced by <hidden>, and no zero bytes, malloc'd:
 * the sync key (gdl.ini's [sync] key wherever it stands, GDL_SYNC_KEY, 20
 * symbols on their own or in fives), a pairing or download code (XXXX-XXXX,
 * and in an address, .../v1/key|pair|sync/...), a name and password in an
 * address, and a GitHub token. Whoever has a sync key can read and replace
 * the player's saves. NULL when out of memory. */
char *gdl_report_hide(const char *s, size_t n, size_t *out_n);

/* s with every home (either slash, any case on Windows and macOS) and
 * every whole-word user (not inside a longer word, number or address)
 * replaced by <home>, malloc'd; *out_n its length. Addresses and offsets
 * ("0x7ff6...", "+0x1a2b") are never words, so never changed. */
char *gdl_report_redact(const char *s, size_t n, const char *home, const char *user, size_t *out_n);

/* ---- the bundle ---- */

/* The .lur bundle (above), malloc'd. 0 on success. */
int gdl_report_pack(const GdlReport *r, unsigned char **out, size_t *n);
/* One gzip member of data (deflate with fixed codes; crc32 and size in
 * the trailer), malloc'd. 0 on success. */
int gdl_report_gzip(const unsigned char *data, size_t n, unsigned char **out, size_t *outn);
uint32_t gdl_report_crc32(const unsigned char *data, size_t n);

/* ---- a desync's inputs (report_inputs.c, docs/netplay.md "A desync report") ---- */

#define GDL_REPORT_INPUTS_BEGIN "-----BEGIN INPUTS-----"
#define GDL_REPORT_INPUTS_END "-----END INPUTS-----"
/* The block's base64 at most; a longer log goes beside the dump as
 * <dump without .txt>.gdll, which no report takes. */
#define GDL_REPORT_INPUTS_MAX (256u << 10)

/* Appends the session's log (a GDLL file's bytes, frames first to last)
 * to the desync dump at path: the inputs block, or with gdll NULL
 * "inputs: none (<none_why>)". said gets a line for the log. 0 on
 * success. */
int gdl_report_inputs_append(const char *dump, const unsigned char *gdll, size_t n, uint32_t first, uint32_t last,
                             const char *none_why, char *said, size_t saidn);

/* Saves a bundle as legacy-unbound-report-<UTC time>.lur in dir; the path
 * into path. 0 on success. */
int gdl_report_save(const unsigned char *bundle, size_t n, const char *dir, char *path, size_t pathsz);

/* ---- sending ---- */

/* Proof of work: SHA-256 of "<challenge>:<nonce>" (nonce in decimal) with
 * at least bits leading zero bits. solve tries nonces from 0 until one
 * fits or *cancel is set (may be NULL); 0 on success. */
int gdl_report_pow_ok(const char *challenge, uint64_t nonce, int bits);
int gdl_report_pow_solve(const char *challenge, int bits, uint64_t *nonce, volatile int *cancel);

/* The service: GDL_REPORT_URL, else [report] url in gdl.ini (passed as
 * setting), else GDL_REPORT_DEFAULT_URL when either is empty. "off"
 * turns sending off: the report is only saved. */
const char *gdl_report_url(const char *setting);

enum { GDL_REPORT_SENT, GDL_REPORT_OFF, GDL_REPORT_FAILED };
/* GET <url>/v1/challenge, the proof of work, then POST <url>/v1/report.
 * GDL_REPORT_SENT with the code in code; GDL_REPORT_OFF when sending is
 * off here or at the service; GDL_REPORT_FAILED with why in err. */
int gdl_report_send(const char *url, const unsigned char *bundle, size_t n, char *code, size_t codesz,
                    volatile int *cancel, char *err, size_t errsz);
/* How long the last send's proof of work took, in seconds, and how many
 * hashes it tried (the log). */
extern double gdl_report_pow_seconds;
extern unsigned long long gdl_report_pow_tries;

/* The bug form on GitHub with the code, platform, version and
 * description filled in (the form's field ids: report, platform, version,
 * what; source=crash-prompt when the crash prompt started it), under
 * GDL_REPORT_URL_MAX: a long description is cut and ends "(full text in
 * the report)". With what NULL, the short form for a QR code. The
 * platform's name is the form's (Windows, Linux, Steam Deck, Mac,
 * Switch). Returns the length. */
size_t gdl_report_issue_url(char *out, size_t n, const char *code, const char *platform, const char *version,
                            const char *what, int from_crash);

/* ---- the crash prompt ---- */

/* Whether the last run left a crash or watchdog report in dir (its
 * newest crash-*.txt or fatal.txt, from the last 3 days) that hasn't been
 * offered yet; its name and time go in key. gdl_report_crash_seen
 * remembers key (report-seen.txt in dir), so it's offered once. */
int gdl_report_crash_pending(const char *dir, char *key, size_t n);
void gdl_report_crash_seen(const char *dir, const char *key);

/* ---- the QR code ---- */

/* text as a QR code (medium error correction, the smallest version that
 * holds it): each module, 1 dark, row by row into modules (at least
 * GDL_REPORT_QR_MAX squared bytes). Returns the side in modules, 0 when
 * it doesn't fit. Nayuki's qrcodegen (MIT, src/report/third_party). */
#define GDL_REPORT_QR_MAX 177
int gdl_report_qr(const char *text, unsigned char *modules);

#ifdef __cplusplus
}
#endif

#endif
