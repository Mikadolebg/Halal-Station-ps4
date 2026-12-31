#ifndef HALAL_HINTS_H
#define HALAL_HINTS_H

#include "canvas.h"

/* The controller's buttons, drawn, and what each does now. */

enum glyph
{
    G_NONE,
    G_CROSS,
    G_CIRCLE,
    G_SQUARE,
    G_TRIANGLE,
    G_L1,
    G_R1,
    G_OPTIONS,
    G_SIDE,   /* left and right */
    G_UPRIGHT /* up and down */
};

struct hint
{
    enum glyph a;
    const char* label;
};

/* On the consoles where the circle confirms, KEY_CROSS is the circle: the
   two are drawn one for the other. */
void hints_confirm_with_circle(int yes);

int hint_glyph_width(enum glyph g, int size);
/* Draws g, size pixels high, its left edge at x, centred on cy: its width.
   A thin line, and the sign in it, of one colour. */
int hint_glyph(struct canvas* c, enum glyph g, int size, int x, int cy, color_t col);

/* Hints in a row that ends at right: those that do not fit in max_w are
   left out. */
void hints_row(struct canvas* c, const struct hint* h, int n, int right, int cy, int max_w);

#endif
