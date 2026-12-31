#ifndef HALAL_NOTICE_H
#define HALAL_NOTICE_H

#include "dialog.h"
#include "state.h"
#include "update.h"

/* What the app has to say or to ask, one thing at a time: a later version
   of Halal Station, which it then brings and starts; later versions of the
   apps; the removal of an app; what the console refused. */

/* The updates, as main.c gives them: NULL on a computer. */
struct updates
{
    struct update_status (*status)(void);
    void (*check)(int asked);
    void (*fetch)(void);
    void (*cancel)(void);
    int (*restart)(void); /* starts the version that is ready; comes back when it cannot */
};

enum notice_kind
{
    NOTICE_NONE,
    NOTICE_BACK,    /* a version was given up */
    NOTICE_STATION, /* a later version of Halal Station, all the way */
    NOTICE_LOST,    /* it is there, and the console did not start it */
    NOTICE_APPS,    /* later versions of the apps */
    NOTICE_ALL,     /* everything is to be installed? */
    NOTICE_REMOVE,  /* this app is to be removed? */
    NOTICE_REFUSED  /* it did not open */
};

struct notice
{
    struct dialog dialog;
    int kind;
    struct state* state;
    const struct updates* updates;
    char gave_up[VERSION_BYTES];
    int put_off, apps_put_off; /* until the app starts again */
    int first;                 /* it was never opened before: one looks around, and is asked nothing */
    long long restart_at;
    int app;
    unsigned code;
    uint64_t drawn;
};

void notice_init(struct notice* n, struct state* state, const struct updates* updates, const char* gave_up);
/* Looks at what there is to say. free: nothing else is going on. */
void notice_look(struct notice* n, int free, long long now);
/* Asks, or tells. */
void notice_ask(struct notice* n, int kind, int app, unsigned code, long long now);
/* 1 while a window is open: the keys are for it. */
int notice_open(const struct notice* n);
void notice_input(struct notice* n, const struct input* in);
int notice_step(struct notice* n, float dt);
void notice_draw(struct notice* n, struct canvas* c);

/* What the settings say of the version of Halal Station. */
void notice_told(const struct notice* n, char* out, size_t cap);

#endif
