#ifndef HALAL_APP_H
#define HALAL_APP_H

#include "canvas.h"
#include "chooser.h"
#include "detail.h"
#include "finger.h"
#include "home.h"
#include "input.h"
#include "mates.h"
#include "menu.h"
#include "notice.h"
#include "state.h"

/* All of the app but the console: what the controller does, and what the
   screen shows. */

enum view
{
    VIEW_HOME,
    VIEW_MATES,
    VIEW_THEMES,
    VIEW_MENU,
    VIEW_COUNT,
    VIEW_APP = VIEW_COUNT /* the page of an app, when it is what goes away */
};

/* From a part of the station to another: the one that was there goes away
   to a side, and the new one comes from the other. */
struct turn
{
    int from;          /* what goes away, less than 0 once it is gone */
    struct detail app; /* for VIEW_APP */
    int side;          /* 1: the new one comes from the right; -1: from the left */
    float gone, came;  /* 0 to 1 */
    float at, part;    /* where the one that goes away was, and how much of it there was */
    float held;        /* seconds: the images of the new one are waited for */
};

struct app
{
    struct state state;
    int view;
    struct turn turn;
    struct spring tab;  /* what lights the name of the view, on its way to it */
    struct home home;
    struct mates mates;
    struct chooser chooser;
    struct menu menu;
    struct detail detail;
    struct notice notice;
    struct finger_walk walk;
    const struct updates* updates;
    /* What has just been done, said at the top for a moment. */
    char toast[200];
    float toast_shown;
    long long toast_until;
    int minute;         /* the one the clock shows */
    int refreshed;
    int begun;          /* there is something to see */
    long long started;
    long long arrived;  /* when the first screen was all there */
    /* The screen as it is: when nothing moves, it is only shown again.
       layer is for what comes up over the background, and goes on past
       both sides of the screen. */
    struct canvas still, layer;
    uint32_t* layer_px;
    int moved;          /* it is not what it was */
    /* Where the background moves by itself, and nothing else does: all the
       rest, taken off it (its colours multiplied by their alpha). */
    struct canvas over;
    int flows, taken;   /* the background has moved; over is what is shown */
    long long flowed, touched; /* when it did, and when something was pressed */
    /* The screen as it was, for what takes its place: another theme, 0 to 1,
       or another view where they do not fade. */
    struct canvas old;
    float opened, waited; /* waited: seconds, for what it shows */
    float rest;         /* seconds until the theme one stops at is taken */
    int calm;           /* the background is one that goes behind words */
    uint64_t shelf;     /* what was shown of the shelf */
    uint64_t ahead;     /* what app/ahead.c draws out of sight, */
    int ahead_step;     /* and how far it is */
};

struct app_setup
{
    const char* state;           /* the file of the settings, or NULL */
    int console_lang;            /* its number */
    int carried;                 /* the packages came with this one */
    const struct updates* updates;
    const char* gave_up;         /* the version that did not start, or NULL */
    const char* stopped;         /* what the last start stopped at, or NULL: this one goes without
                                    what was chosen */
    long long now;
};

/* After shelf_open() and gallery_open(). 0, or -1 without memory. */
int app_init(struct app* a, const struct app_setup* setup);
void app_free(struct app* a);
/* A frame: 1 when the screen has changed. When it has not, what one may go
   to next is made ready. */
int app_frame(struct app* a, const struct input* in);
/* What the screen begins with is there: until then, app_draw() has little
   to show. */
int app_ready(const struct app* a);
/* c is only written to: it may be the video memory, which is slow to
   read. */
void app_draw(struct app* a, struct canvas* c);
/* Another screen took its place, or gave it back. */
void app_back(struct app* a);

/* The time the console shows, in minutes since midnight: main.c's, or the
   renders' own. */
int clock_minutes(void);

#endif
