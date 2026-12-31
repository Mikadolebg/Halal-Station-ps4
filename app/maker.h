#ifndef HALAL_MAKER_H
#define HALAL_MAKER_H

#include <stddef.h>

#include "canvas.h"
#include "sprite.h"

/* Pictures made of others: a screen of an app as a card with its shade, a
   whole background. Their names say how they are made, so that
   app/gallery.h keeps them as it keeps the others, and makes them on its
   own thread: what is slow is done once, ahead, and a frame only lays them
   down, pixel for pixel. */

#define RECIPE_MOST 192

/* An image as a card. */
struct card
{
    int w, h;
    float r;
    int shade;         /* how far its shade reaches: 0 for none */
    color_t shade_col;
    int line_w;        /* a line along its edge, inside */
    color_t line;
    int whole;         /* of a square image: none of it is cut, its sides are drawn out */
};

/* How much larger than the card its picture is, on each side. */
int card_margin(const struct card* k);
void recipe_card(char out[RECIPE_MOST], const struct card* k, const char* image);

/* The backgrounds. image or color: what they are about. */
enum plate
{
    PLATE_DAY,    /* white, with a light of that colour */
    PLATE_CINEMA, /* the image, that goes into the dark */
    PLATE_ROOM,   /* a living room, lit by the image on its television */
    PLATE_PAPER,
    PLATE_FLAT,   /* the colour, and nothing else */
    PLATE_ART,    /* an image of the app's own (art/) */
    PLATE_BLOCKS, /* the same, small, its pixels made large */
    PLATE_WAVES   /* what the waves of app/waves.h are laid on: of that colour at its top; less than
                     opaque, it is a darker one */
};
void recipe_plate(char out[RECIPE_MOST], enum plate p, const char* image, color_t color);
/* The same background far out of focus, under a veil of that colour. */
void recipe_calm(char out[RECIPE_MOST], const char* recipe, color_t veil);
/* The same, small and blurred: what glass shows (paint_glass()). */
void recipe_soft(char out[RECIPE_MOST], const char* recipe);

/* Where the television of PLATE_ROOM is. */
#define ROOM_TV_X 460
#define ROOM_TV_Y 142
#define ROOM_TV_W 1000
#define ROOM_TV_H 563

/* And the screen of PLATE_CINEMA. */
#define FILM_X 724
#define FILM_Y 158
#define FILM_W 1100
#define FILM_H 619

/* load brings an image of that name: 1, 0 while it is on its way, -1 when
   there is none. */
typedef int (*maker_load)(const char* name, struct sprite* out);
/* Whether a name is one of these. */
int maker_knows(const char* name);
/* It is made in no time: an icon. */
int maker_quick(const char* name);
/* Makes it: what load says, or -1. Any thread. */
int maker_make(const char* recipe, struct sprite* out, maker_load load);

#endif
