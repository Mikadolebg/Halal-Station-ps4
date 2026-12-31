#include "paint.h"

#include <math.h>
#include <smmintrin.h>
#include <stdlib.h>
#include <string.h>

#include "crew.h"

#define ROW_MOST 2048 /* pixels of a row of the screen, and more */

static int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

/* ------------------------------------------------------------------ */
/* Four pixels                                                         */

static inline __m128i load4(const uint32_t* p)
{
    return _mm_loadu_si128((const __m128i*)p);
}

static inline void store4(uint32_t* p, __m128i v)
{
    _mm_storeu_si128((__m128i*)p, v);
}

/* a and b by 16-bit weights that make 256. */
static inline __m128i mix4(__m128i a, __m128i b, __m128i wa, __m128i wb)
{
    __m128i low = _mm_set1_epi16(0xff);
    __m128i rb = _mm_add_epi16(_mm_mullo_epi16(_mm_and_si128(a, low), wa), _mm_mullo_epi16(_mm_and_si128(b, low), wb));
    __m128i ag = _mm_add_epi16(_mm_mullo_epi16(_mm_srli_epi16(a, 8), wa), _mm_mullo_epi16(_mm_srli_epi16(b, 8), wb));
    return _mm_or_si128(_mm_srli_epi16(rb, 8), _mm_andnot_si128(low, ag));
}

/* s, its colours multiplied by its alpha, over to. */
static inline __m128i over4(__m128i to, __m128i s)
{
    __m128i low = _mm_set1_epi16(0xff);
    __m128i a = _mm_srli_epi32(s, 24);
    a = _mm_add_epi32(a, _mm_srli_epi32(a, 7));
    a = _mm_or_si128(a, _mm_slli_epi32(a, 16));
    __m128i rest = _mm_sub_epi16(_mm_set1_epi16(256), a);
    __m128i rb = _mm_srli_epi16(_mm_mullo_epi16(_mm_and_si128(to, low), rest), 8);
    __m128i ag = _mm_andnot_si128(low, _mm_mullo_epi16(_mm_srli_epi16(to, 8), rest));
    return _mm_or_si128(_mm_adds_epu8(_mm_or_si128(rb, ag), s), _mm_set1_epi32((int)0xff000000u));
}

static void mix_row(uint32_t* to, const uint32_t* a, const uint32_t* b, int n, int t)
{
    if(t <= 0 || t >= 256)
    {
        const uint32_t* from = t <= 0 ? a : b;
        if(to != from)
            memcpy(to, from, (size_t)n * 4);
        return;
    }
    __m128i wa = _mm_set1_epi16((short)(256 - t)), wb = _mm_set1_epi16((short)t);
    int i = 0;
    for(; i + 4 <= n; i += 4)
        store4(to + i, mix4(load4(a + i), load4(b + i), wa, wb));
    for(; i < n; i++)
        to[i] = sprite_mix(a[i], b[i], (unsigned)t);
}

static void over_row(uint32_t* to, const uint32_t* s, int n, int alpha)
{
    int i = 0;
    __m128i w = _mm_set1_epi16((short)alpha), none = _mm_setzero_si128();
    for(; i + 4 <= n; i += 4)
    {
        __m128i p = load4(s + i);
        if(_mm_testz_si128(p, p))
            continue;
        store4(to + i, over4(load4(to + i), alpha < 256 ? mix4(p, none, w, none) : p));
    }
    for(; i < n; i++)
        to[i] = sprite_over(to[i], alpha < 256 ? sprite_mix(0, s[i], (unsigned)alpha) : s[i]);
}

/* ------------------------------------------------------------------ */
/* One screen and another                                              */

struct pair
{
    const struct canvas *to, *a, *b;
    int t;
    float at;
    int square, side;
};

static uint32_t* row_of(const struct canvas* c, int y)
{
    return c->px + (size_t)y * (size_t)c->stride;
}

static void mix_rows(const void* ctx, int y0, int y1)
{
    const struct pair* p = ctx;
    for(int y = y0; y < y1; y++)
        mix_row(row_of(p->to, y), row_of(p->a, y), row_of(p->b, y), p->to->w, p->t);
}

void paint_mix(struct canvas* to, const struct canvas* a, const struct canvas* b, int t)
{
    struct pair p = {.to = to, .a = a, .b = b, .t = t};
    crew_rows(0, to->h, to->w, mix_rows, &p);
}

void paint_copy(struct canvas* to, const struct canvas* from)
{
    paint_mix(to, from, from, 0);
}

#define LEAN 0.18f /* how far the edge of a wipe leans */

static void wipe_rows(const void* ctx, int y0, int y1)
{
    const struct pair* p = ctx;
    float w = (float)p->to->w, h = (float)p->to->h;
    for(int y = y0; y < y1; y++)
    {
        int edge = (int)(w - p->at * (w + LEAN * h) + LEAN * (float)y);
        edge = clampi(edge, 0, p->to->w);
        uint32_t* to = row_of(p->to, y);
        mix_row(to, row_of(p->a, y), row_of(p->a, y), edge, 0);
        mix_row(to + edge, row_of(p->b, y) + edge, row_of(p->b, y) + edge, p->to->w - edge, 0);
    }
}

void paint_wipe(struct canvas* to, const struct canvas* a, const struct canvas* b, float t)
{
    struct pair p = {.to = to, .a = a, .b = b, .at = t};
    crew_rows(0, to->h, to->w, wipe_rows, &p);
}

/* The order in which the squares of a block of eight by eight change: each
   one is as far as can be from those just before it. */
static const uint8_t kOrder[8][8] = {
    { 0, 32,  8, 40,  2, 34, 10, 42},
    {48, 16, 56, 24, 50, 18, 58, 26},
    {12, 44,  4, 36, 14, 46,  6, 38},
    {60, 28, 52, 20, 62, 30, 54, 22},
    { 3, 35, 11, 43,  1, 33,  9, 41},
    {51, 19, 59, 27, 49, 17, 57, 25},
    {15, 47,  7, 39, 13, 45,  5, 37},
    {63, 31, 55, 23, 61, 29, 53, 21},
};

static void dissolve_rows(const void* ctx, int y0, int y1)
{
    const struct pair* p = ctx;
    int s = p->square;
    for(int y = y0; y < y1; y++)
    {
        uint32_t* to = row_of(p->to, y);
        const uint32_t *a = row_of(p->a, y), *b = row_of(p->b, y);
        for(int x = 0; x < p->to->w; x += s)
        {
            int n = x + s > p->to->w ? p->to->w - x : s;
            const uint32_t* from = (kOrder[y / s & 7][x / s & 7] < p->t ? b : a) + x;
            if(to + x != from)
                memcpy(to + x, from, (size_t)n * 4);
        }
    }
}

void paint_dissolve(struct canvas* to, const struct canvas* a, const struct canvas* b, float t, int square)
{
    struct pair p = {.to = to, .a = a, .b = b, .t = (int)(t * 64.0f + 0.5f), .square = square};
    crew_rows(0, to->h, to->w, dissolve_rows, &p);
}

#define FRINGE 7 /* squares: how deep the edge is */

static void sweep_rows(const void* ctx, int y0, int y1)
{
    const struct pair* p = ctx;
    int s = p->square, across = (p->to->w + s - 1) / s;
    float edge = p->at * (float)(across + FRINGE);
    for(int y = y0; y < y1; y++)
    {
        uint32_t* to = row_of(p->to, y);
        const uint32_t *a = row_of(p->a, y), *b = row_of(p->b, y);
        for(int i = 0; i < across; i++)
        {
            int x = i * s, n = x + s > p->to->w ? p->to->w - x : s;
            float far = (float)(p->side > 0 ? across - 1 - i : i) + (float)kOrder[y / s & 7][i & 7] * FRINGE / 64;
            const uint32_t* from = (edge > far ? b : a) + x;
            if(to + x != from)
                memcpy(to + x, from, (size_t)n * 4);
        }
    }
}

void paint_sweep(struct canvas* to, const struct canvas* a, const struct canvas* b, float t, int square, int side)
{
    struct pair p = {.to = to, .a = a, .b = b, .at = t, .square = square, .side = side};
    crew_rows(0, to->h, to->w, sweep_rows, &p);
}

/* ------------------------------------------------------------------ */

struct canvas paint_canvas(const struct sprite* s)
{
    return (struct canvas){s->px, s->w, s->h, s->w};
}

struct canvas paint_part(const struct canvas* c, int x, int y, int w, int h)
{
    int x0 = clampi(x, 0, c->w), y0 = clampi(y, 0, c->h);
    w = clampi(w - (x0 - x), 0, c->w - x0);
    h = clampi(h - (y0 - y), 0, c->h - y0);
    return (struct canvas){row_of(c, y0) + x0, w, h, c->stride};
}

struct placed
{
    const struct canvas* c;
    const struct sprite* s;
    int x, y, x0, n, alpha;
};

static void sprite_rows(const void* ctx, int y0, int y1)
{
    const struct placed* p = ctx;
    for(int y = y0; y < y1; y++)
    {
        uint32_t* to = row_of(p->c, y) + p->x0;
        const uint32_t* from = p->s->px + (size_t)(y - p->y) * (size_t)p->s->w + (p->x0 - p->x);
        if(p->s->opaque)
            mix_row(to, to, from, p->n, p->alpha);
        else
            over_row(to, from, p->n, p->alpha);
    }
}

void paint_sprite(struct canvas* c, const struct sprite* s, int x, int y, int alpha)
{
    if(!s || !s->px || alpha <= 0)
        return;
    struct placed p = {c, s, x, y, clampi(x, 0, c->w), 0, alpha > 256 ? 256 : alpha};
    p.n = clampi(x + s->w, 0, c->w) - p.x0;
    if(p.n > 0)
        crew_rows(clampi(y, 0, c->h), clampi(y + s->h, 0, c->h), p.n, sprite_rows, &p);
}

/* ------------------------------------------------------------------ */
/* Light and shade                                                     */

/* A grain of eight by eight, 0 to 255: a step from a colour to the next is
   taken by some of the pixels before the others. */
static int grain(int x, int y)
{
    return kOrder[y & 7][x & 7] * 4 + 2;
}

struct light
{
    const struct canvas* c;
    int x0, x1, y0;
    float x, y, w, h, r, size;
    color_t col, other;
    int across;
};

/* col over to, a in 65536ths of all of it. */
static inline void lay(uint32_t* to, color_t col, unsigned a, int noise)
{
    __m128i from = _mm_cvtepu8_epi32(_mm_cvtsi32_si128((int)*to)), goal = _mm_cvtepu8_epi32(_mm_cvtsi32_si128((int)col));
    __m128i way = _mm_srai_epi32(_mm_mullo_epi32(_mm_sub_epi32(goal, from), _mm_set1_epi32((int)a)), 8);
    __m128i v = _mm_srai_epi32(_mm_add_epi32(_mm_add_epi32(_mm_slli_epi32(from, 8), way), _mm_set1_epi32(noise)), 8);
    v = _mm_packs_epi32(v, v);
    *to = (uint32_t)_mm_cvtsi128_si32(_mm_packus_epi16(v, v)) | 0xff000000u;
}

static float smooth(float t)
{
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return t * t * (3 - 2 * t);
}

static void shadow_rows(const void* ctx, int y0, int y1)
{
    const struct light* k = ctx;
    float cx = k->x + k->w / 2, cy = k->y + k->h / 2, r = k->r + k->size * 0.45f;
    float hw = k->w / 2 - r, hh = k->h / 2 - r, most = (float)(k->col >> 24) / 255.0f * 65536.0f;
    hw = hw < 0 ? 0 : hw;
    hh = hh < 0 ? 0 : hh;
    for(int y = y0; y < y1; y++)
    {
        uint32_t* row = row_of(k->c, y);
        float dy = fabsf((float)y + 0.5f - cy) - hh, oy = dy > 0 ? dy : 0;
        for(int x = k->x0; x < k->x1; x++)
        {
            float dx = fabsf((float)x + 0.5f - cx) - hw, ox = dx > 0 ? dx : 0;
            float d = sqrtf(ox * ox + oy * oy) - r;
            if(d >= k->size)
                continue;
            float t = 1 - smooth((d + k->size) / (2 * k->size));
            lay(row + x, k->col, (unsigned)(t * most), grain(x, y));
        }
    }
}

void paint_shadow(struct canvas* c, float x, float y, float w, float h, float r, float size, color_t col)
{
    struct light k = {.c = c, .x = x, .y = y, .w = w, .h = h, .r = r, .size = size, .col = col};
    k.x0 = clampi((int)(x - size), 0, c->w);
    k.x1 = clampi((int)(x + w + size) + 1, 0, c->w);
    if(k.x1 > k.x0 && size > 0)
        crew_rows(clampi((int)(y - size), 0, c->h), clampi((int)(y + h + size) + 1, 0, c->h), k.x1 - k.x0, shadow_rows, &k);
}

static void fade_rows(const void* ctx, int y0, int y1)
{
    const struct light* k = ctx;
    for(int y = y0; y < y1; y++)
    {
        uint32_t* row = row_of(k->c, y);
        for(int x = k->x0; x < k->x1; x++)
        {
            float t = k->across ? ((float)x + 0.5f - k->x) / k->w : ((float)y + 0.5f - k->y) / k->h;
            float a = (float)(k->col >> 24), b = (float)(k->other >> 24), alpha = a + (b - a) * t;
            if(alpha <= 0)
                continue;
            /* The colours by their alphas: one that is not there has none. */
            float part = b * t / alpha;
            color_t col = sprite_mix(k->col, k->other, (unsigned)(part * 256.0f));
            lay(row + x, col, (unsigned)(alpha * (65536.0f / 255.0f)), grain(x, y));
        }
    }
}

static void fade(struct canvas* c, int x, int y, int w, int h, color_t a, color_t b, int across)
{
    struct light k = {.c = c, .x = (float)x, .y = (float)y, .w = (float)w, .h = (float)h, .col = a, .other = b, .across = across};
    k.x0 = clampi(x, 0, c->w);
    k.x1 = clampi(x + w, 0, c->w);
    if(k.x1 > k.x0)
        crew_rows(clampi(y, 0, c->h), clampi(y + h, 0, c->h), k.x1 - k.x0, fade_rows, &k);
}

void paint_down(struct canvas* c, int x, int y, int w, int h, color_t top, color_t foot)
{
    fade(c, x, y, w, h, top, foot, 0);
}

void paint_across(struct canvas* c, int x, int y, int w, int h, color_t left, color_t right)
{
    fade(c, x, y, w, h, left, right, 1);
}

static void glow_rows(const void* ctx, int y0, int y1)
{
    const struct light* k = ctx;
    float most = (float)(k->col >> 24) / 255.0f * 65536.0f;
    for(int y = y0; y < y1; y++)
    {
        uint32_t* row = row_of(k->c, y);
        float dy = ((float)y + 0.5f - k->y) / k->h;
        for(int x = k->x0; x < k->x1; x++)
        {
            float dx = ((float)x + 0.5f - k->x) / k->w, d = dx * dx + dy * dy;
            if(d >= 1)
                continue;
            float t = 1 - d;
            lay(row + x, k->col, (unsigned)(t * t * t * most), grain(x, y));
        }
    }
}

void paint_glow(struct canvas* c, float cx, float cy, float rx, float ry, color_t col)
{
    struct light k = {.c = c, .x = cx, .y = cy, .w = rx, .h = ry, .col = col};
    k.x0 = clampi((int)(cx - rx), 0, c->w);
    k.x1 = clampi((int)(cx + rx) + 1, 0, c->w);
    if(k.x1 > k.x0)
        crew_rows(clampi((int)(cy - ry), 0, c->h), clampi((int)(cy + ry) + 1, 0, c->h), k.x1 - k.x0, glow_rows, &k);
}

/* ------------------------------------------------------------------ */
/* Glass                                                               */

#define EDGE 2.2f /* how wide the light along the edge is */

struct glass
{
    const struct canvas* c;
    const struct sprite* soft;
    float x, y, w, h, r;
    color_t tint;
    int alpha, x0, x1;
};

/* The light along the edge: strong at the top, weak at the foot. */
static float edge_light(const struct glass* g, float px, float py, float* cover)
{
    float qx = fabsf(px - g->x - g->w / 2) - (g->w / 2 - g->r), qy = fabsf(py - g->y - g->h / 2) - (g->h / 2 - g->r);
    float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0, in = qx > qy ? qx : qy;
    float d = sqrtf(ox * ox + oy * oy) + (in < 0 ? in : 0) - g->r;
    *cover = d < -0.5f ? 1 : d > 0.5f ? 0 : 0.5f - d;
    if(d < -EDGE - 1)
        return 0;
    float down = (py - g->y) / g->h, t = (d + EDGE + 1) / EDGE;
    t = t > 1 ? 1 : t;
    return t * (0.62f - 0.44f * down);
}

/* A row of soft, made eight times as wide: between the middles of two of
   its pixels, even steps. out: n pixels from x0 on. */
#define WIDER 8 /* the screen is that many times as large as what is blurred */

static void soft_row(const struct glass* g, int y, int x0, int n, uint32_t* out)
{
    const struct sprite* s = g->soft;
    uint32_t down[ROW_MOST / WIDER], cell[WIDER];
    int64_t v = (((int64_t)s->h << 16) * (2 * y + 1)) / (2 * g->c->h) - 32768, most = ((int64_t)(s->h - 1) << 16) - 1;
    v = v < 0 ? 0 : v > most ? most : v;
    const uint32_t* a = s->px + (size_t)(v >> 16) * (size_t)s->w;
    mix_row(down, a, a + s->w, s->w, (int)(v >> 8 & 255));
    /* What each of the eight takes of the one on its right: 1, 3... 15
       sixteenths. */
    __m128i right0 = _mm_setr_epi16(16, 16, 48, 48, 80, 80, 112, 112), right1 = _mm_setr_epi16(144, 144, 176, 176, 208, 208, 240, 240);
    __m128i one = _mm_set1_epi16(256);
    for(int i = 0; i < n;)
    {
        int at = x0 + i + WIDER / 2, k = at / WIDER - 1, in = at % WIDER; /* between the pixels k and k + 1 */
        __m128i l = _mm_set1_epi32((int)down[clampi(k, 0, s->w - 1)]), r = _mm_set1_epi32((int)down[clampi(k + 1, 0, s->w - 1)]);
        int whole = !in && i + WIDER <= n;
        uint32_t* to = whole ? out + i : cell;
        store4(to, mix4(l, r, _mm_sub_epi16(one, right0), right0));
        store4(to + 4, mix4(l, r, _mm_sub_epi16(one, right1), right1));
        if(whole)
            i += WIDER;
        else
            for(; in < WIDER && i < n; in++, i++)
                out[i] = cell[in];
    }
}

/* What is in from the edge: all of one tint. */
static void glass_plain(const struct glass* g, uint32_t* to, const uint32_t* line, int n)
{
    int a = (int)((g->tint >> 24) + (g->tint >> 31)), i = 0;
    __m128i wa = _mm_set1_epi16((short)(256 - a)), wb = _mm_set1_epi16((short)a), tint = _mm_set1_epi32((int)(g->tint | 0xff000000u));
    __m128i on = _mm_set1_epi16((short)g->alpha), off = _mm_set1_epi16((short)(256 - g->alpha));
    for(; i + 4 <= n; i += 4)
    {
        __m128i p = mix4(load4(line + i), tint, wa, wb);
        store4(to + i, g->alpha >= 256 ? p : mix4(load4(to + i), p, off, on));
    }
    for(; i < n; i++)
        to[i] = sprite_mix(to[i], sprite_mix(line[i], g->tint | 0xff000000u, (unsigned)a), (unsigned)g->alpha) | 0xff000000u;
}

static void glass_edge(const struct glass* g, uint32_t* row, const uint32_t* line, int y, int from, int until)
{
    unsigned a = (g->tint >> 24) + (g->tint >> 31);
    for(int x = from; x < until; x++)
    {
        float cover, light = edge_light(g, (float)x + 0.5f, (float)y + 0.5f, &cover);
        if(cover <= 0)
            continue;
        uint32_t p = sprite_mix(line[x - g->x0], g->tint | 0xff000000u, a);
        if(light > 0)
            p = sprite_mix(p, 0xffffffffu, (unsigned)(light * 256.0f));
        row[x] = sprite_mix(row[x], p, (unsigned)(cover * (float)g->alpha)) | 0xff000000u;
    }
}

static void glass_rows(const void* ctx, int y0, int y1)
{
    const struct glass* g = ctx;
    uint32_t line[ROW_MOST];
    for(int y = y0; y < y1; y++)
    {
        uint32_t* row = row_of(g->c, y);
        float py = (float)y + 0.5f;
        soft_row(g, y, g->x0, g->x1 - g->x0, line);
        /* The columns that no edge touches. */
        int near = py < g->y + g->r + 4 || py > g->y + g->h - g->r - 4, side = near ? (int)g->r + 5 : 5;
        int in0 = clampi((int)g->x + side, g->x0, g->x1), in1 = clampi((int)(g->x + g->w) - side, in0, g->x1);
        if(py < g->y + 4 || py > g->y + g->h - 4)
            in0 = in1 = g->x1;
        glass_edge(g, row, line, y, g->x0, in0);
        glass_plain(g, row + in0, line + (in0 - g->x0), in1 - in0);
        glass_edge(g, row, line, y, in1, g->x1);
    }
}

void paint_glass(struct canvas* c, const struct sprite* soft, float x, float y, float w, float h, float r, color_t tint, int alpha)
{
    if(!soft || !soft->px || soft->w * WIDER != c->w || w < 2 || h < 2 || alpha <= 0)
        return;
    r = r > h / 2 ? h / 2 : r > w / 2 ? w / 2 : r;
    struct glass g = {c, soft, x, y, w, h, r, tint, alpha > 256 ? 256 : alpha, clampi((int)x, 0, c->w), clampi((int)ceilf(x + w), 0, c->w)};
    if(g.x1 > g.x0)
        crew_rows(clampi((int)y, 0, c->h), clampi((int)ceilf(y + h), 0, c->h), g.x1 - g.x0, glass_rows, &g);
}

/* The mean of what is around, along lines of n pixels, one every step. */
static void blur_line(const uint32_t* from, uint32_t* to, int n, int step, int radius)
{
    unsigned sum[3] = {0}, wide = (unsigned)(2 * radius + 1);
    for(int i = -radius; i <= radius; i++)
        for(int k = 0; k < 3; k++)
            sum[k] += from[clampi(i, 0, n - 1) * step] >> (8 * k) & 255;
    for(int i = 0; i < n; i++)
    {
        uint32_t out = 0xff000000u;
        for(int k = 0; k < 3; k++)
        {
            out |= (sum[k] + wide / 2) / wide << (8 * k);
            sum[k] += (from[clampi(i + radius + 1, 0, n - 1) * step] >> (8 * k) & 255) - (from[clampi(i - radius, 0, n - 1) * step] >> (8 * k) & 255);
        }
        to[i * step] = out;
    }
}

int paint_blur(struct sprite* s, int radius)
{
    uint32_t* other = malloc((size_t)s->w * (size_t)s->h * 4);
    if(!other)
        return -1;
    for(int turn = 0; turn < 3; turn++)
    {
        for(int y = 0; y < s->h; y++)
            blur_line(s->px + (size_t)y * (size_t)s->w, other + (size_t)y * (size_t)s->w, s->w, 1, radius);
        for(int x = 0; x < s->w; x++)
            blur_line(other + x, s->px + x, s->h, s->w, radius);
    }
    free(other);
    return 0;
}
