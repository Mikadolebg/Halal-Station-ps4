#include "canvas.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include "crew.h"

/* Over-operator with coverage cov (0 to 255) applied to the colour's
   alpha. The destination stays opaque. */
static inline void blend(uint32_t* d, color_t c, unsigned cov)
{
    unsigned a = ((c >> 24) * cov + 127) / 255;
    if(a == 0)
        return;
    if(a == 255)
    {
        *d = c | 0xff000000u;
        return;
    }
    unsigned ia = 255 - a;
    uint32_t t = *d;
    unsigned r = (((c >> 16) & 255) * a + ((t >> 16) & 255) * ia + 127) / 255;
    unsigned g = (((c >> 8) & 255) * a + ((t >> 8) & 255) * ia + 127) / 255;
    unsigned b = ((c & 255) * a + (t & 255) * ia + 127) / 255;
    *d = 0xff000000u | r << 16 | g << 8 | b;
}

static inline unsigned coverage(float d)
{
    /* d: signed distance from the pixel centre to the edge, negative
       inside. A one-pixel ramp across the edge. */
    float c = 0.5f - d;
    if(c <= 0.0f)
        return 0;
    if(c >= 1.0f)
        return 255;
    return (unsigned)(c * 255.0f + 0.5f);
}

static inline unsigned clampi(int v, int lo, int hi)
{
    return (unsigned)(v < lo ? lo : v > hi ? hi : v);
}

/* a in 256ths: two channels at a time. */
static inline uint32_t mix(uint32_t to, uint32_t from, unsigned a)
{
    unsigned b = 256 - a;
    uint32_t rb = ((from & 0xff00ff) * a + (to & 0xff00ff) * b) >> 8 & 0xff00ff;
    uint32_t g = ((from & 0x00ff00) * a + (to & 0x00ff00) * b) >> 8 & 0x00ff00;
    return 0xff000000u | rb | g;
}

/* n pixels of one colour, over what is there by its alpha. */
static void fill(uint32_t* to, int n, color_t col)
{
    unsigned a = (col >> 24) + (col >> 31);
    if(a == 256)
        for(int i = 0; i < n; i++)
            to[i] = col;
    else if(a)
        for(int i = 0; i < n; i++)
            to[i] = mix(to[i], col, a);
}

/* An area of one colour: what canvas_clear(), canvas_rect() and the middle
   of a rounded rectangle come down to. */
struct area
{
    const struct canvas* c;
    int x0, x1;
    color_t col;
};

static void fill_rows(const void* ctx, int y0, int y1)
{
    const struct area* a = ctx;
    for(int y = y0; y < y1; y++)
        fill(a->c->px + (size_t)y * (size_t)a->c->stride + a->x0, a->x1 - a->x0, a->col);
}

static void fill_area(const struct canvas* c, int x0, int y0, int x1, int y1, color_t col)
{
    struct area a = {c, x0, x1, col};
    if(x1 > x0 && y1 > y0)
        crew_rows(y0, y1, x1 - x0, fill_rows, &a);
}

void canvas_clear(struct canvas* c, color_t col)
{
    fill_area(c, 0, 0, c->w, c->h, col | 0xff000000u);
}

void canvas_rect(struct canvas* c, int x, int y, int w, int h, color_t col)
{
    int x0 = (int)clampi(x, 0, c->w), x1 = (int)clampi(x + w, 0, c->w);
    int y0 = (int)clampi(y, 0, c->h), y1 = (int)clampi(y + h, 0, c->h);
    fill_area(c, x0, y0, x1, y1, col);
}

void canvas_dot(struct canvas* c, int x, int y, color_t col)
{
    if(x >= 0 && x < c->w && y >= 0 && y < c->h)
        blend(&c->px[(size_t)y * (size_t)c->stride + (size_t)x], col, 255);
}

/* Signed distance to a rounded rectangle centred on (cx, cy), half sizes
   hw and hh, corner radius r. */
static inline float sd_round_rect(float px, float py, float cx, float cy, float hw, float hh, float r)
{
    float qx = fabsf(px - cx) - (hw - r);
    float qy = fabsf(py - cy) - (hh - r);
    float ox = qx > 0.0f ? qx : 0.0f;
    float oy = qy > 0.0f ? qy : 0.0f;
    float inside = qx > qy ? qx : qy;
    if(inside > 0.0f)
        inside = 0.0f;
    return sqrtf(ox * ox + oy * oy) + inside - r;
}

struct bounds
{
    int x0, y0, x1, y1;
};

static struct bounds clip(const struct canvas* c, float x, float y, float w, float h)
{
    struct bounds b = {(int)floorf(x) - 1, (int)floorf(y) - 1, (int)ceilf(x + w) + 1, (int)ceilf(y + h) + 1};
    b.x0 = (int)clampi(b.x0, 0, c->w);
    b.x1 = (int)clampi(b.x1, 0, c->w);
    b.y0 = (int)clampi(b.y0, 0, c->h);
    b.y1 = (int)clampi(b.y1, 0, c->h);
    return b;
}

static float limit_radius(float r, float w, float h)
{
    if(r > w / 2)
        r = w / 2;
    if(r > h / 2)
        r = h / 2;
    return r < 0.0f ? 0.0f : r;
}

/* The columns of row py wholly inside a rounded rectangle, x1 <= x0 when
   there are none. */
static struct bounds plain_part(struct bounds b, int py, float x, float y, float w, float h, float r)
{
    struct bounds in = {0, py, 0, py};
    if((float)py < y + 1.0f || (float)(py + 1) > y + h - 1.0f)
        return in;
    int corner = (float)py < y + r + 1.0f || (float)(py + 1) > y + h - r - 1.0f;
    float side = corner ? r + 1.0f : 1.0f;
    in.x0 = (int)clampi((int)ceilf(x + side), b.x0, b.x1);
    in.x1 = (int)clampi((int)floorf(x + w - side), b.x0, b.x1);
    return in;
}

struct round
{
    const struct canvas* c;
    struct bounds b;
    float x, y, w, h, r;
    color_t col;
};

static void round_rows(const void* ctx, int y0, int y1)
{
    const struct round* k = ctx;
    const struct canvas* c = k->c;
    struct bounds b = k->b;
    float x = k->x, y = k->y, w = k->w, h = k->h, r = k->r, cx = x + w / 2, cy = y + h / 2;
    color_t col = k->col;
    for(int py = y0; py < y1; py++)
    {
        uint32_t* row = c->px + (size_t)py * c->stride;
        struct bounds in = plain_part(b, py, x, y, w, h, r);
        for(int px = b.x0; px < b.x1; px++)
        {
            if(px == in.x0 && in.x1 > in.x0)
            {
                fill(row + in.x0, in.x1 - in.x0, col);
                px = in.x1;
                if(px >= b.x1)
                    break;
            }
            unsigned cov = coverage(sd_round_rect(px + 0.5f, py + 0.5f, cx, cy, w / 2, h / 2, r));
            if(cov)
                blend(&row[px], col, cov);
        }
    }
}

void canvas_round_rect(struct canvas* c, float x, float y, float w, float h, float r, color_t col)
{
    if(w <= 0.0f || h <= 0.0f)
        return;
    struct round k = {c, clip(c, x, y, w, h), x, y, w, h, limit_radius(r, w, h), col};
    crew_rows(k.b.y0, k.b.y1, k.b.x1 - k.b.x0, round_rows, &k);
}

void canvas_round_frame(struct canvas* c, float x, float y, float w, float h, float r, float t, color_t col)
{
    if(w <= 0.0f || h <= 0.0f)
        return;
    r = limit_radius(r, w, h);
    float ri = r - t > 0.0f ? r - t : 0.0f;
    float cx = x + w / 2, cy = y + h / 2;
    struct bounds b = clip(c, x, y, w, h);
    for(int py = b.y0; py < b.y1; py++)
    {
        uint32_t* row = c->px + (size_t)py * c->stride;
        struct bounds in = plain_part(b, py, x + t, y + t, w - 2 * t, h - 2 * t, ri);
        for(int px = b.x0; px < b.x1; px++)
        {
            if(px == in.x0 && in.x1 > in.x0)
                px = in.x1; /* inside the frame */
            if(px >= b.x1)
                break;
            float fx = px + 0.5f, fy = py + 0.5f;
            int outer = (int)coverage(sd_round_rect(fx, fy, cx, cy, w / 2, h / 2, r));
            if(!outer)
                continue;
            int inner = (int)coverage(sd_round_rect(fx, fy, cx, cy, w / 2 - t, h / 2 - t, ri));
            if(outer > inner)
                blend(&row[px], col, (unsigned)(outer - inner));
        }
    }
}

void canvas_circle(struct canvas* c, float cx, float cy, float r, color_t col)
{
    struct bounds b = clip(c, cx - r, cy - r, 2 * r, 2 * r);
    for(int py = b.y0; py < b.y1; py++)
    {
        uint32_t* row = c->px + (size_t)py * c->stride;
        float dy = py + 0.5f - cy;
        for(int px = b.x0; px < b.x1; px++)
        {
            float dx = px + 0.5f - cx;
            unsigned cov = coverage(sqrtf(dx * dx + dy * dy) - r);
            if(cov)
                blend(&row[px], col, cov);
        }
    }
}

void canvas_ring(struct canvas* c, float cx, float cy, float r, float t, color_t col)
{
    struct bounds b = clip(c, cx - r, cy - r, 2 * r, 2 * r);
    for(int py = b.y0; py < b.y1; py++)
    {
        uint32_t* row = c->px + (size_t)py * c->stride;
        float dy = py + 0.5f - cy;
        for(int px = b.x0; px < b.x1; px++)
        {
            float dx = px + 0.5f - cx;
            float dist = sqrtf(dx * dx + dy * dy);
            int cov = (int)coverage(dist - r) - (int)coverage(dist - (r - t));
            if(cov > 0)
                blend(&row[px], col, (unsigned)cov);
        }
    }
}

/* The sides of a convex polygon as lines n.p = d, n pointing out: the
   distance to the nearest one gives the coverage, as for the round
   shapes. */
#define MAX_SIDES 16

struct side
{
    float nx, ny, d;
};

static int sides_of(const float* xy, int n, struct side out[MAX_SIDES])
{
    float area = 0.0f;
    for(int i = 0; i < n; i++)
    {
        int j = (i + 1) % n;
        area += xy[2 * i] * xy[2 * j + 1] - xy[2 * j] * xy[2 * i + 1];
    }
    float sign = area < 0.0f ? -1.0f : 1.0f;
    int count = 0;
    for(int i = 0; i < n; i++)
    {
        int j = (i + 1) % n;
        float ex = xy[2 * j] - xy[2 * i], ey = xy[2 * j + 1] - xy[2 * i + 1], len = sqrtf(ex * ex + ey * ey);
        if(len <= 0.0f)
            continue;
        struct side s = {sign * ey / len, -sign * ex / len, 0};
        s.d = s.nx * xy[2 * i] + s.ny * xy[2 * i + 1];
        out[count++] = s;
    }
    return count;
}

void canvas_polygon(struct canvas* c, const float* xy, int n, color_t col)
{
    struct side side[MAX_SIDES];
    if(n < 3 || n > MAX_SIDES)
        return;
    float minx = xy[0], maxx = xy[0], miny = xy[1], maxy = xy[1];
    for(int i = 1; i < n; i++)
    {
        minx = fminf(minx, xy[2 * i]);
        maxx = fmaxf(maxx, xy[2 * i]);
        miny = fminf(miny, xy[2 * i + 1]);
        maxy = fmaxf(maxy, xy[2 * i + 1]);
    }
    int count = sides_of(xy, n, side);
    struct bounds b = clip(c, minx, miny, maxx - minx, maxy - miny);
    for(int py = b.y0; py < b.y1; py++)
    {
        uint32_t* row = c->px + (size_t)py * (size_t)c->stride;
        for(int px = b.x0; px < b.x1; px++)
        {
            float out = -1.0f;
            for(int i = 0; i < count; i++)
            {
                float d = side[i].nx * ((float)px + 0.5f) + side[i].ny * ((float)py + 0.5f) - side[i].d;
                out = d > out ? d : out;
            }
            unsigned cov = coverage(out);
            if(cov)
                blend(&row[px], col, cov);
        }
    }
}

void canvas_line(struct canvas* c, float x0, float y0, float x1, float y1, float t, color_t col)
{
    float dx = x1 - x0, dy = y1 - y0;
    float len = sqrtf(dx * dx + dy * dy);
    if(len <= 0.0f)
        return;
    float nx = -dy / len * t / 2, ny = dx / len * t / 2;
    float ux = dx / len * t / 2, uy = dy / len * t / 2;
    float quad[8] = {x0 - ux + nx, y0 - uy + ny, x1 + ux + nx, y1 + uy + ny,
                     x1 + ux - nx, y1 + uy - ny, x0 - ux - nx, y0 - uy - ny};
    canvas_polygon(c, quad, 4, col);
}

struct letter
{
    const struct canvas* c;
    const uint8_t* mask;
    int x, y, pitch, x0, x1;
    color_t col;
};

/* Most of a large letter is all ink, or none. */
static void letter_rows(const void* ctx, int y0, int y1)
{
    const struct letter* l = ctx;
    for(int y = y0; y < y1; y++)
    {
        uint32_t* row = l->c->px + (size_t)y * (size_t)l->c->stride;
        const uint8_t* m = l->mask + (size_t)(y - l->y) * (size_t)l->pitch - l->x;
        for(int x = l->x0; x < l->x1;)
        {
            int from = x;
            if(m[x] == 255)
            {
                while(x < l->x1 && m[x] == 255)
                    x++;
                fill(row + from, x - from, l->col);
                continue;
            }
            if(m[x])
                blend(&row[x], l->col, m[x]);
            x++;
        }
    }
}

void canvas_mask(struct canvas* c, int x, int y, const uint8_t* mask, int w, int h, int pitch, color_t col)
{
    struct letter l = {c, mask, x, y, pitch, (int)clampi(x, 0, c->w), (int)clampi(x + w, 0, c->w), col};
    if(l.x1 > l.x0 && col >> 24)
        crew_rows((int)clampi(y, 0, c->h), (int)clampi(y + h, 0, c->h), l.x1 - l.x0, letter_rows, &l);
}

/* An image on its way to the screen: the rows of the canvas are shared. */
struct picture
{
    const struct canvas* c;
    const uint32_t* px;
    int w, h, stride;
    int x, x0, x1; /* its left edge, and the columns it covers */
    int y;
    float fy, dh;
    int64_t first, step; /* canvas_scaled(): columns in 65536ths of its pixels */
    int alpha;
};

static void image_rows(const void* ctx, int y0, int y1)
{
    const struct picture* p = ctx;
    int n = p->x1 - p->x0;
    for(int y = y0; y < y1; y++)
    {
        const uint32_t* from = p->px + (size_t)(y - p->y) * (size_t)p->stride + (p->x0 - p->x);
        uint32_t* to = p->c->px + (size_t)y * (size_t)p->c->stride + p->x0;
        if(p->alpha >= 256)
            memcpy(to, from, (size_t)n * 4);
        else
            for(int i = 0; i < n; i++)
                to[i] = mix(to[i], from[i], (unsigned)p->alpha);
    }
}

void canvas_image(struct canvas* c, const uint32_t* px, int stride, int w, int h, int x, int y, int alpha)
{
    struct picture p = {.c = c, .px = px, .stride = stride, .x = x, .y = y, .alpha = alpha};
    p.x0 = (int)clampi(x, 0, c->w);
    p.x1 = (int)clampi(x + w, 0, c->w);
    int y0 = (int)clampi(y, 0, c->h), y1 = (int)clampi(y + h, 0, c->h);
    if(p.x1 > p.x0 && alpha > 0)
        crew_rows(y0, y1, p.x1 - p.x0, image_rows, &p);
}

static void scaled_rows(const void* ctx, int y0, int y1)
{
    const struct picture* p = ctx;
    int n = p->x1 - p->x0;
    int64_t end = ((int64_t)(p->w - 1) << 16) - 1;
    for(int y = y0; y < y1; y++)
    {
        float fy = ((float)y + 0.5f - p->fy) * (float)p->h / p->dh - 0.5f;
        fy = fy < 0.0f ? 0.0f : fy > (float)(p->h - 1) ? (float)(p->h - 1) : fy;
        int iy = (int)fy < p->h - 1 ? (int)fy : p->h - 2;
        unsigned vy = (unsigned)((fy - (float)iy) * 256.0f);
        const uint32_t *a = p->px + (size_t)iy * (size_t)p->w, *b = a + p->w;
        uint32_t* to = p->c->px + (size_t)y * (size_t)p->c->stride + p->x0;
        int64_t at = p->first;
        for(int i = 0; i < n; i++, at += p->step)
        {
            int64_t q = at < 0 ? 0 : at > end ? end : at;
            int ix = (int)(q >> 16);
            unsigned vx = (unsigned)(q >> 8 & 255);
            uint32_t v = mix(mix(a[ix], b[ix], vy), mix(a[ix + 1], b[ix + 1], vy), vx);
            to[i] = p->alpha >= 256 ? v : mix(to[i], v, (unsigned)p->alpha);
        }
    }
}

void canvas_scaled(struct canvas* c, const uint32_t* px, int w, int h, float x, float y, float dw, float dh, int alpha)
{
    if(dw < 1.0f || dh < 1.0f || alpha <= 0 || w < 2 || h < 2)
        return;
    struct picture p = {.c = c, .px = px, .w = w, .h = h, .fy = y, .dh = dh, .alpha = alpha};
    p.x0 = (int)clampi((int)floorf(x + 0.5f), 0, c->w);
    p.x1 = (int)clampi((int)floorf(x + dw + 0.5f), 0, c->w);
    int y0 = (int)clampi((int)floorf(y + 0.5f), 0, c->h), y1 = (int)clampi((int)floorf(y + dh + 0.5f), 0, c->h);
    p.step = (int64_t)((double)w / dw * 65536.0);
    p.first = (int64_t)(((double)p.x0 + 0.5 - (double)x) * w / dw * 65536.0) - 32768;
    if(p.x1 > p.x0)
        crew_rows(y0, y1, p.x1 - p.x0, scaled_rows, &p);
}

static inline uint32_t tinted(uint32_t p, color_t col, unsigned cov, int dark)
{
    unsigned r = p >> 16 & 255, g = p >> 8 & 255, b = p & 255;
    unsigned cr = col >> 16 & 255, cg = col >> 8 & 255, cb = col & 255;
    if(dark)
    {
        r += (255 - r) * cr * cov / 65025;
        g += (255 - g) * cg * cov / 65025;
        b += (255 - b) * cb * cov / 65025;
    }
    else
    {
        r -= r * (255 - cr) * cov / 65025;
        g -= g * (255 - cg) * cov / 65025;
        b -= b * (255 - cb) * cov / 65025;
    }
    return 0xff000000u | r << 16 | g << 8 | b;
}

struct tint
{
    const struct canvas* c;
    struct bounds b;
    float x, y, w, h, r;
    color_t col;
    int dark;
};

static void tint_rows(const void* ctx, int y0, int y1)
{
    const struct tint* t = ctx;
    for(int py = y0; py < y1; py++)
    {
        uint32_t* row = t->c->px + (size_t)py * (size_t)t->c->stride;
        struct bounds in = plain_part(t->b, py, t->x, t->y, t->w, t->h, t->r);
        for(int px = t->b.x0; px < t->b.x1; px++)
        {
            unsigned cov = px >= in.x0 && px < in.x1 ? 255
                                                     : coverage(sd_round_rect(px + 0.5f, py + 0.5f, t->x + t->w / 2, t->y + t->h / 2,
                                                                              t->w / 2, t->h / 2, t->r));
            if(cov)
                row[px] = tinted(row[px], t->col, cov, t->dark);
        }
    }
}

void canvas_tint(struct canvas* c, float x, float y, float w, float h, float r, color_t col, int dark)
{
    if(w <= 0.0f || h <= 0.0f)
        return;
    struct tint t = {c, clip(c, x, y, w, h), x, y, w, h, limit_radius(r, w, h), col, dark};
    if(t.b.x1 > t.b.x0)
        crew_rows(t.b.y0, t.b.y1, t.b.x1 - t.b.x0, tint_rows, &t);
}

/* How dark the shadow is that far from the sheet, in 256ths. */
static unsigned shade(float d, int size, unsigned strength)
{
    float k = 1.0f - d / (float)size;
    return k <= 0.0f ? 0 : (unsigned)(k * k * (float)strength);
}

void canvas_shadow(struct canvas* c, int x, int y, int w, int h, int size, unsigned strength)
{
    unsigned side[64];
    if(!strength || size > 64)
        return;
    for(int d = 0; d < size; d++)
        side[d] = shade((float)(d + 1), size, strength);
    int y0 = (int)clampi(y - size, 0, c->h), y1 = (int)clampi(y + h + size, 0, c->h);
    for(int py = y0; py < y1; py++)
    {
        uint32_t* row = c->px + (size_t)py * (size_t)c->stride;
        int dy = py < y ? y - py : py >= y + h ? py - (y + h) + 1 : 0;
        /* Beside the sheet, then above or below it. */
        for(int d = 1; d <= size; d++)
        {
            unsigned a = dy ? shade(sqrtf((float)(d * d + dy * dy)), size, strength) : side[d - 1];
            if(!a)
                break;
            if(x - d >= 0 && x - d < c->w)
                row[x - d] = mix(row[x - d], 0, a);
            if(x + w - 1 + d >= 0 && x + w - 1 + d < c->w)
                row[x + w - 1 + d] = mix(row[x + w - 1 + d], 0, a);
        }
        if(dy)
        {
            int x0 = (int)clampi(x, 0, c->w), x1 = (int)clampi(x + w, 0, c->w);
            for(int px = x0; px < x1; px++)
                row[px] = mix(row[px], 0, side[dy - 1]);
        }
    }
}
