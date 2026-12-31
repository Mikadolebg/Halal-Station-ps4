#ifndef HALAL_DETAIL_H
#define HALAL_DETAIL_H

#include "canvas.h"
#include "home.h"
#include "input.h"

/* An app from close by: its pictures one after the other, and all that is
   said of it. Its picture comes from where it was on the screen of the
   apps, and goes back there. */
struct detail
{
    int open;        /* it is there, or coming */
    int app;
    struct box from; /* where its picture was */
    float in;        /* 0 to 1 */
    float held;      /* seconds: its picture is waited for */
    int screen;      /* the picture shown, */
    struct spring at; /* and the way to it */
    float scroll, goal; /* of the words */
    long long measured; /* what their height was measured for */
    int height;
};

enum detail_wish
{
    DETAIL_NOTHING,
    DETAIL_DEED,
    DETAIL_REMOVE,
    DETAIL_COMPANIONS
};

void detail_enter(struct detail* d, int app, int screen, struct box from);
void detail_leave(struct detail* d);
/* Another catalog is shown: the app is there now. */
void detail_moved(struct detail* d, int app);
enum detail_wish detail_press(struct detail* d, const struct press* p);
/* stick: the right one, up and down. */
int detail_step(struct detail* d, float stick, float dt, int calm);
/* Nothing of what is under it shows any more. */
int detail_covers(const struct detail* d);
/* Its words and its pictures; and the one that is on its way there. */
void detail_draw(const struct detail* d, struct canvas* c);
void detail_draw_flight(const struct detail* d, struct canvas* c);

#endif
