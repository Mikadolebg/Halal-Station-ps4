#include "plates.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bulk.h"
#include "gallery.h"
#include "input.h"
#include "maker.h"
#include "paint.h"
#include "sprite.h"
#include "waves.h"

#define SQUARE 24 /* pixels of those that change one by one: four large ones */

static struct
{
    struct canvas place, was; /* what is there, and what it comes from */
    char shown[RECIPE_MOST], next[RECIPE_MOST];
    enum passage passage;
    float seconds, mixed; /* mixed: 0 to 1, of next */
    int on_its_way;       /* next is not all there */
    int stale;            /* place is to be drawn again */
    struct sprite soft;   /* what is there, blurred, while it changes */
    /* The waves: place with their light on it, unless they have moved since;
       and the light they go from, and to. */
    struct canvas lit;
    int moved, passed; /* passed: time has, for them */
    double flown; /* seconds */
    struct light { color_t col; float strength; } from, to;
    color_t blank;
} g;

/* The colours the waves take, one after the other on the shelf: that of the
   background, that of their light. */
static const color_t kDepths[][2] = {{RGB(0x12, 0x5c, 0xd8), RGB(0x98, 0xd2, 0xff)}, {RGB(0x0a, 0x86, 0x74), RGB(0x96, 0xff, 0xdc)},
                                     {RGB(0x6a, 0x42, 0xd2), RGB(0xd8, 0xbc, 0xff)}, {RGB(0xb8, 0x36, 0x58), RGB(0xff, 0xc0, 0xcc)}};
#define DEPTHS     (sizeof(kDepths) / sizeof(kDepths[0]))
#define CALM_ALPHA 128 /* of the colour of a background that goes behind words, */
#define CALM_LIGHT 0.38f /* and the waves there */

static struct canvas new_canvas(void)
{
    return (struct canvas){bulk_get((size_t)SCREEN_W * SCREEN_H * 4), SCREEN_W, SCREEN_H, SCREEN_W};
}

int plates_open(void)
{
    plates_close();
    g.place = new_canvas();
    g.was = new_canvas();
    g.lit = new_canvas();
    g.mixed = g.moved = g.passed = 1;
    if(!g.place.px || !g.was.px || !g.lit.px)
        return -1;
    canvas_clear(&g.place, theme.window);
    return 0;
}

void plates_close(void)
{
    bulk_free(g.place.px);
    bulk_free(g.was.px);
    bulk_free(g.lit.px);
    free(g.soft.px);
    memset(&g, 0, sizeof(g));
}

void plates_of_app(char* recipe, const char* image, color_t color, int place, int calm)
{
    /* Clear enough for black letters, and far from each other. */
    static const color_t flat[] = {RGB(0x4f, 0xc3, 0xff), RGB(0xff, 0xcf, 0x24), RGB(0xff, 0x6f, 0x4e), RGB(0x4a, 0xdc, 0x9a), RGB(0xb9, 0xa2, 0xff), RGB(0xff, 0x92, 0xc6)};
    char name[32];
    switch(theme_used())
    {
    case THEME_CINEMA: recipe_plate(recipe, PLATE_CINEMA, calm ? NULL : image, color); break;
    case THEME_ROOM:
        recipe_plate(recipe, PLATE_ROOM, image, 0);
        if(calm)
            recipe_calm(recipe, recipe, RGBA(0x12, 0x0b, 0x06, 150));
        break;
    case THEME_PAPER: recipe_plate(recipe, PLATE_PAPER, NULL, 0); break;
    case THEME_GLASS:
        snprintf(name, sizeof(name), "silk-%d.webp", place % 3);
        recipe_plate(recipe, PLATE_ART, name, 0);
        break;
    case THEME_PIXEL:
        snprintf(name, sizeof(name), "pixel-%d.webp", place % 3);
        recipe_plate(recipe, PLATE_BLOCKS, name, 0);
        break;
    case THEME_SUMMIT:
        snprintf(name, sizeof(name), "summit-%d.webp", place % 4);
        recipe_plate(recipe, PLATE_ART, name, 0);
        if(calm)
            recipe_calm(recipe, recipe, RGBA(0x08, 0x12, 0x1e, 110));
        break;
    case THEME_POSTER: recipe_plate(recipe, PLATE_FLAT, NULL, flat[(size_t)place % (sizeof(flat) / sizeof(flat[0]))]); break;
    case THEME_WAVES:
    {
        color_t depth = kDepths[(size_t)place % DEPTHS][0];
        recipe_plate(recipe, PLATE_WAVES, NULL, calm ? (depth & 0xffffff) | (color_t)CALM_ALPHA << 24 : depth);
        break;
    }
    default: recipe_plate(recipe, PLATE_DAY, NULL, color); break;
    }
}

static float smooth(float t)
{
    return t * t * (3 - 2 * t);
}

/* The light of the waves over the background of that recipe. */
static struct light light_of(const char* recipe)
{
    unsigned kind = 0, col = 0;
    struct light none = {kDepths[0][1], 0};
    if(sscanf(recipe, "=plate %u %x", &kind, &col) != 2 || kind != PLATE_WAVES)
        return none;
    for(size_t i = 0; i < DEPTHS; i++)
        if((kDepths[i][0] & 0xffffff) == (col & 0xffffff))
            return (struct light){kDepths[i][1], col >> 24 < 255 ? CALM_LIGHT : 1};
    return none;
}

static struct light light_now(void)
{
    float t = g.mixed >= 1 ? 1 : smooth(g.mixed);
    return (struct light){sprite_mix(g.from.col, g.to.col, (unsigned)(t * 256)) | 0xff000000u, g.from.strength + (g.to.strength - g.from.strength) * t};
}

void plates_want(const char* recipe, enum passage passage, float seconds)
{
    if(strcmp(recipe, g.next) == 0)
        return;
    plates_draw(); /* what is there is what the next one comes from */
    if(g.mixed >= 0.5f)
        memcpy(g.shown, g.next, sizeof(g.shown)); /* and so is its blur, or nearly */
    g.from = light_now();
    g.to = light_of(recipe);
    snprintf(g.next, sizeof(g.next), "%s", recipe);
    g.passage = passage;
    g.seconds = seconds;
    g.on_its_way = 1;
    g.mixed = 0;
}

void plates_at_once(void)
{
    g.seconds = 0;
}

void plates_expect(const char* recipe)
{
    char soft[RECIPE_MOST];
    gallery_expect(recipe);
    if(theme.matter != MATTER_GLASS)
        return;
    recipe_soft(soft, recipe);
    gallery_expect(soft);
}

/* The next one, and what glass shows of it: a pane never waits for what is
   behind it. */
static int all_there(void)
{
    char soft[RECIPE_MOST];
    recipe_soft(soft, g.next);
    int soft_there = theme.matter != MATTER_GLASS || gallery_get(soft, NULL);
    return gallery_get(g.next, NULL) && soft_there;
}

int plates_step(float dt)
{
    if(!g.on_its_way || !all_there())
        return 0;
    if(g.mixed <= 0) /* it begins, from whatever is there */
    {
        plates_draw();
        paint_copy(&g.was, &g.place);
    }
    g.mixed = g.seconds > 0 ? g.mixed + dt / g.seconds : 1;
    if(g.mixed >= 1)
    {
        g.mixed = 1;
        g.on_its_way = 0;
        memcpy(g.shown, g.next, sizeof(g.shown));
    }
    g.stale = g.moved = 1;
    return 1;
}

void plates_move(float dt)
{
    g.flown += dt;
    g.moved = g.passed = 1;
}

void plates_blank(color_t col)
{
    g.blank = col;
    g.moved = 1;
}

int plates_ready(void)
{
    return !g.on_its_way;
}

/* The picture asked for, when place does not have it yet. */
static const struct sprite* coming(void)
{
    const struct sprite* s = g.stale ? gallery_get(g.next, NULL) : NULL;
    return s && s->w == SCREEN_W && s->h == SCREEN_H ? s : NULL;
}

static void put(struct canvas* to, const struct sprite* s)
{
    struct canvas next = paint_canvas(s);
    if(g.mixed >= 1)
        paint_copy(to, &next);
    else if(g.passage == PASSAGE_WIPE)
        paint_wipe(to, &g.was, &next, smooth(g.mixed));
    else if(g.passage == PASSAGE_SQUARES)
        paint_dissolve(to, &g.was, &next, g.mixed, SQUARE);
    else
        paint_mix(to, &g.was, &next, (int)(smooth(g.mixed) * 256));
}

/* place as it is now, without the waves. */
static void bring_place(void)
{
    const struct sprite* s = coming();
    if(!s)
        return;
    put(&g.place, s);
    g.stale = 0;
}

static void flow(void)
{
    if(g.passed)
        waves_move(g.flown);
    g.passed = 0;
}

const struct canvas* plates_draw(void)
{
    if(g.blank)
    {
        if(g.moved)
            canvas_clear(&g.lit, g.blank);
        g.moved = 0;
        return &g.lit;
    }
    bring_place();
    if(!theme.live)
        return &g.place;
    if(g.moved)
    {
        struct light k = light_now();
        flow();
        waves_lay(&g.lit, &g.place, NULL, k.col, k.strength);
        g.moved = 0;
    }
    return &g.lit;
}

void plates_draw_under(struct canvas* to, const struct canvas* over)
{
    struct light k = light_now();
    bring_place();
    flow();
    waves_lay(to, &g.place, over, k.col, k.strength);
    g.moved = 1; /* lit is not what is shown any more */
}

void plates_draw_in(struct canvas* to)
{
    const struct sprite* s = g.mixed < 1 && !theme.live && !g.blank ? coming() : NULL;
    if(s)
        put(to, s);
    else
        paint_copy(to, plates_draw());
}

/* What is there, blurred: while it changes, a mix of the two that is made
   once for each step. */
static const struct sprite* blurred(void)
{
    char recipe[RECIPE_MOST];
    static float made = -1;
    recipe_soft(recipe, g.next);
    const struct sprite* to = gallery_get(recipe, NULL);
    if(g.mixed >= 1 || !g.shown[0])
        return to;
    recipe_soft(recipe, g.shown);
    const struct sprite* from = gallery_get(recipe, NULL);
    if(!from || !to || g.mixed <= 0)
        return from ? from : to;
    if(!g.soft.px || g.soft.w != to->w || g.soft.h != to->h)
    {
        free(g.soft.px);
        g.soft = (struct sprite){to->w, to->h, 1, malloc((size_t)to->w * (size_t)to->h * 4), NULL};
        made = -1;
    }
    if(!g.soft.px || from->w != to->w || from->h != to->h)
        return to;
    struct canvas out = paint_canvas(&g.soft), a = paint_canvas(from), b = paint_canvas(to);
    if(made != g.mixed)
        paint_mix(&out, &a, &b, (int)(smooth(g.mixed) * 256));
    made = g.mixed;
    return &g.soft;
}

void plates_glass(struct canvas* c, float x, float y, float w, float h, float r, color_t tint, int alpha)
{
    const struct sprite* soft = blurred();
    if(soft)
        paint_glass(c, soft, x, y, w, h, r, tint, alpha);
    else
        canvas_round_rect(c, x, y, w, h, r, faded(tint, alpha));
}
