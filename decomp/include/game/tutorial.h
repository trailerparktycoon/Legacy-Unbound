/* code\game\tutorial.c: the in-game help (tutorial) messages. */
#ifndef GAME_TUTORIAL_H
#define GAME_TUTORIAL_H

struct blitinst;

extern int help_flag;               /* a help message is up */
extern int help_time;               /* frames left on it */
extern int help_player;
extern int help_y;
extern struct blitinst *help_border[4];
extern int help_num;
extern int num_helps;
extern int help_lang;               /* the help_border slot in use */
extern int help_interval;
extern int help_lv;
extern int help_color;
extern int help_font;
extern int help_testflag;
extern int help_x;
extern int help_interval_idx;
extern int help;

void InitHelp(void);
void DoHelp(void);

#endif
