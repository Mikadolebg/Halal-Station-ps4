#ifndef HALAL_STATE_H
#define HALAL_STATE_H

/* What the app keeps from one time to the next: a line for each,
   "<name> <value>". */
struct state
{
    const char* path; /* NULL: nothing is kept */
    int lang;         /* the console's number for it, -1: the console's own */
    char theme[24];   /* its id; "" the first time */
    int calm;         /* nothing moves but what must */
    int quiet_station; /* not told of new versions: of Halal Station, */
    int quiet_apps;    /* of the apps */
    int known;         /* it was opened before: 0 the first time */
};

void state_load(struct state* s, const char* path);
/* 0, or -1. */
int state_save(const struct state* s);

#endif
