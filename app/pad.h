#ifndef HALAL_PAD_H
#define HALAL_PAD_H

#include "input.h"

/* The controller of the user who launched the app. circle: the console
   confirms with the circle. 0, or a negative error code. */
int pad_init(int circle);

/* Reads it once into in: what was pressed since the last call, with the
   directions and the shoulder buttons repeating while they are held, the
   sticks, the finger on the touch pad. dt and now are the caller's. */
void pad_read(struct input* in, long long now);

/* The colour of its light, 0 to 255 each. */
void pad_light(int r, int g, int b);

#endif
