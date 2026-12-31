#include "chooser.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "cards.h"
#include "font.h"
#include "i18n.h"
#include "paint.h"

#define ACROSS 3
#define DOWN   ((THEME_COUNT + ACROSS - 1) / ACROSS)
#define CARD_W 320
#define CARD_H 180
#define LARGE_W 340 /* the chosen one is a little larger */
#define LARGE_H 191
#define GAP    124
#define LEFT   ((SCREEN_W - ACROSS * CARD_W - (ACROSS - 1) * GAP) / 2)
#define TOP    174
#define ROW    274
#define NAME_Y 52 /* under a card */

/* The same in every theme. */
#define CORNER 16
#define SHADE  RGBA(0, 0, 0, 90)
#define EDGE   RGBA(0xff, 0xff, 0xff, 56)
/* The cursor: a dark line and a light one, of which one at least shows on
   anything. */
#define CURSOR_W    5.0f
#define CURSOR_AWAY 6.0f
#define CURSOR_DARK RGB(0x10, 0x13, 0x18)

static const struct card kSmall = {.w = CARD_W, .h = CARD_H, .r = CORNER, .shade = 20, .shade_col = SHADE, .line_w = 1, .line = EDGE};
static const struct card kLarge = {.w = LARGE_W, .h = LARGE_H, .r = CORNER, .shade = 20, .shade_col = SHADE, .line_w = 1, .line = EDGE};

void chooser_init(struct chooser* h, int theme)
{
    memset(h, 0, sizeof(*h));
    h->chosen = theme;
    h->x.v = (float)(theme % ACROSS);
    h->y.v = (float)(theme / ACROSS);
    h->open[theme].v = 1;
}

int chooser_press(struct chooser* h, const struct press* p)
{
    int was = h->chosen, to = was;
    switch(p->key)
    {
    case KEY_LEFT: to--; break;
    case KEY_RIGHT: to++; break;
    case KEY_UP: to -= ACROSS; break;
    case KEY_DOWN: to += ACROSS; break;
    default: break;
    }
    if(to >= 0 && to < THEME_COUNT)
        h->chosen = to;
    return h->chosen != was;
}

static int far_from(const struct chooser* h, int i)
{
    int x = i % ACROSS - h->chosen % ACROSS, y = i / ACROSS - h->chosen / ACROSS;
    return (x < 0 ? -x : x) * THEME_COUNT + (y < 0 ? -y : y) * (THEME_COUNT + 1);
}

int chooser_near(const struct chooser* h, int n)
{
    for(int i = 0; i < THEME_COUNT; i++)
    {
        int before = 0;
        for(int k = 0; k < THEME_COUNT; k++)
            before += far_from(h, k) < far_from(h, i) || (k < i && far_from(h, k) == far_from(h, i));
        if(before == n + 1) /* the nearest is itself */
            return i;
    }
    return -1;
}

int chooser_step(struct chooser* h, float dt, int calm)
{
    float x = (float)(h->chosen % ACROSS), y = (float)(h->chosen / ACROSS);
    if(calm)
        h->x = (struct spring){x, 0}, h->y = (struct spring){y, 0};
    int moved = ui_spring(&h->x, x, dt) | ui_spring(&h->y, y, dt);
    for(int i = 0; i < THEME_COUNT; i++)
    {
        if(calm)
            h->open[i] = (struct spring){i == h->chosen, 0};
        moved |= ui_spring(&h->open[i], i == h->chosen, dt);
    }
    return moved;
}

static float middle_x(float column)
{
    return LEFT + column * (CARD_W + GAP) + CARD_W / 2.0f;
}

static float middle_y(float row)
{
    return TOP + row * ROW + CARD_H / 2.0f;
}

void chooser_middle(int i, int* x, int* y)
{
    *x = (int)middle_x((float)(i % ACROSS));
    *y = (int)middle_y((float)(i / ACROSS));
}

void chooser_draw(const struct chooser* h, struct canvas* c)
{
    if(theme.matter == MATTER_GLASS || theme.matter == MATTER_SQUARES)
        ui_panel(c, LEFT - 60, TOP - 34, SCREEN_W - 2 * LEFT + 120, DOWN * ROW + 26, 32, 255);
    for(int i = 0; i < THEME_COUNT; i++)
        ui_centred(c, theme.strong, 28, (int)middle_x((float)(i % ACROSS)), TOP + i / ACROSS * ROW + CARD_H + NAME_Y, CARD_W, T(themes[i].name), i == h->chosen ? theme.text : theme.text2);
}

static void draw_look(const struct chooser* h, struct canvas* c, int i)
{
    char image[32];
    float on = h->open[i].v < 0 ? 0 : h->open[i].v, w = CARD_W + (LARGE_W - CARD_W) * on, tall = w * CARD_H / CARD_W;
    snprintf(image, sizeof(image), "look-%s.webp", themes[i].id);
    card_between(c, &kSmall, &kLarge, image, middle_x((float)(i % ACROSS)) - w / 2, middle_y((float)(i / ACROSS)) - tall / 2, w, 256);
}

void chooser_draw_looks(const struct chooser* h, struct canvas* c)
{
    for(int i = 0; i < THEME_COUNT; i++)
        if(i != h->chosen)
            draw_look(h, c, i);
    draw_look(h, c, h->chosen);
    float x = middle_x(h->x.v), y = middle_y(h->y.v), away = CURSOR_AWAY;
    for(int i = 0; i < 2; i++)
    {
        away += CURSOR_W;
        canvas_round_frame(c, x - LARGE_W / 2.0f - away, y - LARGE_H / 2.0f - away, LARGE_W + 2 * away, LARGE_H + 2 * away, CORNER + away, CURSOR_W, i ? RGB(0xff, 0xff, 0xff) : CURSOR_DARK);
    }
}
