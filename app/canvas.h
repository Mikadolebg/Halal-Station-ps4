#ifndef HALAL_CANVAS_H
#define HALAL_CANVAS_H

#include <stdint.h>

/* Drawing into a 32-bit image in ordinary memory (0xAARRGGBB pixels, the
   layout of the PS4 A8R8G8B8 framebuffer). The image is then copied to
   video memory in one pass: video memory is slow to read, so nothing is
   ever blended there. Shapes are anti-aliased by coverage. */

typedef uint32_t color_t;

#define RGB(r, g, b)      ((color_t)(0xff000000u | (uint32_t)(r) << 16 | (uint32_t)(g) << 8 | (uint32_t)(b)))
#define RGBA(r, g, b, a)  ((color_t)((uint32_t)(a) << 24 | (uint32_t)(r) << 16 | (uint32_t)(g) << 8 | (uint32_t)(b)))

struct canvas
{
    uint32_t* px;
    int w, h;
    int stride; /* pixels per row */
};

/* All of c in one colour. */
void canvas_clear(struct canvas* c, color_t col);
void canvas_rect(struct canvas* c, int x, int y, int w, int h, color_t col);
void canvas_dot(struct canvas* c, int x, int y, color_t col);
void canvas_round_rect(struct canvas* c, float x, float y, float w, float h, float r, color_t col);
void canvas_round_frame(struct canvas* c, float x, float y, float w, float h, float r, float t, color_t col);
void canvas_circle(struct canvas* c, float cx, float cy, float r, color_t col);
void canvas_ring(struct canvas* c, float cx, float cy, float r, float t, color_t col);
/* Convex polygon, n points (x, y pairs, 16 at most), any winding. */
void canvas_polygon(struct canvas* c, const float* xy, int n, color_t col);
/* A line of thickness t with square ends. */
void canvas_line(struct canvas* c, float x0, float y0, float x1, float y1, float t, color_t col);
/* An image w pixels wide and h high (stride pixels from a row to the
   next), its top left corner at (x, y), alpha 0 to 256. */
void canvas_image(struct canvas* c, const uint32_t* px, int stride, int w, int h, int x, int y, int alpha);
/* The same image drawn dw wide and dh high: between its pixels, the colour
   is mixed from the four around. */
void canvas_scaled(struct canvas* c, const uint32_t* px, int w, int h, float x, float y, float dw, float dh, int alpha);
/* Darkens (dark 0) what is there as ink on tinted paper would be, col on
   white; or lights it up (dark 1), col on black: the letters keep their
   contrast under the tint. */
void canvas_tint(struct canvas* c, float x, float y, float w, float h, float r, color_t col, int dark);
/* The shade a sheet of these bounds throws around it, size pixels wide. */
void canvas_shadow(struct canvas* c, int x, int y, int w, int h, int size, unsigned strength);
/* An 8-bit coverage mask (a glyph) tinted with col. */
void canvas_mask(struct canvas* c, int x, int y, const uint8_t* mask, int w, int h, int pitch, color_t col);

#endif
