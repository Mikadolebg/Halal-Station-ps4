#include "signs.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* For a height of 1: the middle of the line, as far as it goes. M, L, H, V,
   C and S are those of SVG; Z closes. */
struct shape
{
    char c;
    float wide;
    const char* path;
};

#define ELLIPSIS 1 /* in place of U+2026 */

static const struct shape kShapes[] = {
    {'A', 1.10f, "M.55 .03L1.1 1H0Z"},
    {'B', .68f, "M.40 .48H0V0H.40C.56 0 .64 .10 .64 .24S.56 .48 .40 .48C.58 .48 .68 .58 .68 .74S.58 1 .40 1H0V.48"},
    {'C', .88f, "M.88 .17C.79 .07 .66 0 .50 0C.22 0 0 .22 0 .50S.22 1 .50 1C.66 1 .79 .93 .88 .83"},
    {'D', .82f, "M0 0H.34C.64 0 .82 .20 .82 .50S.64 1 .34 1H0Z"},
    {'E', .58f, "M.58 0H0V1H.58M0 .5H.50"},
    {'F', .56f, "M.56 0H0V1M0 .5H.48"},
    {'G', .94f, "M.86 .15C.77 .06 .65 0 .50 0C.22 0 0 .22 0 .50S.22 1 .50 1C.76 1 .94 .82 .94 .54H.58"},
    {'H', .72f, "M0 0V1M.72 0V1M0 .5H.72"},
    {'I', 0, "M0 0V1"},
    {'J', .48f, "M.48 0V.72C.48 .90 .40 1 .24 1S0 .90 0 .74"},
    {'K', .70f, "M0 0V1M.66 0L.06 .564M.27 .48L.70 1"},
    {'L', .54f, "M0 0V1H.54"},
    {'M', .94f, "M0 1V0L.47 .66L.94 0V1"},
    {'N', .74f, "M0 1V0L.74 1V0"},
    {'O', 1.0f, "M.50 0C.78 0 1 .22 1 .50S.78 1 .50 1S0 .78 0 .50S.22 0 .50 0Z"},
    {'P', .70f, "M0 1V0H.42C.60 0 .70 .11 .70 .28S.60 .56 .42 .56H0"},
    {'Q', 1.0f, "M.50 0C.78 0 1 .22 1 .50S.78 1 .50 1S0 .78 0 .50S.22 0 .50 0ZM.64 .66L.98 1"},
    {'R', .70f, "M0 1V0H.42C.60 0 .70 .11 .70 .28S.60 .56 .42 .56H0M.40 .61L.70 1"},
    {'S', .66f, "M.60 0H.26C.09 0 0 .10 0 .25S.09 .50 .26 .50H.40C.57 .50 .66 .60 .66 .75S.57 1 .40 1H.05"},
    {'T', .76f, "M0 0H.76M.38 0V1"},
    {'U', .74f, "M0 0V.62C0 .87 .13 1 .37 1S.74 .87 .74 .62V0"},
    {'V', .94f, "M0 0L.47 1L.94 0"},
    {'W', 1.22f, "M0 0L.32 1L.61 .16L.90 1L1.22 0"},
    {'X', .86f, "M0 0L.86 1M.86 0L0 1"},
    {'Y', .84f, "M0 0L.42 .52L.84 0M.42 .52V1"},
    {'Z', .74f, "M0 0H.74L0 1H.74"},
    {'0', .72f, "M.36 0C.60 0 .72 .20 .72 .50S.60 1 .36 1S0 .80 0 .50S.12 0 .36 0Z"},
    {'1', .26f, "M0 .20L.26 0V1"},
    {'2', .66f, "M0 .22C.02 .08 .14 0 .32 0C.52 0 .64 .11 .64 .28C.64 .52 .30 .70 0 1H.66"},
    {'3', .64f, "M.02 0H.60L.30 .40C.52 .40 .64 .52 .64 .70S.52 1 .30 1C.14 1 .03 .94 0 .82"},
    {'4', .78f, "M.56 1V0L0 .68H.78"},
    {'5', .64f, "M.58 0H.08L.03 .44H.32C.54 .44 .64 .55 .64 .72S.52 1 .30 1C.14 1 .04 .95 0 .84"},
    {'6', .68f, "M.56 0L.08 .54C.03 .61 0 .66 0 .72C0 .90 .13 1 .34 1S.68 .90 .68 .72S.55 .44 .34 .44C.22 .44 .13 .48 .08 .54"},
    {'7', .66f, "M0 0H.66L.22 1"},
    {'8', .66f, "M.33 .48C.15 .48 .05 .39 .05 .24S.15 0 .33 0S.61 .09 .61 .24S.51 .48 .33 .48C.12 .48 0 .58 0 .74S.12 1 .33 1S.66 .90 .66 .74S.54 .48 .33 .48Z"},
    {'9', .68f, "M.12 1L.60 .46C.65 .39 .68 .34 .68 .28C.68 .10 .55 0 .34 0S0 .10 0 .28S.13 .56 .34 .56C.46 .56 .55 .52 .60 .46"},
    {'-', .40f, "M0 .54H.40"},
    {'.', 0, "M0 1V1"},
    {':', 0, "M0 .34V.34M0 1V1"},
    {'\'', 0, "M0 0V.22"},
    {'&', .84f, "M.80 1L.14 .32C.02 .18 .12 0 .32 0S.60 .20 .42 .34L.16 .52C-.08 .70 .02 1 .32 1C.58 1 .72 .80 .78 .56"},
    {'/', .50f, "M0 1L.50 0"},
    {'+', .60f, "M.30 .24V.84M0 .54H.60"},
    {' ', .30f, ""},
    {ELLIPSIS, .52f, "M0 1V1M.26 1V1M.52 1V1"},
};

#define CAPITAL 0.72f /* how high they are, for a text of 1 */
#define LINE    0.132f /* how wide the line is, for a letter of 1 */
#define APART   0.34f
#define GLOWS   0.40f /* how far, for a letter of 1 */
#define SEGMENTS 160
#define CURVE    12 /* segments for one */
#define PI       3.14159265f

struct segment
{
    float x, y, dx, dy, len;   /* from there, that way, as far */
    int free_start, free_end;  /* nothing goes on from there: it is cut square */
};

struct outline
{
    struct segment at[SEGMENTS];
    int n, first; /* first: of the part under way */
    float x, y, x0, y0, cx, cy;
};

static const struct shape* shape_of(uint32_t cp)
{
    uint32_t c = cp >= 'a' && cp <= 'z' ? cp - 32 : cp == 0x2019 ? '\'' : cp == 0xb7 ? '-' : cp == 0xa0 ? ' ' : cp == 0x2026 ? ELLIPSIS : cp;
    for(size_t i = 0; i < sizeof(kShapes) / sizeof(kShapes[0]); i++)
        if((uint32_t)(unsigned char)kShapes[i].c == c)
            return &kShapes[i];
    return NULL;
}

int signs_have(uint32_t cp)
{
    return shape_of(cp) != NULL;
}

color_t signs_colour(uint32_t cp, color_t col)
{
    color_t own = col;
    if(cp == 'A' || cp == 'a')
        own = RGB(0x4f, 0xe0, 0xc4);
    else if(cp == 'O' || cp == 'o' || cp == 'Q' || cp == 'q')
        own = RGB(0xff, 0x7a, 0x7a);
    else if(cp == 'X' || cp == 'x')
        own = RGB(0x8d, 0xb8, 0xff);
    return (own & 0xffffff) | (col & 0xff000000u);
}

static void line_to(struct outline* o, float x, float y)
{
    float dx = x - o->x, dy = y - o->y, len = sqrtf(dx * dx + dy * dy);
    if(o->n < SEGMENTS && (len > 0 || o->n == o->first))
        o->at[o->n++] = (struct segment){o->x, o->y, len > 0 ? dx / len : 0, len > 0 ? dy / len : 1, len, 0, 0};
    o->x = x;
    o->y = y;
}

static void curve_to(struct outline* o, const float p[6])
{
    float x = o->x, y = o->y;
    for(int i = 1; i <= CURVE; i++)
    {
        float t = (float)i / CURVE, s = 1 - t, a = s * s * s, b = 3 * s * s * t, c = 3 * s * t * t, d = t * t * t;
        line_to(o, a * x + b * p[0] + c * p[2] + d * p[4], a * y + b * p[1] + c * p[3] + d * p[5]);
    }
    o->cx = p[2];
    o->cy = p[3];
}

/* The part under way ends there. */
static void end_part(struct outline* o, int closed)
{
    if(o->n > o->first && !closed)
    {
        o->at[o->first].free_start = 1;
        o->at[o->n - 1].free_end = 1;
    }
    o->first = o->n;
}

static int numbers(const char** p, float* out, int n)
{
    for(int i = 0; i < n; i++)
    {
        char* end;
        out[i] = strtof(*p, &end);
        if(end == *p)
            return 0;
        *p = end;
    }
    return 1;
}

static void trace_shape(struct outline* o, const char* p)
{
    float v[6];
    memset(o, 0, sizeof(*o));
    while(*p)
    {
        char c = *p++;
        if(c == 'M' && numbers(&p, v, 2))
        {
            end_part(o, 0);
            o->x = o->x0 = v[0], o->y = o->y0 = v[1];
        }
        else if(c == 'L' && numbers(&p, v, 2)) line_to(o, v[0], v[1]);
        else if(c == 'H' && numbers(&p, v, 1)) line_to(o, v[0], o->y);
        else if(c == 'V' && numbers(&p, v, 1)) line_to(o, o->x, v[0]);
        else if(c == 'C' && numbers(&p, v, 6)) curve_to(o, v);
        else if(c == 'S' && numbers(&p, v + 2, 4))
        {
            v[0] = 2 * o->x - o->cx, v[1] = 2 * o->y - o->cy;
            curve_to(o, v);
        }
        else if(c == 'Z')
        {
            line_to(o, o->x0, o->y0);
            end_part(o, 1);
        }
    }
    end_part(o, 0);
}

/* How far x, y is out of a line that is half wide on each side, less than 0
   inside. */
static float outside(const struct outline* o, float x, float y, float half)
{
    float best = 1e9f;
    for(int i = 0; i < o->n; i++)
    {
        const struct segment* s = &o->at[i];
        float px = x - s->x, py = y - s->y, along = px * s->dx + py * s->dy, side = fabsf(px * s->dy - py * s->dx);
        float past = along < 0 ? -along : along > s->len ? along - s->len : 0;
        int square = along < 0 ? s->free_start : s->free_end;
        float a = past - half, b = side - half, d = past <= 0 ? b : sqrtf(side * side + past * past) - half;
        if(past > 0 && square)
            d = a > 0 && b > 0 ? sqrtf(a * a + b * b) : a > b ? a : b;
        best = d < best ? d : best;
    }
    return best;
}

void signs_draw(struct signs_glyph* out, uint32_t cp, int px, int glow)
{
    const struct shape* s = shape_of(cp);
    struct outline o;
    memset(out, 0, sizeof(*out));
    if(!s)
        return;
    float high = (float)px * CAPITAL, line = high * LINE, unit = high - line, far = glow ? high * GLOWS : 1.5f + line * .25f; /* a slanted end goes past its corner */
    out->advance = (int)((s->wide * unit + (s->path[0] ? line : 0) + APART * unit) * 64);
    if(!s->path[0])
        return;
    trace_shape(&o, s->path);
    int pad = (int)ceilf(far);
    float x0 = APART * unit / 2 + line / 2; /* the middle of the first line, from the pen */
    out->w = (int)ceilf(s->wide * unit + line) + 2 * pad + 1;
    out->h = (int)ceilf(high) + 2 * pad + 1;
    out->left = (int)floorf(x0 - line / 2) - pad;
    out->top = (int)ceilf(high) + pad;
    out->bits = malloc((size_t)out->w * (size_t)out->h);
    for(int y = 0; out->bits && y < out->h; y++)
        for(int x = 0; x < out->w; x++)
        {
            float gx = ((float)(x + out->left) + .5f - x0) / unit, gy = ((float)y + .5f - (float)out->top + high - line / 2) / unit;
            float d = outside(&o, gx, gy, line / 2 / unit) * unit, v = .5f - d;
            if(glow)
                v = d <= 0 ? .55f : d >= far ? 0 : .55f * expf(-d / (high * .12f)) * .5f * (1 + cosf(PI * d / far));
            out->bits[(size_t)y * (size_t)out->w + (size_t)x] = (uint8_t)(v <= 0 ? 0 : v >= 1 ? 255 : v * 255 + .5f);
        }
}
