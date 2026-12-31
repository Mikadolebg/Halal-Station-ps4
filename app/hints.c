#include "hints.h"

#include "font.h"
#include "plates.h"
#include "theme.h"

#define SIZE    32
#define TEXT_PX 25
#define GAP     11 /* between a button and its label */
#define APART   36 /* between two hints */

static const char* words_of(enum glyph g)
{
    return g == G_L1 ? "L1" : g == G_R1 ? "R1" : g == G_OPTIONS ? "OPTIONS" : 0;
}

static int g_circle;

void hints_confirm_with_circle(int yes)
{
    g_circle = yes;
}

static int words_px(int size)
{
    return size * 48 / 100;
}

int hint_glyph_width(enum glyph g, int size)
{
    const char* t = words_of(g);
    if(g == G_NONE)
        return 0;
    if(!t)
        return g == G_SIDE ? size * 14 / 10 : size;
    int w = font_width(FONT_MEDIUM, words_px(size), t) + size * 6 / 10;
    return w < size ? size : w;
}

/* An arrow head: 0 up, 1 right, 2 down, 3 left. */
static void head(struct canvas* c, float cx, float cy, float r, int dir, color_t col)
{
    static const float unit[4][6] = {{0, -1, 1, .7f, -1, .7f}, {1, 0, -.7f, 1, -.7f, -1}, {0, 1, -1, -.7f, 1, -.7f}, {-1, 0, .7f, -1, .7f, 1}};
    float p[6];
    for(int i = 0; i < 6; i++)
        p[i] = (i % 2 ? cy : cx) + r * unit[dir][i];
    canvas_polygon(c, p, 3, col);
}

static void sign(struct canvas* c, enum glyph g, float cx, float cy, float s, color_t col)
{
    float t = s * .085f, r = s * .27f;
    if(g_circle && (g == G_CROSS || g == G_CIRCLE))
        g = g == G_CROSS ? G_CIRCLE : G_CROSS;
    switch(g)
    {
    case G_CROSS:
        canvas_line(c, cx - s * .19f, cy - s * .19f, cx + s * .19f, cy + s * .19f, t, col);
        canvas_line(c, cx - s * .19f, cy + s * .19f, cx + s * .19f, cy - s * .19f, t, col);
        break;
    case G_CIRCLE: canvas_ring(c, cx, cy, s * .25f, t, col); break;
    case G_SQUARE: canvas_round_frame(c, cx - s * .2f, cy - s * .2f, s * .4f, s * .4f, s * .04f, t, col); break;
    case G_TRIANGLE:
        canvas_line(c, cx, cy - r, cx + r * .9f, cy + r * .55f, t, col);
        canvas_line(c, cx + r * .9f, cy + r * .55f, cx - r * .9f, cy + r * .55f, t, col);
        canvas_line(c, cx - r * .9f, cy + r * .55f, cx, cy - r, t, col);
        break;
    case G_SIDE:
        head(c, cx - s * .26f, cy, s * .15f, 3, col);
        head(c, cx + s * .26f, cy, s * .15f, 1, col);
        break;
    default:
        head(c, cx, cy - s * .19f, s * .14f, 0, col);
        head(c, cx, cy + s * .19f, s * .14f, 2, col);
        break;
    }
}

/* The same signs on a grid of eleven by eleven. */
#define CELLS 11

static void squares(struct canvas* c, enum glyph g, int size, int x, int cy, color_t col)
{
    static const char* const kSigns[][CELLS] = {
        [G_CROSS] = {"  XXXXXXX  ", " X       X ", "X         X", "X  X   X  X", "X   X X   X", "X    X    X", "X   X X   X", "X  X   X  X", "X         X", " X       X ", "  XXXXXXX  "},
        [G_CIRCLE] = {"  XXXXXXX  ", " X       X ", "X         X", "X   XXX   X", "X  X   X  X", "X  X   X  X", "X  X   X  X", "X   XXX   X", "X         X", " X       X ", "  XXXXXXX  "},
        [G_SQUARE] = {"  XXXXXXX  ", " X       X ", "X         X", "X  XXXXX  X", "X  X   X  X", "X  X   X  X", "X  X   X  X", "X  XXXXX  X", "X         X", " X       X ", "  XXXXXXX  "},
        [G_TRIANGLE] = {"  XXXXXXX  ", " X       X ", "X         X", "X    X    X", "X   X X   X", "X   X X   X", "X  X   X  X", "X  XXXXX  X", "X         X", " X       X ", "  XXXXXXX  "},
        [G_SIDE] = {"           ", "           ", "   X   X   ", "  XX   XX  ", " XXX   XXX ", "XXXX   XXXX", " XXX   XXX ", "  XX   XX  ", "   X   X   ", "           ", "           "},
        [G_UPRIGHT] = {"     X     ", "    XXX    ", "   XXXXX   ", "  XXXXXXX  ", "           ", "           ", "           ", "  XXXXXXX  ", "   XXXXX   ", "    XXX    ", "     X     "},
    };
    if(g_circle && (g == G_CROSS || g == G_CIRCLE))
        g = g == G_CROSS ? G_CIRCLE : G_CROSS;
    int s = (size + CELLS / 2) / CELLS, y = cy - s * CELLS / 2;
    x += (hint_glyph_width(g, size) - s * CELLS) / 2;
    for(int i = 0; i < CELLS * CELLS; i++)
        if(kSigns[g][i / CELLS][i % CELLS] == 'X')
            canvas_rect(c, x + i % CELLS * s, y + i / CELLS * s, s, s, col);
}

static void key_of_squares(struct canvas* c, int x, int cy, int w, int size, color_t col)
{
    int s = 3, y = cy - size / 2;
    canvas_rect(c, x + s, y, w - 2 * s, s, col);
    canvas_rect(c, x + s, y + size - s, w - 2 * s, s, col);
    canvas_rect(c, x, y + s, s, size - 2 * s, col);
    canvas_rect(c, x + w - s, y + s, s, size - 2 * s, col);
}

int hint_glyph(struct canvas* c, enum glyph g, int size, int x, int cy, color_t col)
{
    if(g == G_NONE)
        return 0;
    int w = hint_glyph_width(g, size), large = theme.matter == MATTER_SQUARES;
    if(large && !words_of(g))
    {
        squares(c, g, size, x, cy, col);
        return w;
    }
    float s = (float)size, line = s * .062f < 1.5f ? 1.5f : s * .062f;
    if(large)
        key_of_squares(c, x, cy, w, size, col);
    else
        canvas_round_frame(c, (float)x, (float)cy - s / 2, (float)w, s, s / 2, line, col);
    const char* t = words_of(g);
    if(t)
    {
        int px = words_px(size);
        font_draw(c, FONT_MEDIUM, px, x + (w - font_width(FONT_MEDIUM, px, t)) / 2, cy + px * 36 / 100, t, col);
    }
    else
        sign(c, g, (float)x + (float)w / 2, (float)cy, s, col);
    return w;
}

void hints_row(struct canvas* c, const struct hint* h, int n, int right, int cy, int max_w)
{
    int w = 0, fit = 0;
    for(; fit < n; fit++)
    {
        int more = (fit ? APART : 0) + hint_glyph_width(h[fit].a, SIZE) + GAP + font_width(theme.body, TEXT_PX, h[fit].label);
        if(w + more > max_w)
            break;
        w += more;
    }
    int x = right - w;
    if(theme.matter == MATTER_GLASS && fit)
        plates_glass(c, (float)x - 28, (float)cy - 29, (float)w + 56, 58, 29, theme.panel, 256);
    for(int i = 0; i < fit; i++)
    {
        x += hint_glyph(c, h[i].a, SIZE, x, cy, theme.text2) + GAP;
        x += font_draw(c, theme.body, TEXT_PX, x, cy + TEXT_PX * 36 / 100, h[i].label, theme.text2) + APART;
    }
}
