#ifndef HALAL_HOME_H
#define HALAL_HOME_H

#include "canvas.h"
#include "catalog.h"
#include "input.h"
#include "ui.h"

/* The apps: one is chosen, and has the screen; the others wait beside. How
   they are laid out is the theme's (app/homes.c). */
struct home
{
    int chosen;
    struct spring at;                 /* on its way to the chosen one */
    struct spring open[CATALOG_APPS]; /* 0 to 1: how large its icon is */
    float risen;                      /* 0 to 1: they come up when the app starts */
    /* Its pictures follow each other. */
    int slide[CATALOG_APPS], before; /* the one that is shown, the one before it */
    float turned;                    /* 0 to 1: from that one to this one */
    float rested;                    /* seconds since something was done */
    float pushed;                    /* 1, then 0: the button gives way */
};

enum home_wish
{
    HOME_NOTHING,
    HOME_DEED,  /* the button of the chosen app */
    HOME_ENTER, /* all there is to know about it */
    HOME_ALL    /* everything that is not here yet */
};

void home_init(struct home* h);
enum home_wish home_press(struct home* h, const struct press* p);
/* That app at once, as if it had been there all along. */
void home_look_at(struct home* h, int chosen);
/* Another catalog is shown: the chosen app is there now, or gone (-1). */
void home_moved(struct home* h, int chosen);
/* resting: nothing covers it, and its pictures may follow each other. */
int home_step(struct home* h, float dt, int calm, int resting);

/* picture: the large one too; without, app/detail.h has it. */
void home_draw(const struct home* h, struct canvas* c, int picture);
/* The picture of the app i that is shown now, or NULL; and where it is,
   its corners in r. */
const char* home_image(const struct home* h, int i);
struct box
{
    float x, y, w, h, r;
};
struct box home_picture_box(void);

/* How many apps can be installed or brought up to date in one go. */
int home_missing(void);

#endif
