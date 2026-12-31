#include "maker.h"

#include <math.h>
#include <smmintrin.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "input.h" /* the size of the screen */
#include "paint.h"

#define SOFT_W 240
#define SOFT_H 135
#define QUICK_W 440 /* the widest card that is made at once */

static uint32_t* pixels(int w, int h)
{
    return malloc((size_t)w * (size_t)h * 4);
}

static int new_sprite(struct sprite* s, int w, int h, int opaque)
{
    *s = (struct sprite){w, h, opaque, pixels(w, h), NULL};
    return s->px ? 0 : -1;
}

/* ------------------------------------------------------------------ */
/* Another size, sharp                                                 */

struct weights
{
    int first, n;
    float w[16];
};

/* Keys' cubic, as wide as what it brings together. */
static float cubic(float x)
{
    x = fabsf(x);
    return x < 1 ? (1.5f * x - 2.5f) * x * x + 1 : x < 2 ? ((-0.5f * x + 2.5f) * x - 4) * x + 2 : 0;
}

/* What each of n pixels takes of a line of which span pixels are shown,
   from the pixel at. */
static struct weights* weigh(int n, float at, float span)
{
    struct weights* all = malloc((size_t)n * sizeof(*all));
    float step = span / (float)n, wide = step > 1 ? step : 1;
    wide = wide > 3.6f ? 3.6f : wide; /* 16 of them at most */
    for(int i = 0; all && i < n; i++)
    {
        struct weights* k = &all[i];
        float centre = at + ((float)i + 0.5f) * step - 0.5f, sum = 0;
        k->first = (int)ceilf(centre - 2 * wide);
        k->n = (int)floorf(centre + 2 * wide) - k->first + 1;
        k->n = k->n > 16 ? 16 : k->n;
        for(int j = 0; j < k->n; j++)
            sum += k->w[j] = cubic(((float)(k->first + j) - centre) / wide);
        for(int j = 0; j < k->n; j++)
            k->w[j] /= sum;
    }
    return all;
}

static uint32_t pack(const float v[4])
{
    uint32_t out = 0;
    for(int k = 0; k < 4; k++)
    {
        int b = (int)(v[k] + 0.5f);
        out |= (uint32_t)(b < 0 ? 0 : b > 255 ? 255 : b) << (8 * k);
    }
    return out;
}

/* The four parts of a pixel, and back. */
static inline __m128 parts_of(uint32_t p)
{
    return _mm_cvtepi32_ps(_mm_cvtepu8_epi32(_mm_cvtsi32_si128((int)p)));
}

static inline uint32_t pixel_of(__m128 v)
{
    __m128i n = _mm_cvttps_epi32(_mm_add_ps(v, _mm_set1_ps(0.5f)));
    n = _mm_packs_epi32(n, n);
    return (uint32_t)_mm_cvtsi128_si32(_mm_packus_epi16(n, n));
}

static void resize_row(const uint32_t* from, int most, const struct weights* across, uint32_t* to, int w)
{
    for(int x = 0; x < w; x++)
    {
        const struct weights* k = &across[x];
        __m128 sum = _mm_setzero_ps();
        for(int j = 0; j < k->n; j++)
        {
            int at = k->first + j;
            sum = _mm_add_ps(sum, _mm_mul_ps(_mm_set1_ps(k->w[j]), parts_of(from[at < 0 ? 0 : at >= most ? most - 1 : at])));
        }
        to[x] = pixel_of(sum);
    }
}

/* A row of the smaller image, from those of rows it takes: line holds its
   sums. */
static void gather_rows(const struct sprite* rows, const struct weights* k, __m128* line, uint32_t* to)
{
    for(int x = 0; x < rows->w; x++)
        line[x] = _mm_setzero_ps();
    for(int j = 0; j < k->n; j++)
    {
        int at = k->first + j;
        const uint32_t* from = rows->px + (size_t)(at < 0 ? 0 : at >= rows->h ? rows->h - 1 : at) * (size_t)rows->w;
        __m128 weight = _mm_set1_ps(k->w[j]);
        for(int x = 0; x < rows->w; x++)
            line[x] = _mm_add_ps(line[x], _mm_mul_ps(weight, parts_of(from[x])));
    }
    for(int x = 0; x < rows->w; x++)
        to[x] = pixel_of(line[x]);
}

/* The part of s that has the shape of w by h, from its middle, in that
   size. */
static int resize(const struct sprite* full, int w, int h, struct sprite* out)
{
    /* The half that is nearest: the weights stay few. */
    const struct sprite* s = full;
    while(s->half && s->half->w >= w * 2 && s->half->h >= h * 2)
        s = s->half;
    float scale = fmaxf((float)w / (float)s->w, (float)h / (float)s->h), span_w = (float)w / scale, span_h = (float)h / scale;
    struct weights *across = weigh(w, ((float)s->w - span_w) / 2, span_w), *down = weigh(h, ((float)s->h - span_h) / 2, span_h);
    struct sprite rows = {0};
    __m128 line[SCREEN_W];
    int rc = w <= SCREEN_W && across && down && new_sprite(&rows, w, s->h, 1) == 0 && new_sprite(out, w, h, s->opaque) == 0 ? 0 : -1;
    for(int y = 0; rc == 0 && y < s->h; y++)
        resize_row(s->px + (size_t)y * (size_t)s->w, s->w, across, rows.px + (size_t)y * (size_t)w, w);
    for(int y = 0; rc == 0 && y < h; y++)
        gather_rows(&rows, &down[y], line, out->px + (size_t)y * (size_t)w);
    free(across);
    free(down);
    sprite_free(&rows);
    return rc;
}

/* ------------------------------------------------------------------ */
/* Cards                                                               */

#define REACH 1.4f /* the shade falls a little lower than the card */

int card_margin(const struct card* k)
{
    return (int)((float)k->shade * REACH + 0.5f);
}

static float smooth(float t)
{
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return t * t * (3 - 2 * t);
}

/* How far that point is out of a rounded box, less than 0 inside. */
static float outside(float px, float py, float w, float h, float r)
{
    float qx = fabsf(px - w / 2) - (w / 2 - r), qy = fabsf(py - h / 2) - (h / 2 - r);
    float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0, in = qx > qy ? qx : qy;
    return sqrtf(ox * ox + oy * oy) + (in < 0 ? in : 0) - r;
}

static uint32_t premultiplied(color_t col, float alpha)
{
    float a = (float)(col >> 24) * alpha;
    float v[4] = {(float)(col & 255) * a / 255, (float)(col >> 8 & 255) * a / 255, (float)(col >> 16 & 255) * a / 255, a};
    return pack(v);
}

/* Two shades: a wide one that falls lower, and a thin one under the edge. */
static float shade_at(const struct card* k, float x, float y)
{
    if(!k->shade)
        return 0;
    float s = (float)k->shade, r = k->r + s * 0.35f;
    float far = outside(x, y - s * 0.36f, (float)k->w, (float)k->h, r), near = outside(x, y - s * 0.06f, (float)k->w, (float)k->h, k->r);
    float a = 1 - smooth((far + s) / (2 * s)), b = 1 - smooth((near + s * 0.18f) / (s * 0.36f));
    return a * 0.72f + b * 0.28f * (1 - a * 0.72f);
}

/* The whole of a square image in the middle of a wider card, its sides
   drawn out to the ends. */
static int draw_out(const struct sprite* image, int w, int h, struct sprite* out)
{
    struct sprite s = {0};
    int rc = resize(image, h, h, &s) == 0 && new_sprite(out, w, h, 1) == 0 ? 0 : -1;
    for(int y = 0; rc == 0 && y < h; y++)
        for(int x = 0; x < w; x++)
        {
            int at = x - (w - h) / 2;
            out->px[(size_t)y * (size_t)w + (size_t)x] = s.px[(size_t)y * (size_t)h + (size_t)(at < 1 ? 1 : at > h - 2 ? h - 2 : at)] | 0xff000000u;
        }
    sprite_free(&s);
    return rc;
}

/* A pixel of a card, x and y from its corner: its shade, its edge, its
   image s. */
static uint32_t card_pixel(const struct card* k, const struct sprite* s, int x, int y)
{
    float px = (float)x + 0.5f, py = (float)y + 0.5f, d = outside(px, py, (float)k->w, (float)k->h, k->r), cover = 0.5f - d;
    uint32_t p = d > -0.5f && k->shade ? premultiplied(k->shade_col, shade_at(k, px, py)) : 0;
    if(cover <= 0)
        return p;
    int sx = x < 0 ? 0 : x >= k->w ? k->w - 1 : x, sy = y < 0 ? 0 : y >= k->h ? k->h - 1 : y;
    uint32_t q = s->px[(size_t)sy * (size_t)k->w + (size_t)sx];
    if(k->line_w && d > -(float)k->line_w - 0.5f)
    {
        float on = d + (float)k->line_w + 0.5f;
        q = sprite_mix(q, k->line | 0xff000000u, (unsigned)((float)(k->line >> 24) / 255 * (on > 1 ? 1 : on) * 256));
    }
    return sprite_mix(p, q | (s->opaque ? 0xff000000u : 0), (unsigned)((cover > 1 ? 1 : cover) * 256));
}

static int make_card(const struct card* k, const struct sprite* image, struct sprite* out)
{
    struct sprite s = {0};
    int m = card_margin(k), w = k->w + 2 * m, h = k->h + 2 * m;
    if((k->whole ? draw_out : resize)(image, k->w, k->h, &s) != 0 || new_sprite(out, w, h, 0) != 0)
    {
        sprite_free(&s);
        return -1;
    }
    /* Far enough from its edge there is only the image. */
    int in = (int)ceilf(k->r) + k->line_w + 2, rim = k->line_w + 2;
    for(int y = -m; y < k->h + m; y++)
    {
        uint32_t* row = out->px + (size_t)(y + m) * (size_t)w + m;
        int side = y >= in && y < k->h - in ? rim : in, plain = s.opaque && y >= rim && y < k->h - rim && k->w > 2 * side;
        int stop = plain ? side : k->w + m;
        for(int x = -m; x < stop; x++)
            row[x] = card_pixel(k, &s, x, y);
        if(!plain)
            continue;
        const uint32_t* from = s.px + (size_t)y * (size_t)k->w;
        for(int x = side; x < k->w - side; x++)
            row[x] = from[x] | 0xff000000u;
        for(int x = k->w - side; x < k->w + m; x++)
            row[x] = card_pixel(k, &s, x, y);
    }
    sprite_free(&s);
    return 0;
}

/* Each of its pixels made size by size. */
static int enlarge(const struct sprite* s, int size, struct sprite* out)
{
    if(new_sprite(out, s->w * size, s->h * size, 1) != 0)
        return -1;
    for(int y = 0; y < out->h; y++)
        for(int x = 0; x < out->w; x++)
            out->px[(size_t)y * (size_t)out->w + (size_t)x] = s->px[(size_t)(y / size) * (size_t)s->w + (size_t)(x / size)] | 0xff000000u;
    return 0;
}

/* ------------------------------------------------------------------ */
/* Backgrounds                                                         */

static color_t with_alpha(color_t c, int a)
{
    return (c & 0xffffff) | (uint32_t)a << 24;
}

static void draw_day(struct canvas* c, color_t col)
{
    paint_down(c, 0, 0, c->w, c->h, RGB(0xff, 0xff, 0xff), RGB(0xee, 0xf0, 0xf4));
    paint_glow(c, 1420, 420, 1150, 900, with_alpha(col, 74));
    paint_glow(c, 120, 1180, 900, 620, with_alpha(col, 34));
}

/* A screen in the dark, and the light it throws on the wall around it. */
#define HALO 420 /* how far that goes */

static void draw_halo(struct canvas* c, const struct sprite* light, color_t dark)
{
    uint32_t line[SCREEN_W];
    int64_t step = ((int64_t)light->w << 16) / SCREEN_W;
    for(int y = 0; y < c->h; y++)
    {
        uint32_t* row = c->px + (size_t)y * (size_t)c->stride;
        float dy = y < FILM_Y ? (float)(FILM_Y - y) : y > FILM_Y + FILM_H ? (float)(y - FILM_Y - FILM_H) : 0;
        sprite_row(light, step / 2, step, (((int64_t)light->h << 16) / c->h) * y, SCREEN_W, line);
        for(int x = 0; x < c->w; x++)
        {
            float dx = x < FILM_X ? (float)(FILM_X - x) : x > FILM_X + FILM_W ? (float)(x - FILM_X - FILM_W) : 0;
            float t = 1 - sqrtf(dx * dx + dy * dy) / HALO;
            /* A little grain: no steps in the dark. */
            float a = t > 0 ? t * t * (3 - 2 * t) * 150 + (float)((x * 7 + y * 13 + (x ^ y)) % 5) * 0.4f : 0;
            row[x] = sprite_mix(dark, line[x], (unsigned)a) | 0xff000000u;
        }
    }
}

static color_t scaled(color_t c, float k)
{
    unsigned out = 0xff;
    for(int shift = 16; shift >= 0; shift -= 8)
    {
        float v = (float)(c >> shift & 255) * k;
        out = out << 8 | (unsigned)(v > 255 ? 255 : v);
    }
    return out;
}

static void draw_depth(struct canvas* c, color_t col)
{
    float k = col >> 24 < 255 ? .60f : 1;
    int middle = c->h * 55 / 100;
    paint_down(c, 0, 0, c->w, middle, scaled(col, k), scaled(col, k * .66f));
    paint_down(c, 0, middle, c->w, c->h - middle, scaled(col, k * .66f), scaled(col, k * .30f));
    paint_glow(c, 960, 330, 1180, 640, with_alpha(scaled(col, 1.35f), (int)(150 * k)));
}

static int shrunk(const struct sprite* image, int w, int h, struct sprite* out)
{
    int rc = resize(image, w, h, out);
    out->opaque = 1;
    return rc;
}

static int draw_cinema(struct canvas* c, const struct sprite* image, color_t col)
{
    const color_t dark = RGB(6, 7, 9);
    struct sprite film = {0}, light = {0};
    canvas_clear(c, dark);
    if(!image)
    {
        paint_glow(c, 1500, 160, 1500, 1000, with_alpha(col, 62));
        return 0;
    }
    int rc = shrunk(image, FILM_W, FILM_H, &film);
    rc = rc ? rc : shrunk(image, SOFT_W, SOFT_H, &light);
    rc = rc ? rc : paint_blur(&light, 20);
    if(rc == 0)
    {
        draw_halo(c, &light, dark);
        sprite_card(c, &film, FILM_X, FILM_Y, FILM_W, FILM_H, 10, 256);
    }
    sprite_free(&film);
    sprite_free(&light);
    return rc;
}

static void draw_paper(struct canvas* c)
{
    canvas_clear(c, RGB(0xf4, 0xef, 0xe4));
    /* Its fibres: a little lighter or darker from a point to the next. */
    uint32_t seed = 7;
    for(int y = 0; y < c->h; y++)
        for(int x = 0; x < c->w; x++)
        {
            seed = seed * 1664525u + 1013904223u;
            int d = (int)(seed >> 29) - (int)(seed >> 26 & 7), v = d > 3 ? 2 : d < -3 ? -3 : d > 1 ? 1 : d < -1 ? -1 : 0;
            uint32_t* p = &c->px[(size_t)y * (size_t)c->stride + (size_t)x];
            *p = (uint32_t)((int)*p + v * 0x010101);
        }
}

/* sRGB and light. */
static float light_of(int v)
{
    float s = (float)v / 255;
    return s <= 0.04045f ? s / 12.92f : powf((s + 0.055f) / 1.055f, 2.4f);
}

static void mean_light(const struct sprite* s, float part[3][3])
{
    memset(part, 0, 9 * sizeof(float));
    while(s->half)
        s = s->half;
    int n[3] = {0};
    for(int y = 0; y < s->h; y++)
        for(int x = 0; x < s->w; x++)
        {
            uint32_t p = s->px[(size_t)y * (size_t)s->w + (size_t)x];
            int k = x * 3 / s->w;
            n[k]++;
            for(int c = 0; c < 3; c++)
                part[k][c] += light_of((int)(p >> (16 - 8 * c) & 255));
        }
    for(int k = 0; k < 3; k++)
        for(int c = 0; c < 3; c++)
            part[k][c] /= (float)(n[k] ? n[k] : 1);
}

#define TONES 4096
#define BRIGHTEST 6.0f

/* What the lamps give, and what each third of the television adds, as
   tools/art/room.py wrote them: the 2.4th root of the light, 4 at most for
   the lamps and 1 for the others. */
static int light_room(struct canvas* c, const struct sprite layer[4], float part[3][3])
{
    float given[4][3][256]; /* by each of them, for each colour: the place in tone */
    uint8_t* tone = malloc(TONES);
    if(!tone)
        return -1;
    for(int i = 0; i < 256; i++)
    {
        float value = powf((float)i / 255, 2.4f) * (TONES / BRIGHTEST);
        for(int k = 0; k < 3; k++)
        {
            given[0][k][i] = 4 * value;
            for(int j = 0; j < 3; j++)
                given[j + 1][k][i] = value * part[j][k];
        }
    }
    for(int i = 0; i < TONES; i++)
    {
        float s = BRIGHTEST * (float)i / TONES;
        s = s * (2.51f * s + 0.03f) / (s * (2.43f * s + 0.59f) + 0.14f);
        s = s > 1 ? 1 : s;
        s = s <= 0.0031308f ? s * 12.92f : 1.055f * powf(s, 1 / 2.4f) - 0.055f;
        tone[i] = (uint8_t)(s * 255 + 0.5f);
    }
    for(int y = 0; y < c->h; y++)
    {
        uint32_t thirds[3][SCREEN_W], *row = c->px + (size_t)y * (size_t)c->stride;
        const uint32_t* lamps = layer[0].px + (size_t)y * (size_t)layer[0].w;
        for(int j = 0; j < 3; j++)
        {
            int64_t across = ((int64_t)layer[j + 1].w << 16) / c->w, down = ((int64_t)layer[j + 1].h << 16) / c->h;
            sprite_row(&layer[j + 1], across / 2 - 32768, across, down * y + down / 2 - 32768, c->w, thirds[j]);
        }
        for(int x = 0; x < c->w; x++)
        {
            uint32_t out = 0xff000000u;
            for(int k = 0; k < 3; k++)
            {
                int shift = 16 - 8 * k;
                float s = given[0][k][lamps[x] >> shift & 255] + given[1][k][thirds[0][x] >> shift & 255] + given[2][k][thirds[1][x] >> shift & 255] +
                          given[3][k][thirds[2][x] >> shift & 255];
                int at = (int)s;
                out |= (uint32_t)tone[at >= TONES ? TONES - 1 : at] << shift;
            }
            row[x] = out;
        }
    }
    free(tone);
    return 0;
}

static int draw_room(struct canvas* c, const struct sprite* image, maker_load load)
{
    static const char* const names[4] = {"room-lamps.webp", "room-left.webp", "room-middle.webp", "room-right.webp"};
    struct sprite layer[4] = {{0}}, shown = {0};
    float part[3][3] = {{0}};
    int rc = 0;
    for(int i = 0; i < 4 && rc == 0; i++)
        rc = load(names[i], &layer[i]) == 1 && layer[i].w >= 2 && (i || (layer[i].w == c->w && layer[i].h == c->h)) ? 0 : -1;
    if(image)
        mean_light(image, part);
    rc = rc ? rc : light_room(c, layer, part);
    if(rc == 0)
        paint_down(c, 0, 0, SCREEN_W, 210, RGBA(14, 9, 6, 200), RGBA(14, 9, 6, 0)); /* the names of the views go there */
    if(rc == 0 && image && resize(image, ROOM_TV_W, ROOM_TV_H, &shown) == 0)
    {
        shown.opaque = 1;
        paint_sprite(c, &shown, ROOM_TV_X, ROOM_TV_Y, 256);
    }
    sprite_free(&shown);
    for(int i = 0; i < 4; i++)
        sprite_free(&layer[i]);
    return rc;
}

static int make_plate(int kind, color_t col, const char* name, struct sprite* out, maker_load load)
{
    struct sprite image = {0};
    int rc = name[0] ? load(name, &image) : -1;
    if(rc == 0)
        return 0; /* on its way */
    const struct sprite* seen = rc == 1 ? &image : NULL;
    if(kind == PLATE_BLOCKS)
        rc = seen ? enlarge(seen, SCREEN_W / seen->w, out) : -1;
    else if((rc = new_sprite(out, SCREEN_W, SCREEN_H, 1)) == 0)
    {
        struct canvas c = paint_canvas(out);
        switch(kind)
        {
        case PLATE_DAY: draw_day(&c, col); break;
        case PLATE_CINEMA: rc = draw_cinema(&c, seen, col); break;
        case PLATE_ROOM: rc = draw_room(&c, seen, load); break;
        case PLATE_PAPER: draw_paper(&c); break;
        case PLATE_WAVES: draw_depth(&c, col); break;
        case PLATE_ART:
            if(!seen || seen->w != SCREEN_W || seen->h != SCREEN_H)
                rc = -1;
            else
                memcpy(out->px, seen->px, (size_t)SCREEN_W * SCREEN_H * 4);
            break;
        default: canvas_clear(&c, col); break;
        }
    }
    sprite_free(&image);
    return rc == 0 ? 1 : -1;
}

static int make_soft(const char* recipe, struct sprite* out, maker_load load)
{
    struct sprite whole = {0};
    int rc = maker_make(recipe, &whole, load);
    if(rc != 1)
        return rc;
    /* Halves first: nothing of the large image is skipped. */
    struct sprite at = whole;
    while(rc == 1 && at.w >= SOFT_W * 2)
    {
        struct sprite half = {0};
        rc = new_sprite(&half, at.w / 2, at.h / 2, 1) == 0 ? 1 : -1;
        for(int y = 0; rc == 1 && y < half.h; y++)
            for(int x = 0; x < half.w; x++)
            {
                const uint32_t* p = at.px + (size_t)(2 * y) * (size_t)at.w + 2 * x;
                half.px[(size_t)y * (size_t)half.w + (size_t)x] = sprite_mix(sprite_mix(p[0], p[1], 128), sprite_mix(p[at.w], p[at.w + 1], 128), 128);
            }
        sprite_free(&at);
        at = half;
    }
    rc = rc == 1 && resize(&at, SOFT_W, SOFT_H, out) == 0 && paint_blur(out, 5) == 0 ? 1 : -1;
    out->opaque = 1;
    sprite_free(&at);
    return rc;
}

static int make_calm(color_t veil, const char* recipe, struct sprite* out, maker_load load)
{
    struct sprite soft = {0};
    int rc = make_soft(recipe, &soft, load);
    if(rc == 1 && (rc = new_sprite(out, SCREEN_W, SCREEN_H, 1) == 0 ? 1 : -1) == 1)
    {
        struct canvas c = paint_canvas(out);
        sprite_draw(&c, &soft, 0, 0, SCREEN_W, SCREEN_H, 256);
        paint_down(&c, 0, 0, SCREEN_W, SCREEN_H, veil, veil);
    }
    sprite_free(&soft);
    return rc;
}

/* ------------------------------------------------------------------ */
/* The names                                                           */

static const char kCard[] = "=card ", kPlate[] = "=plate ", kSoft[] = "=soft ", kCalm[] = "=calm ";

void recipe_card(char out[RECIPE_MOST], const struct card* k, const char* image)
{
    snprintf(out, RECIPE_MOST, "%s%d %d %d %d %08x %d %08x %d %s", kCard, k->w, k->h, (int)k->r, k->shade, k->shade_col, k->line_w, k->line, k->whole != 0, image);
}

void recipe_plate(char out[RECIPE_MOST], enum plate p, const char* image, color_t color)
{
    snprintf(out, RECIPE_MOST, "%s%d %08x %s", kPlate, (int)p, color, image ? image : "");
}

/* recipe may be out itself. */
static void before(char out[RECIPE_MOST], const char* head, const char* recipe)
{
    char all[RECIPE_MOST];
    snprintf(all, sizeof(all), "%s%s", head, recipe);
    memcpy(out, all, sizeof(all));
}

void recipe_calm(char out[RECIPE_MOST], const char* recipe, color_t veil)
{
    char head[32];
    snprintf(head, sizeof(head), "%s%08x ", kCalm, veil);
    before(out, head, recipe);
}

void recipe_soft(char out[RECIPE_MOST], const char* recipe)
{
    before(out, kSoft, recipe);
}

int maker_knows(const char* name)
{
    return name[0] == '=';
}

static int starts(const char* s, const char* with)
{
    return strncmp(s, with, strlen(with)) == 0;
}

int maker_quick(const char* name)
{
    int w = 0;
    return starts(name, kCard) && sscanf(name + strlen(kCard), "%d", &w) == 1 && w <= QUICK_W;
}

/* The card of an image, which has to come first. */
static int make_card_of(const char* recipe, struct sprite* out, maker_load load)
{
    struct card k = {0};
    int r = 0, used = 0;
    struct sprite image = {0};
    if(sscanf(recipe, "%d %d %d %d %x %d %x %d %n", &k.w, &k.h, &r, &k.shade, &k.shade_col, &k.line_w, &k.line, &k.whole, &used) != 8 || k.w < 1 || k.h < 1 ||
       k.w > SCREEN_W || k.h > SCREEN_H)
        return -1;
    k.r = (float)r;
    int rc = load(recipe + used, &image);
    if(rc == 1)
        rc = make_card(&k, &image, out) == 0 ? 1 : -1;
    sprite_free(&image);
    return rc;
}

int maker_make(const char* recipe, struct sprite* out, maker_load load)
{
    int kind = 0, used = 0, rc = -1;
    color_t col = 0;
    memset(out, 0, sizeof(*out));
    if(starts(recipe, kCard))
        rc = make_card_of(recipe + strlen(kCard), out, load);
    else if(starts(recipe, kSoft))
        rc = make_soft(recipe + strlen(kSoft), out, load);
    else if(starts(recipe, kCalm) && sscanf(recipe + strlen(kCalm), "%x %n", &col, &used) == 1)
        rc = make_calm(col, recipe + strlen(kCalm) + used, out, load);
    else if(starts(recipe, kPlate) && sscanf(recipe + strlen(kPlate), "%d %x %n", &kind, &col, &used) == 2)
        rc = make_plate(kind, col, recipe + strlen(kPlate) + used, out, load);
    if(rc != 1)
        sprite_free(out);
    return rc;
}
