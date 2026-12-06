/* Invite links: the launcher as the system's handler for legacy-unbound://
 * links (lc_links.c, include/gdl_invite.h). */
#ifndef LC_LINKS_H
#define LC_LINKS_H

/* "links     on|off|another launcher (...)" into msg; 1 when this
 * launcher is the handler. */
int lc_links_status(char *msg, int msgsz);
/* Make this launcher the handler (per user); 0 when done. */
int lc_links_register(char *msg, int msgsz);
/* Take the handler away; 0 when done. */
int lc_links_unregister(char *msg, int msgsz);
/* A release launcher's window opening: register when the handler is
 * another launcher or none (GDL_NO_LINKS=1 skips it). */
void lc_links_auto(void);
/* Start the game straight into the room with this code (six letters,
 * already checked again here). 0 when it started; else why in err. */
int lc_invite_play(const char *code, char *err, int errsz);

#endif
