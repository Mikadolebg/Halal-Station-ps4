#ifndef HALAL_WAVES_H
#define HALAL_WAVES_H

#include "canvas.h"

/* The waves of the console: folds of silk, made of many thin lines whose
   lights add up. They are moved, then laid over a background as large as
   the screen. */

/* As they are after that many seconds. */
void waves_move(double seconds);
/* to: ground, their light in that colour on it (strength: 0 to 1), and
   over, when there is one: colours multiplied by their alpha. to is only
   written to: it may be the video memory. */
void waves_lay(struct canvas* to, const struct canvas* ground, const struct canvas* over, color_t light, float strength);

/* over, from the same picture drawn on black and on white: what of it hides
   what is behind. */
void waves_take_off(struct canvas* over, const struct canvas* on_black, const struct canvas* on_white);

#endif
