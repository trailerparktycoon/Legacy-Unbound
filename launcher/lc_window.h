/* What the launcher's borderless window needs from the system beyond SDL. */
#ifndef LC_WINDOW_H
#define LC_WINDOW_H

struct SDL_Window;

/* Before the window is made. Windows: SDL drops "resizable" from a
 * borderless window unless it is asked to keep the style, and then neither
 * the edges, Maximise nor a move to a screen with another scaling changes
 * the picture's size. */
void lc_window_hints(void);
/* After it and its renderer are made. Windows: maximised it leaves the
 * taskbar alone on any screen, as other windows do; its size is right at
 * once on a screen with another scaling; and no title bar is drawn over the
 * picture. */
void lc_window_made(struct SDL_Window *w);

#endif
