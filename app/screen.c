/* What the screen shows. */
#include "app_parts.h"

#include <math.h>
#include <stdio.h>

#include "font.h"
#include "gallery.h"
#include "i18n.h"
#include "paint.h"
#include "plates.h"
#include "theme.h"
#include "ui.h"
#include "waves.h"

#define BAR_Y   82 /* the middle of what is at the top */
#define TAB_PX  28
#define TAB_GAP 58
#define HINTS_Y 1026
#define GOES    64 /* pixels: how far a view goes away */
#define SQUARE  48 /* pixels: those a view changes by, where it does */

static const char* const kTabs[VIEW_COUNT] = {"tab.apps", "tab.mates", "tab.themes", "tab.settings"};

/* What is worth telling of the network: nothing when all is well. */
static void news_text(char* out, size_t cap)
{
    int newer = 0;
    for(int i = 0; i < shelf_catalog()->napps; i++)
    {
        struct shelf_app s;
        shelf_look(i, &s);
        newer += s.newer;
    }
    out[0] = 0;
    if(shelf_news() == NEWS_ASKING)
        snprintf(out, cap, "%s", T("update.checking"));
    else if(shelf_news() == NEWS_LOST)
        snprintf(out, cap, "%s", T("news.lost"));
    else if(newer)
        snprintf(out, cap, TN("news.newer", newer), newer);
}

static color_t dot_of_mark(void)
{
    return theme.matter == MATTER_INK ? theme.tint : theme.matter == MATTER_BLOCK ? RGB(0xff, 0xff, 0xff) : theme.matter == MATTER_SQUARES ? theme.button : RGB(0x1f, 0xc4, 0x6b);
}

/* What lights the name of the view one is in. */
static void draw_tab_light(struct canvas* c, float x, float w)
{
    float h = 54, y = BAR_Y - h / 2;
    switch(theme.matter)
    {
    case MATTER_GLASS: plates_glass(c, x, y, w, h, h / 2, RGBA(0xff, 0xff, 0xff, 64), 256); break;
    case MATTER_INK: canvas_rect(c, (int)x + 22, BAR_Y + 21, (int)w - 44, 3, theme.tint); break;
    case MATTER_BLOCK:
    case MATTER_SQUARES: canvas_rect(c, (int)x, (int)y, (int)w, (int)h, theme.button); break;
    case MATTER_SHEET: canvas_round_rect(c, x, y, w, h, h / 2, faded(theme.text, 20)); break;
    default: canvas_round_rect(c, x, y, w, h, h / 2, RGBA(0xff, 0xff, 0xff, 44)); break;
    }
}

/* Their names, from left to right of c, which begins at the pixel x0. */
static void draw_names(struct canvas* c, int x0, const int at[VIEW_COUNT], color_t col)
{
    for(int i = 0; i < VIEW_COUNT; i++)
        font_draw(c, theme.strong, TAB_PX, at[i] - x0, BAR_Y + 10, T(kTabs[i]), col);
}

static void draw_tabs(const struct app* a, struct canvas* c)
{
    int w[VIEW_COUNT], at[VIEW_COUNT], all = 0;
    for(int i = 0; i < VIEW_COUNT; i++)
        all += (w[i] = font_width(theme.strong, TAB_PX, T(kTabs[i]))) + (i ? TAB_GAP : 0);
    int x = (SCREEN_W - all) / 2;
    hint_glyph(c, G_L1, 30, x - 92, BAR_Y, theme.text2);
    for(int i = 0; i < VIEW_COUNT; i++)
    {
        at[i] = x;
        x += w[i] + TAB_GAP;
    }
    hint_glyph(c, G_R1, 30, x - TAB_GAP + 50, BAR_Y, theme.text2);
    /* What lights them goes from one to the next: what it covers of a name
       has the other colour. */
    float lit = a->tab.v < 0 ? 0 : a->tab.v > VIEW_COUNT - 1 ? VIEW_COUNT - 1 : a->tab.v;
    int i = lit >= VIEW_COUNT - 1 ? VIEW_COUNT - 2 : (int)lit;
    float part = lit - (float)i;
    int from = (int)((float)at[i] + (float)(at[i + 1] - at[i]) * part) - 24, wide = (int)((float)w[i] + (float)(w[i + 1] - w[i]) * part) + 48;
    struct canvas left = paint_part(c, 0, 0, from, SCREEN_H), right = paint_part(c, from + wide, 0, SCREEN_W, SCREEN_H), under = paint_part(c, from, 0, wide, SCREEN_H);
    draw_names(&left, 0, at, theme.text2);
    draw_names(&right, from + wide, at, theme.text2);
    draw_tab_light(c, (float)from, (float)wide);
    draw_names(&under, from, at, theme.matter == MATTER_BLOCK || theme.matter == MATTER_SQUARES ? theme.on_button : theme.text);
}

static void draw_bar(const struct app* a, struct canvas* c)
{
    char text[120];
    if(theme.matter == MATTER_GLASS)
        ui_panel(c, SAFE_X - 40, BAR_Y - 42, SCREEN_W - 2 * SAFE_X + 80, 84, 28, 255);
    ui_mark(c, SAFE_X, BAR_Y - 21, 42, theme.text, dot_of_mark());
    font_draw(c, theme.title == FONT_SIGNS ? FONT_SIGNS : theme.strong, 30, SAFE_X + 60, BAR_Y + 11, "Halal Station", theme.text);
    draw_tabs(a, c);
    int right = SCREEN_W - SAFE_X, minutes = a->minute;
    snprintf(text, sizeof(text), "%02d:%02d", minutes / 60, minutes % 60);
    ui_right(c, theme.strong, 30, right, BAR_Y + 11, 200, text, theme.text);
    right -= font_width(theme.strong, 30, text) + 32;
    news_text(text, sizeof(text));
    if(text[0])
        ui_right(c, theme.body, 25, right, BAR_Y + 10, 300, text, theme.text2);
}

static void put(struct hint* h, int* n, enum glyph g, const char* label)
{
    h[(*n)++] = (struct hint){g, T(label)};
}

static int detail_hints(const struct detail* d, struct hint* h)
{
    struct shelf_app s;
    int n = 0;
    shelf_look(d->app, &s);
    if(d->app < shelf_catalog()->napps && ui_deed(&shelf_catalog()->apps[d->app], &s) == DEED_CANCEL)
        put(h, &n, G_CROSS, "app.cancel");
    put(h, &n, G_SIDE, "hint.pictures");
    put(h, &n, G_UPRIGHT, "hint.read");
    if(s.here && !ui_at_work(&s))
        put(h, &n, G_TRIANGLE, "remove.yes");
    put(h, &n, G_CIRCLE, "hint.back");
    return n;
}

static int home_hints(const struct app* a, struct hint* h)
{
    struct shelf_app s;
    int n = 0;
    shelf_look(a->home.chosen, &s);
    if(ui_deed(&shelf_catalog()->apps[a->home.chosen], &s) == DEED_CANCEL)
        put(h, &n, G_CROSS, "app.cancel");
    if(theme_used() == THEME_ROOM) /* there is no room for its button on the wall */
        put(h, &n, G_SQUARE, "home.more");
    if(home_missing() > 1)
        put(h, &n, G_TRIANGLE, "all.title");
    put(h, &n, G_OPTIONS, "tab.settings");
    return n;
}

/* view: VIEW_APP for the page of that app. */
static void draw_hints(const struct app* a, struct canvas* c, int view, const struct detail* page)
{
    struct hint h[6];
    int n = 0;
    if(view == VIEW_APP)
        n = detail_hints(page, h);
    else if(view == VIEW_HOME)
        n = home_hints(a, h);
    else
    {
        put(h, &n, view == VIEW_THEMES ? G_SIDE : G_UPRIGHT, view == VIEW_THEMES ? "hint.themes" : "hint.choose");
        if(view == VIEW_MENU)
            put(h, &n, G_SIDE, "hint.change");
        put(h, &n, G_CIRCLE, "tab.apps");
    }
    hints_row(c, h, n, SCREEN_W - SAFE_X, HINTS_Y, SCREEN_W - 2 * SAFE_X);
}

int screen_looks_apart(const struct app* a)
{
    return a->view == VIEW_THEMES && turn_done(&a->turn) && a->notice.dialog.shown <= 0;
}

/* picture: the large one of the apps too. */
static void draw_view(const struct app* a, struct canvas* c, int view, const struct detail* page, int picture)
{
    switch(view)
    {
    case VIEW_HOME: home_draw(&a->home, c, picture); break;
    case VIEW_MATES: mates_draw(&a->mates, c); break;
    case VIEW_THEMES:
        chooser_draw(&a->chooser, c);
        if(!screen_looks_apart(a))
            chooser_draw_looks(&a->chooser, c);
        break;
    case VIEW_APP: detail_draw(page, c); break;
    default: menu_draw(&a->menu, &a->notice, c); break;
    }
}

static void draw_toast(const struct app* a, struct canvas* c)
{
    if(a->toast_shown <= 0.01f)
        return;
    int w = ui_fitted(theme.strong, 28, a->toast, 1000), alpha = (int)(a->toast_shown * 255);
    float y = 136 - (1 - a->toast_shown) * 40, x = (SCREEN_W - (float)w) / 2 - 54;
    canvas_round_rect(c, x, y, (float)w + 108, 68, theme.round > 0 ? 34 : 0, faded(theme.button, alpha));
    ui_sign(c, SIGN_CHECK, x + 42, y + 34, 34, faded(theme.on_button, alpha));
    font_draw_fit(c, theme.strong, 28, (int)x + 72, (int)y + 44, 1000, a->toast, faded(theme.on_button, alpha));
}

/* That view over the background, at pixels beside its place, part of it
   showing: what one can do there fades with it, and stays where it is. */
static void draw_faded(struct app* a, struct canvas* to, int view, const struct detail* page, float at, float part, int picture)
{
    const struct canvas* place = plates_draw();
    if(part <= 0.004f)
    {
        paint_copy(to, place);
        return;
    }
    paint_copy(&a->layer, place);
    struct canvas beside = a->layer;
    beside.px += (int)floorf(at + 0.5f);
    draw_view(a, &beside, view, page, picture);
    draw_hints(a, &a->layer, view, page);
    paint_mix(to, place, &a->layer, (int)(part * 256));
}

/* An app opens, or closes: its picture goes from one place to the other. */
static void draw_opening(struct app* a, struct canvas* to)
{
    float in = a->detail.in;
    int inside = detail_covers(&a->detail);
    draw_faded(a, to, inside ? VIEW_APP : a->view, &a->detail, 0, ui_ease(inside ? 2 * in - 1 : 1 - 2 * in), 0);
    detail_draw_flight(&a->detail, to);
}

static void draw_all(struct app* a, struct canvas* to)
{
    int view = a->detail.in >= 1 ? VIEW_APP : a->view;
    plates_draw_in(to);
    draw_view(a, to, view, &a->detail, 1);
    draw_hints(a, to, view, &a->detail);
}

/* A view takes the place of another. */
static void draw_turn(struct app* a, struct canvas* to)
{
    const struct turn* t = &a->turn;
    if(t->from >= 0)
    {
        float away = (float)-t->side * GOES * (1 - t->part * 0.4f);
        draw_faded(a, to, t->from, &t->app, t->at + (away - t->at) * t->gone * t->gone, t->part * (1 - ui_ease(t->gone)), 1);
        return;
    }
    if(theme.passage == PASSAGE_FADE)
    {
        draw_faded(a, to, a->view, &a->detail, turn_at(t), turn_part(t), 1);
        return;
    }
    if(t->came <= 0)
    {
        paint_copy(to, &a->old);
        return;
    }
    draw_all(a, &a->layer);
    if(theme.passage == PASSAGE_SQUARES)
        paint_sweep(to, &a->old, &a->layer, t->came, SQUARE, t->side);
    else if(t->side > 0)
        paint_wipe(to, &a->old, &a->layer, ui_ease(t->came));
    else
        paint_wipe(to, &a->layer, &a->old, 1 - ui_ease(t->came));
}

static void draw_body(struct app* a, struct canvas* to)
{
    if(!turn_done(&a->turn))
        draw_turn(a, to);
    else if(a->detail.in > 0 && a->detail.in < 1)
        draw_opening(a, to);
    else
        draw_all(a, to);
}

int screen_ready(struct app* a)
{
    float risen = a->home.risen;
    struct detail page = a->detail;
    int view = page.open ? VIEW_APP : a->view;
    a->home.risen = page.in = 1;
    gallery_drawing();
    draw_view(a, &a->layer, view, &page, 1);
    if(view == VIEW_THEMES)
        chooser_draw_looks(&a->chooser, &a->layer);
    a->home.risen = risen;
    return !gallery_missing();
}

/* What is on the screen now, whether a theme is changing or not. */
static void show(struct app* a, struct canvas* to)
{
    int looks = screen_looks_apart(a);
    if(a->opened >= 1 && !looks)
    {
        paint_copy(to, &a->still);
        return;
    }
    paint_mix(&a->layer, &a->old, &a->still, a->opened >= 1 ? 256 : (int)(ui_ease(a->opened) * 256));
    if(looks)
        chooser_draw_looks(&a->chooser, &a->layer);
    paint_copy(to, &a->layer);
}

static void put_back(struct app* a);

void screen_keep(struct app* a)
{
    put_back(a);
    paint_mix(&a->old, &a->old, &a->still, a->opened >= 1 ? 256 : (int)(ui_ease(a->opened) * 256));
}

void screen_keep_view(struct app* a)
{
    int looks = screen_looks_apart(a); /* draw_body() leaves them out then */
    draw_body(a, &a->old);
    if(looks)
        chooser_draw_looks(&a->chooser, &a->old);
}

/* All of the screen but the pictures of the themes, when they are apart. */
static void draw_still(struct app* a)
{
    float window = a->notice.dialog.shown;
    gallery_drawing();
    if(window < 1)
        draw_body(a, &a->still);
    if(window > 0) /* what is behind a window goes away: nothing is laid over a page of the Quran */
        paint_mix(&a->still, &a->still, plates_draw(), (int)(ui_ease(window) * 256));
    draw_bar(a, &a->still);
    draw_toast(a, &a->still);
    notice_draw(&a->notice, &a->still);
}

/* The screen without its background, for the waves to run behind it: drawn
   on black, then on white, which says what one sees through. still is lost. */
static void take_off(struct app* a)
{
    for(int white = 0; white < 2; white++)
    {
        plates_blank(white ? RGB(255, 255, 255) : RGB(0, 0, 0));
        draw_still(a);
        if(screen_looks_apart(a))
            chooser_draw_looks(&a->chooser, &a->still);
        if(!white)
            paint_copy(&a->over, &a->still);
    }
    plates_blank(0);
    waves_take_off(&a->over, &a->over, &a->still);
    a->taken = 1;
}

/* What is there now is needed again. */
static void put_back(struct app* a)
{
    if(!a->taken)
        return;
    draw_still(a);
    a->taken = 0;
}

void app_draw(struct app* a, struct canvas* c)
{
    if(a->moved)
    {
        draw_still(a);
        a->moved = a->flows = a->taken = 0;
    }
    else if(a->flows)
    {
        a->flows = 0;
        if(!a->taken)
            take_off(a);
        plates_draw_under(c, &a->over);
        return;
    }
    else
        put_back(a);
    show(a, c);
}
