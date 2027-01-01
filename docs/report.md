# Problem reports

**Report a problem** sends a report privately to the maintainers. Nothing is sent unless the
player chooses to. [privacy.md](privacy.md) is the player's version of what it holds.

- [For players](#for-players)
- [What a report holds](#what-a-report-holds) and [the bundle](#the-bundle-lur)
- [Sending](#sending) and [the service](#the-service)
- [Reading a report](#reading-a-report)
- [Tests](#tests)

| Part | Where |
| --- | --- |
| What a report holds, redaction, the bundle, the upload, the issue link, the QR code | `src/report/` (`include/gdl_report.h`), with Nayuki's qrcodegen (MIT) in `src/report/third_party/` |
| The steps and pages, shared by the game and the launcher | `launcher/ui_report.c` |
| The game's start screen entry and the crash prompt | `src/game/net_screen.c` |
| The launcher's button | `launcher/launcher_gui.c` |
| Where the run files go | `src/game/run_dir.c` (`include/gdl_run.h`) |
| The upload's HTTP | `gdl_http_post` in `src/update/update_http.c` (WinHTTP, libcurl, switch-curl) |
| The service | `server/report/` (Go), `server/deploy/` (units, Caddyfile, scripts) |
| The issue forms, the label workflow, CONTRIBUTING.md, SECURITY.md | `tools/publish/public/` (the public repository only) |

## For players

- **In the game,** on the start screen: **X** (the Switch's **Y**, by position, or **C** on a
  keyboard). After a crash, the next start asks once whether to report it.
  `GDL_REPORT_PROMPT=0` turns that off.
- **In the launcher,** on the Play page, for when the game won't start.

The steps are the same in both:

1. **What happened,** up to 2,000 characters.
2. **What will be sent:** each file and its size.
3. **Send and open the issue form,** or **Send without GitHub**.
4. **The report's code,** and with the issue form a QR code and a link.

If the service can't be reached, the report is saved as
`legacy-unbound-report-<UTC time>.lur` and the page says where.

**Typing.** Enter goes on, and Shift+Enter starts a new line. Escape ends typing, and again
cancels. The Switch and Android open their own keyboards with A or a tap. The Switch's takes
500 characters at a time, so a longer description is added in parts. `GDL_REPORT_FILL=<n>`
starts with n characters, for tests.

## What a report holds

Only these files, from the settings folder (and `/switch/gdl/` on the Switch). The service has
the same list (`gdl_report_name_allowed`):

| File | What |
| --- | --- |
| `report.txt` | The header: version, platform, OS and version, GPU, the time |
| `gdl.log` (`GDL_LOG`'s file, or the Switch's), `last-run.log` (the launcher's), `previous-run.log` | The log, and the run before's (kept at start so a report after a crash still has it) |
| `crash-*.txt` (the newest 2), `fatal.txt`, `missing.txt`, `exit-state.txt` | The run files |
| `desync-*.txt` (the newest 2, each with the session's inputs: docs/netplay.md, "A desync report"), `netplay-stats.txt` | LAN and online play |
| `gdl.ini` | The settings, without the sync key |

Never saves (`user/`), the game's files, disc images or HD texture packs.

- **Redaction:** the home folder and the user's name become `<home>` in every file. A name
  that could be a number or a word from the log is left alone, so crash addresses stay
  readable. The description keeps both.
- **The sync key is left out:** anyone who has it can read and replace the player's saves.
  From `gdl.ini` go the `[sync] key` line, the comments in `[sync]`, and any commented-out
  `key` line. From every file goes the key or code in a cross-save address (`/v1/key/...`),
  which the log has when a sync couldn't reach the service.
- **Other secrets:** what still looks like a sync key becomes `<hidden>` in every file, the
  description and the issue form's link (`gdl_report_hide`): `GDL_SYNC_KEY`, or 20 symbols on
  their own or in fives. So do pairing and download codes, a name and password in an address,
  and GitHub tokens.
- **Text only:** anything that isn't plain text becomes `?`.
- **Size:** a log keeps its newest 1.5 MB, however long it is, and other files their first 512 KB. If the packed
  report is over 2 MB, the logs lose their oldest lines.
- **Kept on the device:** the newest 5 crash reports and 5 desync reports.

## The bundle (.lur)

A simple format of its own, so the service can check it easily:

```
"LUR1"                      4 bytes
manifest length             uint32, little-endian, at most 65,536
manifest                    UTF-8 JSON
each file, in the manifest's order, as one gzip member (RFC 1952)
```

```json
{"format": 1, "version": "1.0.0", "platform": "windows", "os": "Windows 10.0.26200",
 "gpu": "...", "description": "...",
 "files": [{"name": "report.txt", "size": 180, "gz": 151}, ...]}
```

`platform` is `windows`, `linux`, `steamdeck`, `mac`, `switch` or `android`.
Each key comes once, spelled as above. The service ignores keys it doesn't know.
`tools/scripts/check_lur.py` reads a bundle with Python.

## Sending

1. `GET <url>/v1/challenge` gives a challenge and a number of bits.
2. The game finds a number whose SHA-256 with the challenge starts with that many zero bits.
   It takes under a second or two, and stops someone from flooding the service.
3. `POST <url>/v1/report` sends the report and gives a code, `LU-XXXXX-XXXXX`.

The address is `GDL_REPORT_URL`, or `[report] url` in `gdl.ini`, or
`https://legacy-unbound.duckdns.org`. `off` never sends. If the service says reports are off,
the report is only saved.

## The issue link

The link opens the public repository's `bug.yml` form with the report's code, platform,
version, title and description filled in. It stays under 8,000 characters. The QR code leaves
out the description, so it can be scanned from a TV.

## The issue forms and labels

`tools/publish/public/.github/` holds the public repository's issue forms and the workflow
that labels new issues (`issue-labels.yml`). The workflow runs
`.github/scripts/issue_labels.py`, which reads the issue as text and adds:

- the platform, the area, and the Android device
- `type: crash-report` when it came from the crash prompt
- `needs-logs` when there is no report code and nothing attached

`issue_labels.py --self-test` runs in CI.

## The service

`server/report` (`gdl-report`) runs on the online server beside the relay, with its own user.
`server/deploy/README.md` has the setup.

- **Nothing can list or read a report** over the network.
- **HTTPS only,** through Caddy.
- **Limits:** 2 MB a report, 3 an hour and 10 a day from one address, 200 a day in all. The
  names, text and size are checked, and a `dev` build is refused.
- **Addresses** are kept only in memory, for the limits.
- **Sync keys and save codes are blanked** before a report is stored (`clean.go`): the key in
  `gdl.ini`, that key anywhere else in the report, and what follows `/v1/key/`, `/v1/sync/` and
  `/v1/pair/`. Each character becomes `*`. If that fails, the report isn't stored.
- **Storage:** 2 GB at most. When it is full, new reports are refused. Reports are deleted
  after 8 days, and are gone from the server's backups within 30.
- **To turn reports off:** set `"enabled": false` in `/etc/gdl-report/config.json`. The game
  then saves reports instead.

### Alerts

`report_notify.py` emails me about new reports, and about new issues on the public
repository.

- The first after a quiet time is sent at once. After that, at most one summary an hour.
- More than 100 reports in a day sends a warning.
- The emails hold codes, platforms, versions, counts, and issue titles and links. They never
  hold addresses, descriptions or logs.

### Reading a report

```sh
python server/deploy/report_get.py --list-recent
python server/deploy/report_get.py LU-XXXXX-XXXXX
```

It works over SSH and unpacks the report into `scratch/reports/<code>/`. Reports are private:
never paste one into an issue or PR, and delete the folder when you're done.

### Cleaning the stored reports

On the server, this blanks sync keys and save codes in the reports already stored. It prints
only counts. The service can stay up, and it is safe to run again.

```sh
sudo -u gdl-report /opt/gdl-online/gdl-report -clean-stored -dry-run   # changes nothing
sudo -u gdl-report /opt/gdl-online/gdl-report -clean-stored
```

A report keeps its date, so it is still deleted after 8 days.

## Tests

- **`report_core`** (ctest): names, redaction, sizes, the bundle, the link and the QR code.
  `report_bundle_py` reads the bundle with Python.
- **`launcher_report_page`** (ctest): the pages, from typing to sending: what is sent, when, and
  what the player is told when it can't be.
- **Screenshots** in the launcher: `report-type`, `report-confirm`, `report-sent` and
  `report-saved`.
- **`server/report`:** every limit, bad input, the alerts, the cleaning, and fuzz tests of the
  bundle and the cleaning.

### The game's own online features in CI

**No build without HTTP.** Every build for players is configured with `GDL_REQUIRE_HTTP=ON`
(`src/update/CMakeLists.txt`). Without an HTTP library it stops, instead of quietly losing
reports, sync and updates.

**`GDL_NETCHECK=<url>`** (`src/game/netcheck.c`) makes the game itself send a report, upload
and download saves, use a sync key, and check for updates. It prints a line for each and exits
with 0 or 1:

```
gdl: netcheck: report: ok (mac 1.0.0, 1 files, 342 bytes: LU-ZPQ6N-4N42G)
```

`tools/scripts/netcheck.py --exe <gdl>` runs it against `mock_report_server.py`, never the real
service. The stand-in reads its rules from the real service's Go source, so the two can't
drift. CI runs it on the PC, the Mac and the Android emulator.
