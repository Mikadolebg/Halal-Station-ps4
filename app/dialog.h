#ifndef HALAL_DIALOG_H
#define HALAL_DIALOG_H

#include "canvas.h"
#include "input.h"

/* A window over the screen: a few words, a button or two, sometimes a box
   to tick. What it says is given each time: it may change while it is
   open. */

#define DIALOG_NONE 0
#define DIALOG_TICK -1 /* the box was pressed */

struct dialog_words
{
    const char* title;
    char text[700];
    struct
    {
        const char* label;
        int act; /* more than 0 */
    } buttons[2];     /* the circle does what the last one does */
    int nbuttons;
    const char* tick; /* NULL: no box */
    const char* tick_what;
    int ticked;
    int bar;          /* a progress bar, */
    float part;       /* 0 to 1 */
};

struct dialog
{
    int open;
    float shown;
    int row, button;
    long long since;
    struct dialog_words last; /* it goes away with what it said */
};

void dialog_open(struct dialog* d, long long now);
void dialog_close(struct dialog* d);
/* What was chosen: an act, DIALOG_TICK or DIALOG_NONE. */
int dialog_input(struct dialog* d, const struct dialog_words* w, const struct input* in);
int dialog_step(struct dialog* d, float dt);
/* w: NULL once it is closed. */
void dialog_draw(struct dialog* d, const struct dialog_words* w, struct canvas* c);

#endif
