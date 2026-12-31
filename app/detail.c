#include "detail.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "cards.h"
#include "font.h"
#include "i18n.h"
#include "maker.h"
#include "paint.h"
#include "theme.h"
#include "ui.h"

#define PICTURE_X SAFE_X
#define PICTURE_Y 176
#define PICTURE_W 1120
#define PICTURE_H 630
#define APART     56 /* between two pictures */

#define WORDS_X  1290
#define WORDS_W  534
#define HEAD     96
#define TEXT_Y   306
#define TEXT_H   500
#define BUTTON_Y 838
#define SPREAD   34 /* of the panel around the words, in the themes that need one */

#define IN_S      0.42f
#define SCROLL_BY 120.0f
#define STICK_BY  1100.0f /* pixels a second */

void detail_enter(struct detail* d, int app, int screen, struct box from)
{
    *d = (struct detail){.open = 1, .app = app, .from = from, .screen = screen, .at = {(float)screen, 0}};
}

void detail_leave(struct detail* d)
{
    d->open = 0;
}

void detail_moved(struct detail* d, int app)
{
    int last = shelf_catalog()->apps[app].nscreens - 1;
    last = last < 0 ? 0 : last;
    d->app = app;
    d->screen = d->screen > last ? last : d->screen;
    d->at = (struct spring){(float)d->screen, 0};
    d->measured = 0;
}

int detail_covers(const struct detail* d)
{
    return d->in > 0.5f;
}

static const struct catalog_app* app_of(const struct detail* d)
{
    const struct catalog* cat = shelf_catalog();
    return d->app < cat->napps ? &cat->apps[d->app] : NULL;
}

enum detail_wish detail_press(struct detail* d, const struct press* p)
{
    const struct catalog_app* a = app_of(d);
    struct shelf_app s;
    if(!a)
        return DETAIL_NOTHING;
    shelf_look(d->app, &s);
    switch(p->key)
    {
    case KEY_LEFT: d->screen -= d->screen > 0; break;
    case KEY_RIGHT: d->screen += d->screen < a->nscreens - 1; break;
    case KEY_UP: d->goal -= SCROLL_BY; break;
    case KEY_DOWN: d->goal += SCROLL_BY; break;
    case KEY_CROSS: return p->repeat ? DETAIL_NOTHING : DETAIL_DEED;
    case KEY_TRIANGLE: return p->repeat || !s.here || ui_at_work(&s) ? DETAIL_NOTHING : DETAIL_REMOVE;
    case KEY_SQUARE: return p->repeat || !a->ncompanions ? DETAIL_NOTHING : DETAIL_COMPANIONS;
    case KEY_CIRCLE: detail_leave(d); break;
    default: break;
    }
    return DETAIL_NOTHING;
}

/* ------------------------------------------------------------------ */

/* The words that go up and down, in a view of their own: their height. */
static int draw_words(const struct catalog_app* a, const struct shelf_app* s, struct canvas* c, int x, int y)
{
    char text[256];
    struct para p;
    int y0 = y, rtl = ui_rtl(), w = WORDS_W;
    y += 28;
    if(s->task == TASK_FAILED)
    {
        color_t col = ui_state(a, s, text, sizeof(text));
        para_cut(&p, theme.strong, 25, text, w, 4);
        ui_para(c, &p, theme.strong, 25, x, y, w, 36, col);
        y += p.n * 36 + 18;
    }
    para_cut(&p, theme.body, 27, a->about, w, PARA_LINES);
    ui_para(c, &p, theme.body, 27, x, y, w, 40, theme.text);
    y += p.n * 40 + 22;
    for(int i = 0; i < a->nfeatures; i++)
    {
        para_cut(&p, theme.body, 25, a->features[i], w - 42, 4);
        ui_sign(c, SIGN_CHECK, rtl ? (float)(x + w - 12) : (float)(x + 12), (float)y - 9, 26, theme.good);
        ui_para(c, &p, theme.body, 25, rtl ? x : x + 42, y, w - 42, 36, theme.text2);
        y += p.n * 36 + 12;
    }
    if(s->offer.notes[0])
    {
        snprintf(text, sizeof(text), T("detail.new"), s->offer.version);
        ui_begin(c, theme.strong, 28, x, y += 30, w, text, theme.text);
        /* GitHub's notes are in English: they read from the left. */
        para_cut(&p, theme.body, 24, s->offer.notes, w, PARA_LINES);
        para_draw(&p, c, theme.body, 24, x, y += 42, w, 35, theme.text2);
        y += p.n * 35;
    }
    snprintf(text, sizeof(text), "github.com/%s", a->repo);
    font_draw_fit(c, theme.body, 23, x, y += 22, w, text, theme.text2);
    return y - y0 + 20;
}

static int words_height(struct detail* d)
{
    static struct canvas none; /* nothing is drawn in it */
    struct shelf_app s;
    const struct catalog_app* a = app_of(d);
    if(!a)
        return 0;
    shelf_look(d->app, &s);
    /* What it depends on: measuring all the words takes a while. */
    long long key = (((((((long long)s.task * 8 + s.trouble) * 1000 + s.build) * 1000 + s.offer.build) * 32 + i18n_in_use()) * 16 + theme_used()) * 32 + d->app) * 2 + 1;
    if(d->measured != key)
    {
        d->measured = key;
        d->height = draw_words(a, &s, &none, 0, 0);
    }
    return d->height;
}

int detail_step(struct detail* d, float stick, float dt, int calm)
{
    float was = d->in, step = calm ? 1.0f : dt / IN_S;
    d->in = d->open ? d->in + step : d->in - step * 1.25f;
    d->in = d->in < 0 ? 0 : d->in > 1 ? 1 : d->in;
    int moved = d->in != was;
    if(d->in <= 0)
        return moved;
    if(calm)
        d->at = (struct spring){(float)d->screen, 0};
    moved |= ui_spring(&d->at, (float)d->screen, dt);
    d->goal += stick * STICK_BY * dt;
    float most = (float)(words_height(d) - TEXT_H);
    most = most < 0 ? 0 : most;
    d->goal = d->goal < 0 ? 0 : d->goal > most ? most : d->goal;
    return moved | ui_approach(&d->scroll, d->goal, dt);
}

/* ------------------------------------------------------------------ */

static struct card card_of_picture(void)
{
    return (struct card){.w = PICTURE_W, .h = PICTURE_H, .r = ui_round(22), .shade = theme.shade_far * 2 / 3, .shade_col = theme.shade, .line_w = theme.edge_w, .line = theme.edge};
}

static void draw_strip(const struct detail* d, const struct catalog_app* a, struct canvas* c)
{
    struct card k = card_of_picture();
    if(!a->nscreens && a->icon) /* an app without pictures shows its icon */
    {
        k.whole = 1;
        card_lay_over(c, &k, a->icon, PICTURE_X, PICTURE_Y, 256, theme.line);
        return;
    }
    struct canvas view = paint_part(c, 0, 0, WORDS_X - SPREAD - 6, c->h);
    for(int i = 0; i < a->nscreens; i++)
    {
        float x = PICTURE_X + ((float)i - d->at.v) * (PICTURE_W + APART);
        if(x < -PICTURE_W - 2 * APART || x > WORDS_X + PICTURE_W)
            card_expect(&k, a->screens[i].image);
        else
            card_lay_over(&view, &k, a->screens[i].image, x, PICTURE_Y, 256, theme.line);
    }
}

/* What the picture shows, and which one it is. */
static void draw_caption(const struct detail* d, const struct catalog_app* a, struct canvas* c)
{
    int y = PICTURE_Y + PICTURE_H + 58, rtl = ui_rtl();
    if(!a->nscreens)
        return;
    float all = (float)(a->nscreens - 1) * 24 + 34, x = rtl ? PICTURE_X : PICTURE_X + PICTURE_W - all;
    if(theme.matter == MATTER_GLASS)
        ui_panel(c, PICTURE_X - 28, (float)y - 40, PICTURE_W + 56, 62, 21, 255);
    for(int i = 0; i < a->nscreens; i++)
    {
        float far = fabsf((float)i - d->at.v), on = far < 1 ? 1 - far : 0, w = 10 + 24 * on;
        canvas_round_rect(c, x, (float)y - 14, w, 10, theme.round > 0 ? 5 : 0, sprite_mix(faded(theme.text, 90), theme.text, (unsigned)(on * 256)));
        x += w + 14;
    }
    ui_begin(c, theme.matter == MATTER_INK ? FONT_ITALIC : theme.body, 28, rtl ? PICTURE_X + (int)all + 40 : PICTURE_X, y, PICTURE_W - (int)all - 40, a->screens[d->screen].says, theme.text);
}

/* What is said fades at the end it goes on past: the ground is kept
   before, and comes back over the words. */
#define FADE 44

static void keep_ground(const struct canvas* view, int y, uint32_t* kept)
{
    for(int i = 0; i < FADE; i++)
        memcpy(kept + i * WORDS_W, view->px + (size_t)(y + i) * (size_t)view->stride + WORDS_X, WORDS_W * 4);
}

static void fade_to_ground(struct canvas* view, int y, const uint32_t* kept, int down)
{
    for(int i = 0; i < FADE; i++)
        canvas_image(view, kept + i * WORDS_W, WORDS_W, WORDS_W, 1, WORDS_X, y + i, 256 * (down ? i + 1 : FADE - i) / FADE);
}

static void draw_text(const struct detail* d, const struct catalog_app* a, const struct shelf_app* s, struct canvas* c)
{
    static uint32_t top[FADE * WORDS_W], foot[FADE * WORDS_W];
    struct canvas view = paint_part(c, 0, TEXT_Y, c->w, TEXT_H);
    keep_ground(&view, 0, top);
    keep_ground(&view, TEXT_H - FADE, foot);
    int height = draw_words(a, s, &view, WORDS_X, -(int)(d->scroll + 0.5f));
    if(height <= TEXT_H)
        return;
    if(d->scroll > 1)
        fade_to_ground(&view, 0, top, 0);
    if(d->scroll < (float)(height - TEXT_H) - 1)
        fade_to_ground(&view, TEXT_H - FADE, foot, 1);
    float part = (float)TEXT_H / (float)height, at = d->scroll / (float)height;
    canvas_round_rect(c, WORDS_X + WORDS_W + 16, TEXT_Y + at * TEXT_H, 4, part * TEXT_H, 2, faded(theme.text, 110));
}

static void draw_head(const struct catalog_app* a, const struct shelf_app* s, struct canvas* c)
{
    char text[256];
    struct card k = {.w = HEAD, .h = HEAD, .r = ui_round(21), .shade = theme.shade_far / 4, .shade_col = theme.shade, .line_w = theme.edge_w > 2 ? 2 : theme.edge_w, .line = theme.edge};
    int rtl = ui_rtl(), x = rtl ? WORDS_X : WORDS_X + HEAD + 26, w = WORDS_W - HEAD - 26;
    if(a->icon)
        card_lay_over(c, &k, a->icon, (float)(rtl ? WORDS_X + WORDS_W - HEAD : WORDS_X), PICTURE_Y, 256, theme.line);
    int px = 50;
    while(px > 30 && font_width(theme.title, px, a->name) > w)
        px -= 2;
    ui_begin(c, theme.title, px, x, PICTURE_Y + 46, w, a->name, theme.text);
    color_t col = ui_state(a, s, text, sizeof(text));
    ui_begin(c, theme.body, 24, x, PICTURE_Y + 86, w, s->task == TASK_FAILED ? T("trouble.refused") : text, col);
}

static void draw_buttons(const struct catalog_app* a, const struct shelf_app* s, struct canvas* c)
{
    char label[160];
    enum deed deed = ui_deed(a, s);
    int works = ui_at_work(s);
    ui_deed_label(deed, s, label, sizeof(label));
    float w = WORDS_W, x = WORDS_X;
    if(a->ncompanions)
    {
        float other = (float)ui_button_width(G_SQUARE, T("tab.mates"));
        other = other > 270 ? 270 : other;
        ui_button(c, G_SQUARE, T("tab.mates"), x + w - other, BUTTON_Y, other, 0, -1, 255);
        w -= other + 16;
    }
    enum glyph g = deed == DEED_NONE || deed == DEED_CANCEL ? G_NONE : G_CROSS;
    ui_shorten(label, g, w);
    ui_button(c, g, label, x, BUTTON_Y, w, deed != DEED_NONE || works, works ? ui_part(s) : -1, 255);
}

void detail_draw(const struct detail* d, struct canvas* c)
{
    const struct catalog_app* a = app_of(d);
    struct shelf_app s;
    if(!a)
        return;
    shelf_look(d->app, &s);
    if(d->in >= 1)
        draw_strip(d, a, c);
    draw_caption(d, a, c);
    if(theme.matter == MATTER_GLASS || theme.matter == MATTER_SQUARES)
        ui_panel(c, WORDS_X - SPREAD, PICTURE_Y - SPREAD, WORDS_W + 2 * SPREAD - 6, BUTTON_Y + BUTTON_H + SPREAD - (PICTURE_Y - SPREAD), 22, 255);
    draw_head(a, &s, c);
    draw_text(d, a, &s, c);
    draw_buttons(a, &s, c);
}

static float between(float a, float b, float t)
{
    return a + (b - a) * t;
}

void detail_draw_flight(const struct detail* d, struct canvas* c)
{
    const struct catalog_app* a = app_of(d);
    if(!a || !a->nscreens || d->in <= 0 || d->in >= 1)
        return;
    float t = ui_ease(d->in);
    struct box f = d->from;
    struct card k = card_of_picture();
    /* It is the card it becomes, from the start: both have the same shape. */
    card_between(c, &k, &k, a->screens[d->screen].image, between(f.x, PICTURE_X, t), between(f.y, PICTURE_Y, t), between(f.w, PICTURE_W, t), 256);
}
