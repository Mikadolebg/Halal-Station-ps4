#ifndef HALAL_PAINT_H
#define HALAL_PAINT_H

#include "canvas.h"
#include "sprite.h"

/* The large strokes of the screen: whole images over others, light that
   fades, shade, glass. They are what a frame costs: each works four pixels
   at a time, on all the threads of app/crew.h. */

/* All of from, on canvases of the same size. */
void paint_copy(struct canvas* to, const struct canvas* from);
/* From a to b, t 0 to 256. to may be either of them. */
void paint_mix(struct canvas* to, const struct canvas* a, const struct canvas* b, int t);
/* b takes the place of a behind an edge that crosses the screen, t 0 to 1. */
void paint_wipe(struct canvas* to, const struct canvas* a, const struct canvas* b, float t);
/* The same, by squares of that many pixels, in no order. */
void paint_dissolve(struct canvas* to, const struct canvas* a, const struct canvas* b, float t, int square);
/* And behind an edge of such squares, from the right (side 1) or from the
   left (-1). */
void paint_sweep(struct canvas* to, const struct canvas* a, const struct canvas* b, float t, int square, int side);

/* An image as it is, pixel for pixel: alpha 0 to 256. */
void paint_sprite(struct canvas* c, const struct sprite* s, int x, int y, int alpha);
/* The image seen as a canvas. */
struct canvas paint_canvas(const struct sprite* s);
/* A part of a canvas, where what is drawn stays: x and y are its own then. */
struct canvas paint_part(const struct canvas* c, int x, int y, int w, int h);

/* The shade a rounded box throws, soft over size pixels; not under the box
   itself. */
void paint_shadow(struct canvas* c, float x, float y, float w, float h, float r, float size, color_t col);
/* From one colour to the other, each with its alpha: down, or across. The
   steps between them do not show (a grain hides them). */
void paint_down(struct canvas* c, int x, int y, int w, int h, color_t top, color_t foot);
void paint_across(struct canvas* c, int x, int y, int w, int h, color_t left, color_t right);
/* A light, strongest in the middle. */
void paint_glow(struct canvas* c, float cx, float cy, float rx, float ry, color_t col);
/* A sheet of glass over soft, which is all of what is behind, blurred, one
   eighth as large: tint is laid over, light runs along its edge. */
void paint_glass(struct canvas* c, const struct sprite* soft, float x, float y, float w, float h, float r, color_t tint, int alpha);
/* s, blurred: made to be a few hundred pixels wide. radius in its pixels. */
int paint_blur(struct sprite* s, int radius);

#endif
