#ifndef HALAL_CARDS_H
#define HALAL_CARDS_H

#include "canvas.h"
#include "maker.h"

/* The cards of app/maker.h laid on the screen, so that one is always seen:
   while the picture it takes is on its way, the nearest there is stands in
   its place. */

/* That image as that card, its corner at x, y; alpha 0 to 256. */
void card_lay(struct canvas* c, const struct card* k, const char* image, float x, float y, int alpha);
/* The same, with its place shown in that colour until it comes. */
void card_lay_over(struct canvas* c, const struct card* k, const char* image, float x, float y, int alpha, color_t place);
/* A card that has two sizes, w wide on its way from one to the other. */
void card_between(struct canvas* c, const struct card* small, const struct card* large, const char* image, float x, float y, float w, int alpha);
/* It will be needed soon. */
void card_expect(const struct card* k, const char* image);

#endif
