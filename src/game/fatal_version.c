/* The build's version for fatal_log.c's fatal.txt (tools/symbolize.py),
 * set by entry.c from gdl_version() at start. Its own object in
 * gdl_game_fakelib: entry.c's reference pulls only this file out of the
 * library, never fatal_log.o, whose bulletproof_printf and
 * EmergencyMessageBox would clash on macOS with the copies in the
 * -force_load'ed gdl_game (a duplicate symbol at the link). */
const char *gdl_fatal_version;
