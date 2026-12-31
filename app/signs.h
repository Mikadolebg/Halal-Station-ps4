#ifndef HALAL_SIGNS_H
#define HALAL_SIGNS_H

#include <stddef.h>
#include <stdint.h>

#include "canvas.h"

/* Capitals made of one line, of the same width everywhere, with the signs
   of the controller's buttons among them: A is a triangle, O a ring, X a
   cross. Computed here: there is no file of them. */

struct signs_glyph
{
    uint8_t* bits; /* w by h, the caller's; NULL for a space */
    int w, h;
    int left, top; /* from the pen, above the baseline */
    int advance;   /* in 64ths of a pixel */
};

/* Whether it has that letter; a small one is its capital. */
int signs_have(uint32_t cp);
/* The letter for a text px high; glow: the light around it, instead. */
void signs_draw(struct signs_glyph* out, uint32_t cp, int px, int glow);
/* Its own colour, for those that are signs; col, with its alpha, for the
   others. */
color_t signs_colour(uint32_t cp, color_t col);

#endif
