#ifndef HALAL_FINGER_H
#define HALAL_FINGER_H

#include "input.h"

/* The fingers on the touch pad, before the screens make something of
   them. All distances are in pixels of the screen (struct touch). */

/* Which finger counts: the first that landed, until it leaves, or until
   it rests while the other one moves: a thumb that lies on the edge of
   the pad does not take the pad from the finger that slides. */
struct finger_pick
{
    int followed, held; /* its id, while held */
    struct
    {
        struct touch rest; /* where it was before its last move */
        long long landed;  /* ms */
        long long moved;   /* when it last went away from there; 0: never */
        int here;
    } known[FINGERS];
    long long last; /* ms, the call before */
};

/* Puts the fingers into in, and the one that counts. */
void finger_pick(struct finger_pick* p, const struct touch* t, int n, long long now, struct input* in);

/* Where a finger went lately, for its speed when it leaves. */
#define TRAIL 12

struct finger_trail
{
    float at[TRAIL][2];
    long long when[TRAIL];
    int n;
};

void finger_trail_add(struct finger_trail* t, const float at[2], long long now);
/* Pixels a second over the last tenth of a second: 0 for a finger that
   stopped before it left. */
void finger_speed(const struct finger_trail* t, float speed[2]);

/* A finger that slides as arrows: in the lists, the menu, the keyboard.
   Each step begins anew from where the finger is, so that it may turn at
   any time, and a hand that does not slide quite straight stays in its
   row. */
struct finger_walk
{
    int walking, finger;
    float from[2];
    struct finger_trail trail;
};

/* Adds to in the arrows its finger makes: one every step[0] pixels
   sideways, every step[1] up or down, more of them when it goes fast, and
   sense times as many (store_sense()). */
void finger_walk(struct finger_walk* w, struct input* in, const float step[2], float sense);

/* Taps: short touches that go nowhere, and press nothing. */
struct finger_taps
{
    struct
    {
        struct touch landed; /* there, */
        long long when;      /* and then */
        int here, spoilt;    /* it went away from there, or pressed the pad */
    } known[FINGERS];
    float last[2];           /* the tap before this one, */
    long long left;          /* and when it ended, 0: there is none */
};

/* 1 when a finger has just left after the second of two taps in the same
   place, one after the other. */
int finger_tapped_twice(struct finger_taps* t, const struct input* in);

#endif
