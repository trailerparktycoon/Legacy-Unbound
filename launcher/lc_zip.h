/* The release's Windows zip, read by the PC launcher's update
 * (docs/updater.md). tools/release.py writes it: one folder, the PC's files
 * in it, every entry stored (not deflated). Nothing else is accepted: no
 * other folder, no name off the allow-list, no path, no compression, no
 * encryption, no zip64. */
#ifndef LC_ZIP_H
#define LC_ZIP_H

/* Unpacks zip into dir: every entry must be "<top>/" or "<top>/<name>" with
 * name one of allowed[] (NULL-terminated), at most once each. Each file's
 * size and CRC-32 are checked and it is written as dir/<name>; present[i]
 * is set for each allowed[i] unpacked. 0 on success; -1 with err, and then
 * files already written may be left in dir for the caller to clear. */
int lc_zip_unpack(const char *zip, const char *top, const char *const allowed[], int present[], const char *dir,
                  char *err, int errsz);

#endif
