#include "cards.h"

#include <math.h>

#include "gallery.h"
#include "paint.h"

#define SAME 0.4f /* pixels: nobody sees less */

static const struct sprite* made(const struct card* k, const char* image, int* shown)
{
    char recipe[RECIPE_MOST];
    recipe_card(recipe, k, image);
    return gallery_get(recipe, shown);
}

void card_expect(const struct card* k, const char* image)
{
    char recipe[RECIPE_MOST];
    recipe_card(recipe, k, image);
    gallery_expect(recipe);
}

/* The card s, as if it were w wide. */
static void lay_as(struct canvas* c, const struct sprite* s, const struct card* k, float x, float y, float w, int alpha)
{
    int m = card_margin(k);
    float scale = w / (float)k->w;
    if(fabsf(w - (float)k->w) < SAME)
        paint_sprite(c, s, (int)floorf(x + 0.5f) - m, (int)floorf(y + 0.5f) - m, alpha);
    else if(s)
        sprite_draw(c, s, x - (float)m * scale, y - (float)m * scale, (float)s->w * scale, (float)s->h * scale, alpha);
}

void card_lay(struct canvas* c, const struct card* k, const char* image, float x, float y, int alpha)
{
    int shown;
    const struct sprite* s = made(k, image, &shown);
    lay_as(c, s, k, x, y, (float)k->w, alpha * shown >> 8);
}

void card_lay_over(struct canvas* c, const struct card* k, const char* image, float x, float y, int alpha, color_t place)
{
    int shown;
    const struct sprite* s = made(k, image, &shown);
    if(shown < 256)
        canvas_round_rect(c, x, y, (float)k->w, (float)k->h, k->r, (place & 0xffffff) | ((place >> 24) * (unsigned)alpha >> 8) << 24);
    lay_as(c, s, k, x, y, (float)k->w, alpha * shown >> 8);
}

void card_between(struct canvas* c, const struct card* small, const struct card* large, const char* image, float x, float y, float w, int alpha)
{
    int shown[2];
    const struct sprite *little = made(small, image, &shown[0]), *big = made(large, image, &shown[1]);
    int first = w <= (float)small->w + SAME; /* the one that has that size, or more */
    const struct card *k = first ? small : large, *other = first ? large : small;
    const struct sprite *s = first ? little : big, *stand_in = first ? big : little;
    int there = first ? shown[0] : shown[1];
    if(there < 256 && stand_in)
        lay_as(c, stand_in, other, x, y, w, alpha);
    lay_as(c, s, k, x, y, w, alpha * there >> 8);
}
