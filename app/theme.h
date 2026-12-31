#ifndef HALAL_THEME_H
#define HALAL_THEME_H

#include "canvas.h"

/* The themes. Each is a way to show the same things: its own letters, its
   own matter, its own place for each thing on the screen of the apps
   (app/homes.c), its own way to go from one to the next. */
enum theme_id
{
    THEME_DAY,    /* white, clear, soft shades */
    THEME_CINEMA, /* a dark room, the app as large as the wall */
    THEME_ROOM,   /* the app on the television of a living room it lights */
    THEME_PAPER,  /* a printed page */
    THEME_GLASS,  /* panes of glass over folds of colour */
    THEME_PIXEL,  /* the games of forty years ago */
    THEME_SUMMIT, /* mountains and a lake, an hour of the day for each app */
    THEME_POSTER, /* one flat colour, and very large letters */
    THEME_WAVES,  /* the waves of the console, and letters made of its buttons */
    THEME_COUNT
};

/* What a panel is made of. */
enum matter
{
    MATTER_SHEET, /* a sheet that throws a soft shade */
    MATTER_VEIL,  /* a colour one sees through */
    MATTER_GLASS, /* the same, blurred */
    MATTER_INK,   /* nothing but lines */
    MATTER_BLOCK, /* a flat colour with a thick edge */
    MATTER_SQUARES /* the same, in large pixels */
};

/* How the background changes. */
enum passage
{
    PASSAGE_FADE,
    PASSAGE_WIPE,
    PASSAGE_SQUARES
};

struct theme
{
    const char* id;
    const char* name;      /* a text (i18n/) */
    int title, strong, body; /* the styles of app/font.h */
    int dark;              /* light letters on something dark */
    enum matter matter;
    enum passage passage;
    int live;              /* its background moves by itself (app/waves.h) */
    float round;           /* the corners: 1 for those of DAY, 0 for none */
    color_t text, text2;
    color_t button, on_button; /* what one presses */
    color_t tint;          /* what is on, or goes forward */
    color_t panel;
    color_t window;        /* the same for a window, which is over other words */
    color_t line;
    color_t key, key_text; /* the controller's buttons */
    color_t good, bad;
    color_t dim;           /* over what is behind a window */
    color_t shade;         /* what cards throw */
    int shade_far;         /* and how far */
    color_t edge;          /* the line along a picture */
    int edge_w;
    uint8_t lamp[3];       /* the controller's light */
};

extern const struct theme themes[THEME_COUNT];
/* The one in use. */
extern struct theme theme;
void theme_use(int id);
int theme_used(void);
/* The one of that id, or the first one. */
int theme_find(const char* id);

/* c with its alpha scaled by a, 0 to 255. */
color_t faded(color_t c, int a);

#endif
