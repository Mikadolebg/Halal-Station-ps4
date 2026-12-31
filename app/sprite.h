#ifndef HALAL_SPRITE_H
#define HALAL_SPRITE_H

#include <stddef.h>
#include <stdint.h>

#include "canvas.h"

/* An image, with its transparency. */
struct sprite
{
    int w, h;
    int opaque;
    uint32_t* px;  /* 0xAARRGGBB, the colours multiplied by the alpha */
    struct sprite* half; /* the same, half as large, down to 64 pixels: what
                            is drawn small is taken from there */
};

/* Unpacks a WebP file: 0, or -1. small: its halves are made too. */
int sprite_read(struct sprite* s, const uint8_t* data, size_t len, int small);
void sprite_free(struct sprite* s);

/* Draws it in that box. alpha 0 to 256. */
void sprite_draw(struct canvas* c, const struct sprite* s, float x, float y, float w, float h, int alpha);
/* Its shape alone, in one colour. */
void sprite_tint(struct canvas* c, const struct sprite* s, float x, float y, float w, float h, color_t col);

/* The part of it that has the shape of the box, from its top, as a card
   with round corners. */
void sprite_card(struct canvas* c, const struct sprite* s, float x, float y, float w, float h, float r, int alpha);

/* The image that is best to draw w pixels of it wide. */
const struct sprite* sprite_for(const struct sprite* s, float w);

/* From a colour to another, all four of their parts: a in 256ths. */
static inline uint32_t sprite_mix(uint32_t to, uint32_t from, unsigned a)
{
    unsigned b = 256 - a;
    uint32_t rb = (((from & 0xff00ff) * a + (to & 0xff00ff) * b) >> 8) & 0xff00ff;
    uint32_t ag = ((from >> 8) & 0xff00ff) * a + ((to >> 8) & 0xff00ff) * b;
    return rb | (ag & 0xff00ff00);
}

/* n pixels of the row v of the image, from u on, one step apart: in 65536ths
   of a pixel, from the middle of the first one. Between its pixels, the
   colour is mixed from the four around. */
void sprite_row(const struct sprite* s, int64_t u, int64_t step, int64_t v, int n, uint32_t* out);

/* A pixel with its colours multiplied, over what is there. */
static inline uint32_t sprite_over(uint32_t to, uint32_t p)
{
    unsigned rest = 256 - ((p >> 24) + (p >> 31));
    uint32_t rb = ((to & 0xff00ff) * rest >> 8) & 0xff00ff, g = ((to & 0x00ff00) * rest >> 8) & 0x00ff00;
    return 0xff000000u | (rb + g + (p & 0xffffff));
}

#endif
