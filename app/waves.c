#include "waves.h"

#include <math.h>
#include <smmintrin.h>
#include <string.h>

#include "crew.h"
#include "input.h" /* the size of the screen */

/* Half of the screen each way: they are soft enough. */
#define WIDE   (SCREEN_W / 2)
#define HIGH   (SCREEN_H / 2)
#define BLOCK  16  /* columns worked out together: */
#define EACH   4   /* one in so many, and those between from the two beside */
#define LINES  96  /* of a fold: a multiple of 4 */
#define FOLDS  3
#define FULL   2048.0f /* the light that is all of its colour */
#define TWO_PI 6.28318530718

/* A line of a fold, t from 0 to 1 across it, is at
     base + high * sin(u * turns + phase + t * twist)
          + high2 * sin(1.9 * u * turns + 1.7 * phase - t * twist2)
          + (t - 1/2) * spread * (1 + 0.6 * sin(3.1 * u + phase))
   u from 0 to 1 across the screen, in points of the grid. Both sines slide
   with time, at speed and speed2 radians a second. It is brightest at
   that u. */
struct fold
{
    float base, high, high2, turns, phase, spread, twist, twist2, speed, speed2, light, brightest;
};

static const struct fold kFolds[FOLDS] = {
    {345, 46, 22, 4.6f, 0.4f, 96, 1.1f, 1.7f, 0.17f, -0.23f, 0.060f, 0.35f},
    {378, 60, 20, 3.7f, 2.2f, 134, 1.1f, 1.7f, -0.13f, 0.19f, 0.050f, 0.70f},
    {318, 36, 29, 5.4f, 4.1f, 60, 1.1f, 1.7f, 0.21f, 0.15f, 0.050f, 0.55f},
};

/* The light at each point, and one more row for those between two. */
static uint16_t g_light[HIGH + 1][WIDE] __attribute__((aligned(16)));
static uint8_t g_lit[HIGH + 1]; /* there is some in that row */

/* What does not change from a column to the next. */
struct moment
{
    float sin1[FOLDS][LINES], cos1[FOLDS][LINES], sin2[FOLDS][LINES], cos2[FOLDS][LINES], across[FOLDS][LINES];
    float light[FOLDS][LINES];
    float slide1[FOLDS], slide2[FOLDS];
};

static void prepare(struct moment* m, double seconds)
{
    for(int f = 0; f < FOLDS; f++)
    {
        const struct fold* w = &kFolds[f];
        /* Kept small: a float loses the fine moves of a large angle. */
        m->slide1[f] = w->phase + (float)fmod(w->speed * seconds, TWO_PI);
        m->slide2[f] = 1.7f * w->phase + (float)fmod(w->speed2 * seconds, TWO_PI);
        for(int i = 0; i < LINES; i++)
        {
            float t = (float)i / LINES;
            m->sin1[f][i] = w->high * sinf(t * w->twist);
            m->cos1[f][i] = w->high * cosf(t * w->twist);
            m->sin2[f][i] = w->high2 * sinf(t * w->twist2);
            m->cos2[f][i] = w->high2 * cosf(t * w->twist2);
            m->across[f][i] = (t - .5f) * w->spread;
            m->light[f][i] = w->light * (112.0f / LINES) * FULL * (.35f + .65f * sinf(3.14159265f * t));
        }
    }
}

/* How bright a fold is at u: most at its brightest, a quarter at the ends. */
static float bright_at(const struct fold* w, float u)
{
    float t = u < w->brightest ? u / w->brightest : (1 - u) / (1 - w->brightest);
    return .25f + .75f * t;
}

/* Adds the lines of fold f to a column. */
static void add_fold(const struct moment* m, int f, float u, uint16_t* column)
{
    const struct fold* w = &kFolds[f];
    float a = u * w->turns + m->slide1[f], b = 1.9f * u * w->turns + m->slide2[f];
    __m128 sa = _mm_set1_ps(sinf(a)), ca = _mm_set1_ps(cosf(a)), sb = _mm_set1_ps(sinf(b)), cb = _mm_set1_ps(cosf(b));
    __m128 base = _mm_set1_ps(w->base), spread = _mm_set1_ps(1 + .6f * sinf(3.1f * u + w->phase)), k = _mm_set1_ps(bright_at(w, u));
    __m128 lowest = _mm_setzero_ps(), highest = _mm_set1_ps(HIGH - 1.01f);
    for(int i = 0; i < LINES; i += 4)
    {
        /* sin(a + b) = sin a cos b + cos a sin b */
        __m128 y = _mm_add_ps(base, _mm_add_ps(_mm_mul_ps(sa, _mm_loadu_ps(m->cos1[f] + i)), _mm_mul_ps(ca, _mm_loadu_ps(m->sin1[f] + i))));
        y = _mm_add_ps(y, _mm_sub_ps(_mm_mul_ps(sb, _mm_loadu_ps(m->cos2[f] + i)), _mm_mul_ps(cb, _mm_loadu_ps(m->sin2[f] + i))));
        y = _mm_add_ps(y, _mm_mul_ps(_mm_loadu_ps(m->across[f] + i), spread));
        y = _mm_min_ps(_mm_max_ps(y, lowest), highest);
        __m128i row = _mm_cvttps_epi32(y);
        __m128 light = _mm_mul_ps(k, _mm_loadu_ps(m->light[f] + i)), part = _mm_mul_ps(light, _mm_sub_ps(y, _mm_cvtepi32_ps(row)));
        int at[4], low[4], high[4];
        _mm_storeu_si128((__m128i*)at, row);
        _mm_storeu_si128((__m128i*)low, _mm_cvttps_epi32(part));
        _mm_storeu_si128((__m128i*)high, _mm_cvttps_epi32(_mm_sub_ps(light, part)));
        for(int j = 0; j < 4; j++)
        {
            column[at[j]] = (uint16_t)(column[at[j]] + high[j]);
            column[at[j] + 1] = (uint16_t)(column[at[j] + 1] + low[j]);
        }
    }
}

/* The columns of blocks b0 to b1. */
static void move_blocks(const void* ctx, int b0, int b1)
{
    enum { KNOWN = BLOCK / EACH + 1 };
    uint16_t columns[KNOWN][HIGH + 1];
    for(int b = b0; b < b1; b++)
    {
        /* The last one of a block is the first one of the next. */
        int again = b > b0;
        if(again)
            memcpy(columns[0], columns[KNOWN - 1], sizeof(columns[0]));
        memset(columns[again], 0, sizeof(columns) - (size_t)again * sizeof(columns[0]));
        for(int j = again; j < KNOWN; j++)
            for(int f = 0; f < FOLDS; f++)
                add_fold(ctx, f, ((float)(b * BLOCK + j * EACH) + .5f) / WIDE, columns[j]);
        for(int y = 0; y <= HIGH; y++)
        {
            /* The mean of what is above and below: no line shows alone. */
            int above = y ? y - 1 : 0, below = y < HIGH ? y + 1 : y;
            unsigned at[KNOWN];
            for(int j = 0; j < KNOWN; j++)
                at[j] = (columns[j][above] + 2u * columns[j][y] + columns[j][below]) >> 2;
            uint16_t* row = g_light[y] + b * BLOCK;
            for(int j = 0; j < BLOCK; j++)
                row[j] = (uint16_t)((at[j / EACH] * (unsigned)(EACH - j % EACH) + at[j / EACH + 1] * (unsigned)(j % EACH)) / EACH);
        }
    }
}

void waves_move(double seconds)
{
    static struct moment m;
    prepare(&m, seconds);
    crew_rows(0, WIDE / BLOCK, HIGH * BLOCK, move_blocks, &m);
    for(int y = 0; y <= HIGH; y++)
    {
        __m128i any = _mm_setzero_si128();
        for(int x = 0; x < WIDE; x += 8)
            any = _mm_or_si128(any, _mm_load_si128((const __m128i*)(g_light[y] + x)));
        g_lit[y] = !_mm_testz_si128(any, any);
    }
}

/* ------------------------------------------------------------------ */

struct laying
{
    const struct canvas *to, *ground, *over;
    __m128i light; /* its colour, for two pixels, times 32 */
};

/* s, its colours multiplied by its alpha, over to. */
static inline __m128i over4(__m128i to, __m128i s)
{
    __m128i low = _mm_set1_epi16(0xff), a = _mm_srli_epi32(s, 24);
    a = _mm_add_epi32(a, _mm_srli_epi32(a, 7));
    a = _mm_or_si128(a, _mm_slli_epi32(a, 16));
    __m128i rest = _mm_sub_epi16(_mm_set1_epi16(256), a);
    __m128i rb = _mm_srli_epi16(_mm_mullo_epi16(_mm_and_si128(to, low), rest), 8);
    __m128i ag = _mm_andnot_si128(low, _mm_mullo_epi16(_mm_srli_epi16(to, 8), rest));
    return _mm_or_si128(_mm_adds_epu8(_mm_or_si128(rb, ag), s), _mm_set1_epi32((int)0xff000000u));
}

/* The light of a row of the screen at each point across, from the two rows
   it is between. */
static void row_of_light(int y, uint16_t out[WIDE + 2])
{
    int near = y / 2, far = y & 1 ? near + 1 : near ? near - 1 : 0;
    for(int x = 0; x < WIDE; x += 8)
    {
        __m128i a = _mm_load_si128((const __m128i*)(g_light[near] + x)), b = _mm_load_si128((const __m128i*)(g_light[far] + x));
        _mm_storeu_si128((__m128i*)(out + 1 + x), _mm_avg_epu16(a, _mm_avg_epu16(a, b)));
    }
    out[0] = out[1];
    out[WIDE + 1] = out[WIDE];
}

static inline __m128i lit4(__m128i ground, __m128i light, __m128i colour)
{
    /* Each of four lights, for the parts of its pixel. */
    __m128i two = _mm_unpacklo_epi16(light, light), a = _mm_unpacklo_epi32(two, two), b = _mm_unpackhi_epi32(two, two);
    __m128i add = _mm_packus_epi16(_mm_mulhi_epu16(a, colour), _mm_mulhi_epu16(b, colour));
    return _mm_adds_epu8(ground, add);
}

static void lay_row(const struct laying* k, int y, const uint32_t* over)
{
    uint32_t* to = k->to->px + (size_t)y * (size_t)k->to->stride;
    const uint32_t* ground = k->ground->px + (size_t)y * (size_t)k->ground->stride;
    int lit = g_lit[y / 2] || g_lit[y & 1 ? y / 2 + 1 : y / 2 ? y / 2 - 1 : 0];
    uint16_t light[WIDE + 2];
    if(lit)
        row_of_light(y, light);
    else if(!over)
    {
        memcpy(to, ground, SCREEN_W * 4);
        return;
    }
    for(int x = 0; x < SCREEN_W; x += 8)
    {
        __m128i a = _mm_loadu_si128((const __m128i*)(ground + x)), b = _mm_loadu_si128((const __m128i*)(ground + x + 4));
        if(lit)
        {
            /* Four points make eight pixels: each takes a quarter of the one beside. */
            const uint16_t* p = light + 1 + x / 2;
            __m128i at = _mm_loadl_epi64((const __m128i*)p), before = _mm_loadl_epi64((const __m128i*)(p - 1)), after = _mm_loadl_epi64((const __m128i*)(p + 1));
            __m128i left = _mm_avg_epu16(at, _mm_avg_epu16(at, before)), right = _mm_avg_epu16(at, _mm_avg_epu16(at, after));
            __m128i eight = _mm_unpacklo_epi16(left, right);
            a = lit4(a, eight, k->light);
            b = lit4(b, _mm_srli_si128(eight, 8), k->light);
        }
        if(over)
        {
            __m128i s = _mm_loadu_si128((const __m128i*)(over + x)), t = _mm_loadu_si128((const __m128i*)(over + x + 4));
            a = _mm_testz_si128(s, s) ? a : over4(a, s);
            b = _mm_testz_si128(t, t) ? b : over4(b, t);
        }
        _mm_storeu_si128((__m128i*)(to + x), a);
        _mm_storeu_si128((__m128i*)(to + x + 4), b);
    }
}

static void lay_rows(const void* ctx, int y0, int y1)
{
    const struct laying* k = ctx;
    for(int y = y0; y < y1; y++)
        lay_row(k, y, k->over ? k->over->px + (size_t)y * (size_t)k->over->stride : NULL);
}

void waves_lay(struct canvas* to, const struct canvas* ground, const struct canvas* over, color_t light, float strength)
{
    float most = 32 * strength;
    short b = (short)((float)(light & 255) * most), g = (short)((float)(light >> 8 & 255) * most), r = (short)((float)(light >> 16 & 255) * most);
    struct laying k = {to, ground, over, _mm_setr_epi16(b, g, r, 0, b, g, r, 0)};
    crew_rows(0, SCREEN_H, SCREEN_W, lay_rows, &k);
}

/* ------------------------------------------------------------------ */

struct taking
{
    const struct canvas *over, *black, *white;
};

static void take_rows(const void* ctx, int y0, int y1)
{
    const struct taking* k = ctx;
    for(int y = y0; y < y1; y++)
    {
        uint32_t* out = k->over->px + (size_t)y * (size_t)k->over->stride;
        const uint32_t *b = k->black->px + (size_t)y * (size_t)k->black->stride, *w = k->white->px + (size_t)y * (size_t)k->white->stride;
        for(int x = 0; x < SCREEN_W; x++)
        {
            /* What is left of the white says how much one sees through. */
            int through = (int)(w[x] >> 8 & 255) - (int)(b[x] >> 8 & 255), a = 255 - (through < 0 ? 0 : through);
            out[x] = a <= 2 ? 0 : a >= 253 ? b[x] | 0xff000000u : (b[x] & 0xffffff) | (uint32_t)a << 24;
        }
    }
}

void waves_take_off(struct canvas* over, const struct canvas* on_black, const struct canvas* on_white)
{
    struct taking k = {over, on_black, on_white};
    crew_rows(0, SCREEN_H, SCREEN_W, take_rows, &k);
}
