/* The screen of the apps, as each theme lays it out. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "cards.h"
#include "font.h"
#include "home_parts.h"
#include "i18n.h"
#include "paint.h"
#include "plates.h"
#include "theme.h"

/* The card of a picture, as the theme edges it. */
static struct card picture_card(int w, int h, float r)
{
    return (struct card){.w = w, .h = h, .r = ui_round(r), .shade = theme.shade_far, .shade_col = theme.shade, .line_w = theme.edge_w, .line = theme.edge};
}

static void draw_pictures(const struct home* h, struct canvas* c, float slide)
{
    struct hero o[2];
    struct box b = home_picture_box();
    struct card k = picture_card((int)b.w, (int)b.h, 26);
    for(int i = 0, n = home_heroes(h, o); i < n; i++)
        home_picture(h, &o[i], c, &k, b.x, b.y, slide);
}

static void draw_columns(const struct home* h, struct canvas* c, const struct column* k)
{
    struct hero o[2];
    for(int i = 0, n = home_heroes(h, o); i < n; i++)
        home_column(h, &o[i], c, k);
}

/* ------------------------------------------------------------------ */

/* Day: the app on the left, its picture on the right, its card floating. */
static void draw_day(const struct home* h, struct canvas* c, int picture)
{
    static const struct column words = {.x = SAFE_X, .foot = 778, .w = 640, .title_px = 104, .title_lines = 2, .line_px = 31, .line_most = 3, .icon = 108};
    static const struct dock dock = {.x = SAFE_X, .y = 920, .size = 108, .big = 136, .gap = 26, .round = 23, .shade = 16};
    if(picture)
        draw_pictures(h, c, 160);
    draw_columns(h, c, &words);
    home_dock(h, c, &dock);
}

/* Cinema: the picture is the wall (app/plates.c), and the apps are films. */
static void draw_cinema(const struct home* h, struct canvas* c)
{
    static const struct column words = {.x = SAFE_X, .foot = 716, .w = 580, .title_px = 116, .title_lines = 2, .line_px = 31, .line_most = 3};
    static const struct dock dock = {.x = SAFE_X, .y = 892, .size = 158, .big = 190, .gap = 26, .round = 9, .shade = 18, .wide = 1};
    draw_columns(h, c, &words);
    home_dock(h, c, &dock);
}

/* Living room: the app is on the television, its words on the wall under
   it, never over the picture; the apps stand on the furniture. */
#define FURNITURE_Y 974
#define WALL_Y      730

static void draw_room(const struct home* h, struct canvas* c)
{
    static const struct dock dock = {.x = ROOM_TV_X + 6, .y = FURNITURE_Y, .size = 104, .big = 124, .gap = 26, .round = 21, .shade = 10, .stand = 1, .room = 690};
    struct hero o[2];
    for(int i = 0, n = home_heroes(h, o); i < n; i++)
    {
        char state[256];
        const struct catalog_app* a = o[i].app;
        int rtl = ui_rtl();
        float w = home_buttons(h, &o[i], NULL, 0, 0, ROOM_TV_W / 2.0f, 0, 0), room = ROOM_TV_W - w - 40, slide = o[i].far * 60;
        float words = (rtl ? ROOM_TV_X + ROOM_TV_W - room : ROOM_TV_X) + slide, up = (1 - ui_ease(h->risen)) * 30;
        home_buttons(h, &o[i], c, (rtl ? ROOM_TV_X : ROOM_TV_X + ROOM_TV_W - w) + slide, WALL_Y + up, w, 0, 0);
        home_name(c, a->name, theme.title, 50, 1, words, WALL_Y + 38 + up, room, 0, faded(theme.text, o[i].alpha));
        color_t col = ui_state(a, &o[i].s, state, sizeof(state));
        int failed = o[i].s.task == TASK_FAILED;
        ui_begin(c, theme.body, 24, (int)words, (int)(WALL_Y + 74 + up), (int)room, failed ? state : a->line, faded(failed ? col : theme.text2, o[i].alpha));
    }
    home_dock(h, c, &dock);
}

/* Paper: a list of contents, which opens where one is. */
#define PAGE_Y     196
#define ENTRY_H    98
#define ENTRY_MORE 236
#define PAGE_W     700

static void draw_entry(const struct home* h, struct canvas* c, int i, float top, float open, float high)
{
    const struct catalog_app* a = &shelf_catalog()->apps[i];
    char text[256];
    int rtl = ui_rtl(), alpha = (int)(ui_ease(open * 2 - 1) * 255), y = (int)floorf(top);
    struct hero o = {.i = i, .app = a, .alpha = alpha};
    struct canvas part = paint_part(c, 0, 0, c->w, y + (int)high); /* what is not open yet is cut */
    shelf_look(i, &o.s);
    canvas_rect(&part, SAFE_X, y, PAGE_W, 2, theme.line);
    snprintf(text, sizeof(text), "%d", i + 1);
    font_draw(&part, FONT_ITALIC, 30, rtl ? SAFE_X + PAGE_W - 40 : SAFE_X, y + 66, text, theme.tint);
    int x = rtl ? SAFE_X : SAFE_X + 70, w = PAGE_W - 70;
    home_name(&part, a->name, FONT_SERIF, 74, 1, (float)x, (float)y + 74, (float)w, 0, sprite_mix(faded(theme.text, 105), theme.text, (unsigned)((open < 0 ? 0 : open > 1 ? 1 : open) * 256)));
    if(alpha <= 0)
        return;
    struct para p;
    para_cut(&p, FONT_TEXT, 28, a->line, w, 2);
    y += 124;
    ui_para(&part, &p, FONT_TEXT, 28, x, y, w, 38, faded(theme.text, alpha));
    y += p.n * 38;
    ui_state(a, &o.s, text, sizeof(text));
    ui_begin(&part, FONT_ITALIC, 25, x, y + 6, w, text, faded(o.s.task == TASK_FAILED ? theme.bad : theme.text2, alpha));
    home_buttons(h, &o, &part, (float)x, (float)y + 32, (float)w, 0, 1);
}

static void draw_paper(const struct home* h, struct canvas* c, int picture)
{
    int n = shelf_catalog()->napps;
    float y = PAGE_Y, all = (float)n * ENTRY_H + ENTRY_MORE, room = 1000 - PAGE_Y;
    canvas_rect(c, SAFE_X, 138, SCREEN_W - 2 * SAFE_X, 4, theme.text);
    canvas_rect(c, SAFE_X, 146, SCREEN_W - 2 * SAFE_X, 1, theme.text);
    if(all > room)
        y -= (all - room) * h->at.v / (float)(n - 1);
    struct canvas page = paint_part(c, 0, PAGE_Y - 4, c->w, (int)room);
    for(int i = 0; i < n; i++)
    {
        float open = h->open[i].v, high = ENTRY_H + ENTRY_MORE * (open < 0 ? 0 : open);
        if(y + high > PAGE_Y && y < PAGE_Y + room)
            draw_entry(h, &page, i, y - PAGE_Y + 4, open, high);
        y += high;
    }
    struct hero o[2];
    struct box b = home_picture_box();
    if(picture)
        draw_pictures(h, c, 60);
    for(int i = 0, k = home_heroes(h, o); i < k; i++)
        if(o[i].app->nscreens)
            ui_begin(c, FONT_ITALIC, 27, (int)b.x, (int)(b.y + b.h) + 50, (int)b.w, o[i].app->screens[h->slide[o[i].i] % o[i].app->nscreens].says, faded(theme.text2, o[i].alpha));
}

/* Glass: a pane for the words, another for the apps. */
static void draw_glass(const struct home* h, struct canvas* c, int picture)
{
    static const struct column words = {.x = SAFE_X + 58, .foot = 776, .w = 580, .title_px = 88, .title_lines = 2, .line_px = 30, .line_most = 3, .icon = 112};
    static const struct dock dock = {.x = SCREEN_W / 2, .y = 922, .middle = 1, .size = 96, .big = 112, .gap = 28, .round = 23, .shade = 8};
    if(picture)
        draw_pictures(h, c, 160);
    float up = (1 - ui_ease(h->risen)) * 40, w = home_dock_width(h, &dock) + 68;
    ui_panel(c, SAFE_X, 168 + up, 696, 664, 32, 255);
    w = w > SCREEN_W - 40 ? SCREEN_W - 40 : w;
    ui_panel(c, (SCREEN_W - w) / 2, 846 + up, w, 160, 28, 255);
    draw_columns(h, c, &words);
    home_dock(h, c, &dock);
}

/* 8-bit: the apps are blocks that stand on the ground; the chosen one is
   the largest. Everything stays on the grid but their icons, which are
   shown as they are: one has letters in it. */
#define GRID     6
#define GROUND_Y 912
#define SMALL    144 /* a block that waits, */
#define LARGE    240 /* and the chosen one */

static float on_grid(float v)
{
    return floorf(v / GRID + 0.5f) * GRID;
}

static void draw_block(const struct catalog_app* a, struct canvas* c, float x, float y, int side)
{
    static const struct card small = {.w = SMALL, .h = SMALL}, large = {.w = LARGE, .h = LARGE};
    canvas_rect(c, (int)x - GRID, (int)y, side + 2 * GRID, side, RGB(0x14, 0x10, 0x2c));
    canvas_rect(c, (int)x, (int)y - GRID, side, side + 2 * GRID, RGB(0x14, 0x10, 0x2c));
    if(!a->icon)
    {
        canvas_rect(c, (int)x, (int)y, side, side, a->color);
        return;
    }
    card_between(c, &small, &large, a->icon, x, y, (float)side, 256);
}

static void draw_blocks(const struct home* h, struct canvas* c)
{
    int n = shelf_catalog()->napps;
    for(int i = 0; i < n; i++)
    {
        const struct catalog_app* a = &shelf_catalog()->apps[i];
        struct shelf_app s;
        float far = (float)i - h->at.v, near = fabsf(far) < 1 ? 1 - fabsf(far) : 0, t = home_risen(h, i);
        int side = (int)on_grid(SMALL + (LARGE - SMALL) * near);
        /* A small jump each time one is chosen. */
        float x = on_grid(SCREEN_W / 2 + far * 330 - (float)side / 2), hop = i == h->chosen ? sinf(near * 3.1416f) * 54 : 0;
        float y = on_grid(GROUND_Y - (float)side - hop + (1 - t) * 420);
        if(x > SCREEN_W || x < -400)
            continue;
        draw_block(a, c, x, y, side);
        shelf_look(i, &s);
        if(ui_at_work(&s))
        {
            int w = (int)on_grid((float)(side - 4 * GRID) * ui_part(&s));
            canvas_rect(c, (int)x, (int)y + side + 2 * GRID, side, 5 * GRID, RGB(0x14, 0x10, 0x2c));
            canvas_rect(c, (int)x + GRID, (int)y + side + 3 * GRID, w, 3 * GRID, theme.tint);
        }
    }
}

static void draw_pixel(const struct home* h, struct canvas* c)
{
    static const struct column words = {.x = 468, .foot = 578, .w = 984, .title_px = 96, .title_lines = 1, .line_px = 30, .line_most = 2, .centred = 1};
    float up = on_grid((1 - ui_ease(h->risen)) * -300);
    ui_panel(c, 420, 180 + up, 1080, 456, 0, 255);
    draw_blocks(h, c);
    struct hero o[2];
    for(int i = 0, n = home_heroes(h, o); i < n; i++)
        if(fabsf(o[i].far) < 0.5f)
        {
            o[i].far = 0; /* the words change at once */
            o[i].alpha = h->risen > 0.9f ? 255 : 0;
            home_column(h, &o[i], c, &words);
        }
}

/* Summit: almost nothing over the mountains. */
static void draw_summit(const struct home* h, struct canvas* c)
{
    static const struct column words = {.x = SAFE_X, .foot = 984, .w = 1060, .title_px = 148, .title_lines = 1, .line_px = 31, .line_most = 1};
    static const struct dock dock = {.x = SCREEN_W - SAFE_X, .y = 870, .right = 1, .size = 96, .big = 120, .gap = 24, .round = 23, .shade = 14, .room = 620};
    draw_columns(h, c, &words);
    home_dock(h, c, &dock);
}

/* Poster: the name, as large as it can be. */
static void draw_poster(const struct home* h, struct canvas* c, int picture)
{
    static const struct dock dock = {.x = SAFE_X, .y = 934, .size = 92, .big = 116, .gap = 36, .round = 0, .room = 880};
    struct hero o[2];
    if(picture)
        draw_pictures(h, c, 700);
    for(int i = 0, n = home_heroes(h, o); i < n; i++)
    {
        char state[256];
        struct para p;
        float x = SAFE_X + o[i].far * 700;
        color_t ink = faded(theme.text, o[i].alpha);
        const char* name = o[i].app->name;
        home_name(c, name, FONT_POSTER, strchr(name, ' ') ? 232 : 460, 2, x - 10, 516, SCREEN_W - 2 * SAFE_X, 0, ink);
        para_cut(&p, theme.body, 34, o[i].app->line, 860, 2);
        ui_para(c, &p, theme.body, 34, (int)x, 650, 860, 46, ink);
        ui_state(o[i].app, &o[i].s, state, sizeof(state));
        ui_begin(c, FONT_REGULAR, 27, (int)x, 650 + p.n * 46 + 4, 860, state, faded(o[i].s.task == TASK_FAILED ? theme.bad : theme.text, o[i].alpha));
        home_buttons(h, &o[i], c, x, 650.0f + (float)p.n * 46 + 32, 860, 0, 1);
    }
    home_dock(h, c, &dock);
}

/* Waves: the name in the middle of them, made of the signs of the buttons,
   and the apps in a row under it. */
static void draw_waves(const struct home* h, struct canvas* c)
{
    static const struct dock dock = {.x = SCREEN_W / 2, .y = 874, .middle = 1, .size = 136, .big = 176, .gap = 34, .round = 9, .shade = 26};
    enum { MIDDLE = SCREEN_W / 2, WIDTH = 1560 };
    struct hero o[2];
    float up = (1 - ui_ease(h->risen)) * 40;
    for(int i = 0, n = home_heroes(h, o); i < n; i++)
    {
        char state[256];
        float slide = o[i].far * 260, x = MIDDLE - WIDTH / 2 + slide, y = 408 + up;
        int cx = (int)(MIDDLE + slide), failed = o[i].s.task == TASK_FAILED;
        color_t col = ui_state(o[i].app, &o[i].s, state, sizeof(state));
        home_name(c, o[i].app->name, theme.title, 216, 1, x, y, WIDTH, 1, faded(theme.text, o[i].alpha));
        ui_centred(c, theme.body, 33, cx, (int)y + 84, WIDTH, o[i].app->line, faded(theme.text, o[i].alpha));
        ui_centred(c, theme.body, 26, cx, (int)y + 134, WIDTH, state, faded(failed ? col : theme.text2, o[i].alpha));
        home_buttons(h, &o[i], c, x, y + 178, WIDTH, 1, 1);
    }
    home_dock(h, c, &dock);
}

struct box home_picture_box(void)
{
    switch(theme_used())
    {
    case THEME_CINEMA: return (struct box){FILM_X, FILM_Y, FILM_W, FILM_H, 10};
    case THEME_ROOM: return (struct box){ROOM_TV_X, ROOM_TV_Y, ROOM_TV_W, ROOM_TV_H, 4};
    case THEME_PAPER: return (struct box){864, 196, 960, 540, 0};
    case THEME_GLASS: return (struct box){852, 214, 972, 547, ui_round(26)};
    case THEME_PIXEL: return (struct box){840, 672, 240, 240, 0};
    case THEME_SUMMIT: return (struct box){1500, 780, 240, 135, ui_round(20)};
    case THEME_POSTER: return (struct box){1056, 562, 768, 432, 0};
    case THEME_WAVES: return (struct box){840, 800, 240, 135, ui_round(20)};
    default: return (struct box){800, 216, 1024, 576, ui_round(26)};
    }
}

void home_draw(const struct home* h, struct canvas* c, int picture)
{
    switch(theme_used())
    {
    case THEME_CINEMA: draw_cinema(h, c); break;
    case THEME_ROOM: draw_room(h, c); break;
    case THEME_PAPER: draw_paper(h, c, picture); break;
    case THEME_GLASS: draw_glass(h, c, picture); break;
    case THEME_PIXEL: draw_pixel(h, c); break;
    case THEME_SUMMIT: draw_summit(h, c); break;
    case THEME_POSTER: draw_poster(h, c, picture); break;
    case THEME_WAVES: draw_waves(h, c); break;
    default: draw_day(h, c, picture); break;
    }
}
