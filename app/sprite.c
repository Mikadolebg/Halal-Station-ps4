#include "sprite.h"

#include <math.h>
#include <smmintrin.h>
#include <stdlib.h>
#include <string.h>

#include <webp/decode.h>

#include "crew.h"

#define LARGEST  4096
#define SMALLEST 64
#define ROW_MOST 2048 /* pixels of a row of the screen, and more */

void sprite_free(struct sprite* s)
{
    if(s->half)
    {
        sprite_free(s->half);
        free(s->half);
    }
    free(s->px);
    memset(s, 0, sizeof(*s));
}

/* Four pixels make one. */
static uint32_t quarter(uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
    uint32_t rb = (a & 0xff00ff) + (b & 0xff00ff) + (c & 0xff00ff) + (d & 0xff00ff);
    uint32_t ag = (a >> 8 & 0xff00ff) + (b >> 8 & 0xff00ff) + (c >> 8 & 0xff00ff) + (d >> 8 & 0xff00ff);
    return ((rb + 0x20002) >> 2 & 0xff00ff) | ((ag + 0x20002) << 6 & 0xff00ff00);
}

/* Without memory, there is no half: the whole is drawn small. */
static void make_half(struct sprite* s)
{
    int w = s->w / 2, h = s->h / 2;
    if(w < SMALLEST || h < SMALLEST || !(s->half = calloc(1, sizeof(*s->half))))
        return;
    struct sprite* to = s->half;
    *to = (struct sprite){w, h, s->opaque, malloc((size_t)w * (size_t)h * 4), NULL};
    if(!to->px)
    {
        free(to);
        s->half = NULL;
        return;
    }
    for(int y = 0; y < h; y++)
    {
        const uint32_t *a = s->px + (size_t)(2 * y) * (size_t)s->w, *b = a + s->w;
        for(int x = 0; x < w; x++)
            to->px[(size_t)y * (size_t)w + (size_t)x] = quarter(a[2 * x], a[2 * x + 1], b[2 * x], b[2 * x + 1]);
    }
    make_half(to);
}

int sprite_read(struct sprite* s, const uint8_t* data, size_t len, int small)
{
    WebPBitstreamFeatures f;
    memset(s, 0, sizeof(*s));
    if(WebPGetFeatures(data, len, &f) != VP8_STATUS_OK || f.has_animation || f.width < 2 || f.height < 2 || f.width > LARGEST ||
       f.height > LARGEST)
        return -1;
    size_t n = (size_t)f.width * (size_t)f.height;
    *s = (struct sprite){f.width, f.height, !f.has_alpha, malloc(n * 4), NULL};
    /* Bytes in the order blue, green, red, alpha: 0xAARRGGBB here. */
    if(!s->px || !WebPDecodeBGRAInto(data, len, (uint8_t*)s->px, n * 4, f.width * 4))
    {
        sprite_free(s);
        return -1;
    }
    for(size_t i = 0; i < n && !s->opaque; i++)
    {
        uint32_t p = s->px[i], a = p >> 24;
        uint32_t r = ((p >> 16 & 255) * a + 127) / 255, g = ((p >> 8 & 255) * a + 127) / 255, b = ((p & 255) * a + 127) / 255;
        s->px[i] = a << 24 | r << 16 | g << 8 | b;
    }
    if(small)
        make_half(s);
    return 0;
}

const struct sprite* sprite_for(const struct sprite* s, float w)
{
    while(s->half && (float)s->half->w >= w * 0.92f)
        s = s->half;
    return s;
}

/* From a to b by a weight of 256 in each 16-bit part. */
static inline __m128i between(__m128i a, __m128i b, __m128i t)
{
    return _mm_srli_epi16(_mm_add_epi16(_mm_mullo_epi16(a, _mm_sub_epi16(_mm_set1_epi16(256), t)), _mm_mullo_epi16(b, t)), 8);
}

void sprite_row(const struct sprite* s, int64_t u, int64_t step, int64_t v, int n, uint32_t* out)
{
    int64_t umax = ((int64_t)(s->w - 1) << 16) - 1, vmax = ((int64_t)(s->h - 1) << 16) - 1;
    v = v < 0 ? 0 : v > vmax ? vmax : v;
    const uint32_t *a = s->px + (size_t)(v >> 16) * (size_t)s->w, *b = a + s->w;
    __m128i down = _mm_set1_epi16((short)(v >> 8 & 255));
    for(int i = 0; i < n; i++, u += step)
    {
        int64_t at = u < 0 ? 0 : u > umax ? umax : u;
        size_t x = (size_t)(at >> 16);
        /* The pixel and the one after it, of both rows; then across. */
        __m128i pair = between(_mm_cvtepu8_epi16(_mm_loadl_epi64((const __m128i*)(a + x))), _mm_cvtepu8_epi16(_mm_loadl_epi64((const __m128i*)(b + x))), down);
        __m128i p = between(pair, _mm_srli_si128(pair, 8), _mm_set1_epi16((short)(at >> 8 & 255)));
        out[i] = (uint32_t)_mm_cvtsi128_si32(_mm_packus_epi16(p, p));
    }
}

/* ------------------------------------------------------------------ */

struct drawing
{
    const struct canvas* c;
    const struct sprite* s;
    int x0, x1;
    float y, h;
    int64_t first, step;
    int alpha;
    color_t col; /* sprite_tint() */
};

static void draw_rows(const void* ctx, int y0, int y1)
{
    const struct drawing* d = ctx;
    for(int y = y0; y < y1; y++)
    {
        uint32_t *to = d->c->px + (size_t)y * (size_t)d->c->stride + d->x0, line[ROW_MOST];
        int64_t v = (int64_t)(((double)y + 0.5 - (double)d->y) * d->s->h / d->h * 65536.0) - 32768;
        sprite_row(d->s, d->first, d->step, v, d->x1 - d->x0, line);
        for(int i = 0; i < d->x1 - d->x0; i++)
        {
            uint32_t p = line[i];
            if(d->col)
                p = sprite_mix(0, d->col, (p >> 24) + (p >> 31));
            if(d->alpha < 256)
                p = sprite_mix(0, p, (unsigned)d->alpha);
            if(p >> 24)
                to[i] = sprite_over(to[i], p);
        }
    }
}

static int clamped(float v, int hi)
{
    int i = (int)floorf(v + 0.5f);
    return i < 0 ? 0 : i > hi ? hi : i;
}

static void draw(struct canvas* c, const struct sprite* s, float x, float y, float w, float h, int alpha, color_t col)
{
    if(!s || !s->px || w < 1 || h < 1 || alpha <= 0)
        return;
    s = sprite_for(s, w);
    struct drawing d = {.c = c, .s = s, .x0 = clamped(x, c->w), .x1 = clamped(x + w, c->w), .y = y, .h = h, .alpha = alpha > 256 ? 256 : alpha, .col = col};
    d.step = (int64_t)((double)s->w / w * 65536.0);
    d.first = (int64_t)(((double)d.x0 + 0.5 - (double)x) * s->w / w * 65536.0) - 32768;
    if(d.x1 > d.x0)
        crew_rows(clamped(y, c->h), clamped(y + h, c->h), d.x1 - d.x0, draw_rows, &d);
}

void sprite_draw(struct canvas* c, const struct sprite* s, float x, float y, float w, float h, int alpha)
{
    draw(c, s, x, y, w, h, alpha, 0);
}

struct card
{
    struct drawing d;
    float w, r;
    double step, u0, v0;
    float x;
};

static void card_rows(const void* ctx, int y0, int y1)
{
    const struct card* k = ctx;
    const struct drawing* d = &k->d;
    for(int y = y0; y < y1; y++)
    {
        /* The corners: how far in the row begins. */
        float down = (float)y + 0.5f - d->y, from = down < k->r ? k->r - down : down > d->h - k->r ? down - (d->h - k->r) : 0;
        float in = from > 0 ? k->r - sqrtf(k->r * k->r > from * from ? k->r * k->r - from * from : 0) : 0;
        float left = k->x + in, right = k->x + k->w - in;
        uint32_t* row = d->c->px + (size_t)y * (size_t)d->c->stride;
        int64_t v = (int64_t)((((double)y + 0.5 - (double)d->y) * k->step + k->v0) * 65536.0) - 32768;
        int x0 = (int)left < 0 ? 0 : (int)left, x1 = (int)ceilf(right) > d->c->w ? d->c->w : (int)ceilf(right);
        int64_t u = (int64_t)((((double)x0 + 0.5 - (double)k->x) * k->step + k->u0) * 65536.0) - 32768, step = (int64_t)(k->step * 65536.0);
        uint32_t line[ROW_MOST];
        sprite_row(d->s, u, step, v, x1 - x0, line);
        for(int x = x0; x < x1; x++)
        {
            uint32_t p = line[x - x0] | 0xff000000u;
            if(d->alpha >= 256 && x > x0 && x < x1 - 1)
            {
                row[x] = p;
                continue;
            }
            float cov = fminf((float)x + 1, right) - fmaxf((float)x, left);
            unsigned a = (unsigned)((cov < 0 ? 0 : cov > 1 ? 1 : cov) * (float)d->alpha);
            row[x] = a >= 256 ? p : sprite_mix(row[x], p, a) | 0xff000000u;
        }
    }
}

void sprite_card(struct canvas* c, const struct sprite* s, float x, float y, float w, float h, float r, int alpha)
{
    if(!s || !s->px || w < 2 || h < 2 || alpha <= 0)
        return;
    double scale = fmax((double)w / s->w, (double)h / s->h);
    s = sprite_for(s, (float)(s->w * scale));
    scale = fmax((double)w / s->w, (double)h / s->h);
    struct card k = {.d = {.c = c, .s = s, .y = y, .h = h, .alpha = alpha > 256 ? 256 : alpha}, .x = x, .w = w, .r = r, .step = 1.0 / scale};
    k.u0 = (s->w - w / scale) / 2;
    crew_rows(clamped(y, c->h), clamped(y + h, c->h), (int)w, card_rows, &k);
}

void sprite_tint(struct canvas* c, const struct sprite* s, float x, float y, float w, float h, color_t col)
{
    /* The colour with its own alpha in it, as the pixels have theirs. */
    unsigned a = (col >> 24) + (col >> 31);
    draw(c, s, x, y, w, h, 256, a ? sprite_mix(0, col | 0xff000000u, a) : 0);
}
