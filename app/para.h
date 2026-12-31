#ifndef HALAL_PARA_H
#define HALAL_PARA_H

#include "canvas.h"

/* A text cut into lines. */

#define PARA_LINES 48

struct para
{
    const char* at[PARA_LINES];
    int len[PARA_LINES];
    int n;
    int more; /* it had more lines than were wanted */
};

/* Cuts text into lines of at most width pixels, between words, or between
   the characters of the scripts without spaces, and where it has a new
   line. most: that many lines, PARA_LINES at most. */
void para_cut(struct para* p, int style, int px, const char* text, int width, int most);

/* Draws its lines, the first one's baseline at y: on the right of the
   width for a text that reads from there. */
void para_draw(const struct para* p, struct canvas* c, int style, int px, int x, int y, int width, int step, color_t col);
/* Whether it reads from the right. */
int para_rtl(const struct para* p);

#endif
