#ifndef HALAL_MATES_H
#define HALAL_MATES_H

#include "canvas.h"
#include "input.h"
#include "qr.h"

/* What goes with the apps on other devices, each with the code a phone
   reads to get it. */
struct mates
{
    int chosen;
    float at;        /* the row lit, on its way to the chosen one */
    float scroll;
    float came;      /* 0 to 1: the card of the chosen one */
    int coded;       /* whose code this is */
    struct qr code;
};

void mates_init(struct mates* m);
/* The first one of that app. */
void mates_choose(struct mates* m, int app);
void mates_press(struct mates* m, const struct press* p);
int mates_step(struct mates* m, float dt, int calm);
void mates_draw(const struct mates* m, struct canvas* c);

#endif
