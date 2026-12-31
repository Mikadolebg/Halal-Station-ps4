#ifndef HALAL_HOME_PARTS_H
#define HALAL_HOME_PARTS_H

#include "home.h"
#include "maker.h"

/* What the layouts of app/homes.c are made of (app/home.c). */

/* An app that is on the screen, whole or going away. */
struct hero
{
    int i;
    const struct catalog_app* app;
    struct shelf_app s;
    float far;   /* 0: it is there; -1 or 1: the one before, or after */
    int alpha;   /* 0 to 255: of its words */
};
/* The one or two there are now: how many. */
int home_heroes(const struct home* h, struct hero out[2]);

/* The picture of the app, as that card, its corner at x, y; it slides that
   far when it goes. */
void home_picture(const struct home* h, const struct hero* o, struct canvas* c, const struct card* k, float x, float y, float slide);

/* The column of words of an app, from its foot up: its button, where it
   is, what it is, its name, its icon. */
struct column
{
    float x, foot, w;
    int title_px, title_lines;
    int line_px, line_most;
    int icon;       /* its size, 0 for none */
    int centred;
};
void home_column(const struct home* h, const struct hero* o, struct canvas* c, const struct column* k);

/* Its button, and beside it the way in, in a column that wide: how wide
   they are. c: NULL to know only that. */
float home_buttons(const struct home* h, const struct hero* o, struct canvas* c, float x, float y, float most, int centred, int enter);
/* The name, as large as fits in w and in that many lines (1 or 2), the
   last one on y: how high it is. */
int home_name(struct canvas* c, const char* name, int style, int px, int lines, float x, float y, float w, int centred, color_t col);

/* A row of icons. */
struct dock
{
    float x, y;       /* the middle of its left end, or its middle */
    int middle, right; /* x is its middle, its right end */
    float size, big, gap;
    float round;      /* the corners, for an icon 100 wide */
    int shade;
    int stand;        /* y is where they stand */
    int wide;         /* the icons on cards of 16 by 9, size high */
    float room;       /* how wide it may be, 0 for the screen: past that, they go by */
};
void home_dock(const struct home* h, struct canvas* c, const struct dock* k);
/* 0 to 1: how far the app i has come up when the app starts, each a little
   after the one before. */
float home_risen(const struct home* h, int i);
/* How wide it is now. */
float home_dock_width(const struct home* h, const struct dock* k);

#endif
