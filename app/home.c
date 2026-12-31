#include "home.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "cards.h"
#include "font.h"
#include "home_parts.h"
#include "i18n.h"
#include "paint.h"
#include "shelf.h"
#include "theme.h"

#define SLIDE_S   7.0f  /* how long a picture stays */
#define TURN_S    0.7f  /* from a picture to the next */
#define RISE_S    0.7f
#define PUSH_S    0.22f
#define BESIDE    18    /* between two buttons */
#define GLOW      RGB(0x9c, 0xcc, 0xff) /* the light of white letters, for FONT_GLOW */
#define WORK_W    230   /* of one that shows how its work goes */

void home_init(struct home* h)
{
    memset(h, 0, sizeof(*h));
    h->open[0].v = 1;
    h->turned = 1;
}

static int count(void)
{
    return shelf_catalog()->napps;
}

int home_missing(void)
{
    const struct catalog* cat = shelf_catalog();
    int n = 0;
    for(int i = 0; i < cat->napps; i++)
    {
        struct shelf_app s;
        shelf_look(i, &s);
        enum deed d = ui_deed(&cat->apps[i], &s);
        n += d == DEED_INSTALL || d == DEED_UPDATE;
    }
    return n;
}

const char* home_image(const struct home* h, int i)
{
    const struct catalog_app* a = i >= 0 && i < count() ? &shelf_catalog()->apps[i] : NULL;
    return a && a->nscreens ? a->screens[h->slide[i] % a->nscreens].image : NULL;
}

static void choose(struct home* h, int to)
{
    to = to < 0 ? 0 : to >= count() ? count() - 1 : to;
    if(to == h->chosen)
        return;
    h->chosen = to;
    h->turned = 1;
}

enum home_wish home_press(struct home* h, const struct press* p)
{
    h->rested = 0;
    switch(p->key)
    {
    case KEY_LEFT:
    case KEY_UP: choose(h, h->chosen - 1); return HOME_NOTHING;
    case KEY_RIGHT:
    case KEY_DOWN: choose(h, h->chosen + 1); return HOME_NOTHING;
    case KEY_CROSS:
        if(p->repeat)
            return HOME_NOTHING;
        h->pushed = 1;
        return HOME_DEED;
    case KEY_SQUARE: return p->repeat ? HOME_NOTHING : HOME_ENTER;
    case KEY_TRIANGLE: return p->repeat ? HOME_NOTHING : HOME_ALL;
    default: return HOME_NOTHING;
    }
}

void home_look_at(struct home* h, int chosen)
{
    memset(h->open, 0, sizeof(h->open));
    memset(h->slide, 0, sizeof(h->slide));
    h->chosen = chosen;
    h->before = 0;
    h->turned = 1;
    h->at = (struct spring){(float)chosen, 0};
    h->open[chosen].v = 1;
}

void home_moved(struct home* h, int chosen)
{
    int n = count();
    chosen = chosen >= 0 ? chosen : h->chosen >= n ? n - 1 : h->chosen;
    if(chosen != h->chosen)
        home_look_at(h, chosen);
    for(int i = 0; i < n; i++) /* one may have fewer pictures now */
        if(h->slide[i] >= shelf_catalog()->apps[i].nscreens)
            h->slide[i] = h->before = 0;
}

static int step_pictures(struct home* h, float dt, int calm, int resting)
{
    const struct catalog_app* a = &shelf_catalog()->apps[h->chosen];
    if(h->turned < 1)
    {
        h->turned = h->turned + dt / TURN_S > 1 ? 1 : h->turned + dt / TURN_S;
        return 1;
    }
    h->rested = resting ? h->rested + dt : 0;
    if(calm || h->rested < SLIDE_S || a->nscreens < 2)
        return 0;
    h->rested = 0;
    h->before = h->slide[h->chosen];
    h->slide[h->chosen] = (h->before + 1) % a->nscreens;
    h->turned = 0;
    return 1;
}

int home_step(struct home* h, float dt, int calm, int resting)
{
    int moved = 0;
    if(calm)
    {
        moved = h->at.v != (float)h->chosen || h->risen < 1 || h->pushed > 0;
        h->at = (struct spring){(float)h->chosen, 0};
        h->risen = 1;
        h->pushed = 0;
        for(int i = 0; i < CATALOG_APPS; i++)
            h->open[i] = (struct spring){i == h->chosen, 0};
        return moved | step_pictures(h, dt, calm, resting);
    }
    if(h->risen < 1)
    {
        h->risen = h->risen + dt / RISE_S > 1 ? 1 : h->risen + dt / RISE_S;
        moved = 1;
    }
    if(h->pushed > 0)
    {
        h->pushed = h->pushed - dt / PUSH_S < 0 ? 0 : h->pushed - dt / PUSH_S;
        moved = 1;
    }
    moved |= ui_spring(&h->at, (float)h->chosen, dt);
    for(int i = 0; i < count(); i++)
        moved |= ui_spring(&h->open[i], i == h->chosen, dt);
    return moved | step_pictures(h, dt, calm, resting);
}

/* ------------------------------------------------------------------ */
/* Parts                                                               */

int home_heroes(const struct home* h, struct hero out[2])
{
    int n = count(), first = (int)floorf(h->at.v + 0.0005f), k = 0;
    for(int i = first; i <= first + 1; i++)
    {
        float far = (float)i - h->at.v, near = 1 - fabsf(far);
        if(i < 0 || i >= n || near < 0.002f)
            continue;
        struct hero* o = &out[k++];
        *o = (struct hero){.i = i, .app = &shelf_catalog()->apps[i], .far = far};
        o->alpha = (int)(ui_ease(near * 2 - 1) * ui_ease(h->risen * 1.4f - 0.4f) * 255);
        shelf_look(i, &o->s);
    }
    return k;
}

void home_picture(const struct home* h, const struct hero* o, struct canvas* c, const struct card* k, float x, float y, float slide)
{
    const char* image = home_image(h, o->i);
    struct card logo = *k;
    int alpha = (int)(ui_ease(1 - fabsf(o->far) * 1.15f) * ui_ease(h->risen) * 256);
    x += o->far * slide;
    y += (1 - ui_ease(h->risen)) * 60;
    if(!image) /* an app without pictures shows its icon */
    {
        logo.whole = 1;
        if(o->app->icon)
            card_lay_over(c, &logo, o->app->icon, x, y, alpha, theme.line);
        return;
    }
    if(o->i == h->chosen && h->turned < 1)
        card_lay(c, k, o->app->screens[h->before % o->app->nscreens].image, x, y, alpha);
    if(o->i == h->chosen && h->turned < 1)
        card_lay(c, k, image, x, y, (int)(ui_ease(h->turned) * (float)alpha));
    else
        card_lay_over(c, k, image, x, y, alpha, theme.line);
    /* Those that may be next are made ahead. */
    card_expect(k, o->app->screens[(h->slide[o->i] + 1) % o->app->nscreens].image);
    for(int i = o->i - 1; i <= o->i + 1; i += 2)
        if((image = home_image(h, i)) != NULL)
            card_expect(k, image);
}

/* The height of a line of a name, for letters px high. */
static int name_step(int style, int px)
{
    return px * (style == FONT_POSTER ? 86 : style == FONT_SERIF ? 98 : 104) / 100;
}

/* How the name goes in w: where its second line begins (0: it has one), and
   the size of its letters, px at most. It is measured in one size: each
   size of each letter is drawn once, and large ones take a while. */
#define MEASURED 60
#define SMALLEST 24

static int fit_name(const char* name, int style, int px, int lines, int w, int* second)
{
    int one = font_width(style, MEASURED, name), best = one > 0 ? w * MEASURED / one : px;
    *second = 0;
    if(best >= px || lines < 2)
        return best < px ? best : px;
    for(const char* s = strchr(name, ' '); s; s = strchr(s + 1, ' '))
    {
        char first[128];
        snprintf(first, sizeof(first), "%.*s", (int)(s - name), name);
        int a = font_width(style, MEASURED, first), z = font_width(style, MEASURED, s + 1), most = a > z ? a : z;
        int fits = most > 0 ? w * MEASURED / most : 0;
        if(fits > best * 11 / 10)
            best = fits, *second = (int)(s - name) + 1;
    }
    return best < px ? best : px;
}

int home_name(struct canvas* c, const char* name, int style, int px, int lines, float x, float y, float w, int centred, color_t col)
{
    char first[128];
    int second, step;
    px = fit_name(name, style, px, lines, (int)w, &second);
    snprintf(first, sizeof(first), "%.*s", second ? second - 1 : (int)sizeof(first) - 1, name);
    while(px > SMALLEST && (font_width(style, px, first) > (int)w || (second && font_width(style, px, name + second) > (int)w)))
        px--; /* small letters stand a little further apart */
    step = name_step(style, px);
    /* Letters made of light have some around them. */
    int lit = style == FONT_SIGNS && font_signs(name);
    for(int k = lit ? 0 : 1; k < 2; k++)
        for(int i = second ? 0 : 1; i < 2; i++)
        {
            const char* line = second && i ? name + second : first;
            int at = (int)y - (1 - i) * step, as = k ? style : FONT_GLOW;
            color_t ink = k ? col : faded(GLOW, (int)(col >> 24));
            if(centred)
                ui_centred(c, as, px, (int)(x + w / 2), at, (int)w + 4, line, ink);
            else
                ui_begin(c, as, px, (int)x, at, (int)w + 4, line, ink);
        }
    return (second ? step : 0) + px * 76 / 100;
}

float home_buttons(const struct home* h, const struct hero* o, struct canvas* c, float x, float y, float most, int centred, int enter)
{
    char label[160];
    enum deed d = ui_deed(o->app, &o->s);
    enum glyph g = d == DEED_NONE || d == DEED_CANCEL ? G_NONE : G_CROSS;
    int works = ui_at_work(&o->s), rtl = ui_rtl();
    ui_deed_label(d, &o->s, label, sizeof(label));
    float other = enter ? (float)ui_button_width(G_SQUARE, T("home.more")) + BESIDE : 0;
    ui_shorten(label, g, most - other);
    float w = (float)ui_button_width(g, label);
    w = works && w < WORK_W ? WORK_W : w;
    float all = w + other, give = o->i == h->chosen ? sinf(h->pushed * 3.1416f) * 5 : 0;
    if(!c)
        return all;
    x = centred ? x + (most - all) / 2 : rtl ? x + most - all : x;
    ui_button(c, g, label, (rtl ? x + other : x) + give, y + give * 0.4f, w - 2 * give, d != DEED_NONE || works, works ? ui_part(&o->s) : -1, o->alpha);
    if(enter)
        ui_button(c, G_SQUARE, T("home.more"), rtl ? x : x + w + BESIDE, y, other - BESIDE, 0, -1, o->alpha);
    return all;
}

void home_column(const struct home* h, const struct hero* o, struct canvas* c, const struct column* k)
{
    char state[256];
    struct para p;
    float x = k->x + o->far * 90, y = k->foot + (1 - ui_ease(h->risen)) * 40;
    int cx = (int)(x + k->w / 2);
    color_t col = ui_state(o->app, &o->s, state, sizeof(state));
    home_buttons(h, o, c, x, y - BUTTON_H, k->w, k->centred, 1);
    y -= BUTTON_H + 34;
    if(k->centred)
        ui_centred(c, theme.body, 25, cx, (int)y, (int)k->w, state, faded(col, o->alpha));
    else
        ui_begin(c, theme.body, 25, (int)x, (int)y, (int)k->w, state, faded(col, o->alpha));
    y -= 25 + 28;
    int step = k->line_px * 142 / 100;
    para_cut(&p, theme.body, k->line_px, o->app->line, (int)k->w, k->line_most);
    y -= (float)((p.n - 1) * step);
    if(k->centred)
        for(int i = 0; i < p.n; i++)
        {
            char line[400];
            snprintf(line, sizeof(line), "%.*s", p.len[i], p.at[i]);
            ui_centred(c, theme.body, k->line_px, cx, (int)y + i * step, (int)k->w, line, faded(theme.text2, o->alpha));
        }
    else
        ui_para(c, &p, theme.body, k->line_px, (int)x, (int)y, (int)k->w, step, faded(theme.text2, o->alpha));
    y -= (float)k->line_px + 24;
    y -= (float)home_name(c, o->app->name, theme.title, k->title_px, k->title_lines, x, y, k->w, k->centred, faded(theme.text, o->alpha));
    if(!k->icon || !o->app->icon)
        return;
    struct card icon = {.w = k->icon, .h = k->icon, .r = ui_round((float)k->icon * 0.22f), .shade = theme.shade_far / 3, .shade_col = theme.shade, .line_w = theme.edge_w > 2 ? 2 : theme.edge_w, .line = theme.edge};
    card_lay(c, &icon, o->app->icon, k->centred ? (float)(cx - k->icon / 2) : ui_rtl() ? x + k->w - (float)k->icon : x, y - 40 - (float)k->icon, o->alpha + (o->alpha >> 7));
}

/* ------------------------------------------------------------------ */

static float icon_size(const struct home* h, const struct dock* k, int i)
{
    float v = h->open[i].v;
    return k->size + (k->big - k->size) * (v < 0 ? 0 : v);
}

static float icon_width(const struct dock* k, float size)
{
    return k->wide ? size * 16 / 9 : size;
}

float home_dock_width(const struct home* h, const struct dock* k)
{
    float w = 0;
    for(int i = 0; i < count(); i++)
        w += icon_width(k, icon_size(h, k, i)) + (i ? k->gap : 0);
    return w;
}

/* How the work of an app goes, under its icon; or that it can be had, on a
   corner of it. Nothing is laid over the icon itself: one has letters in
   it. */
static void draw_badge(struct canvas* c, const struct catalog_app* a, const struct shelf_app* s, float x, float y, float w, float h, int alpha)
{
    if(ui_at_work(s))
    {
        ui_bar(c, x + w * 0.08f, y + h + 17, w * 0.84f, 7, ui_part(s), alpha);
        return;
    }
    enum deed d = ui_deed(a, s);
    if(d != DEED_INSTALL && d != DEED_UPDATE)
        return;
    float size = h > 130 ? 19 : 15, cx = x + w - size * 0.35f, cy = y + size * 0.35f;
    canvas_circle(c, cx, cy, size + 3, RGBA(0, 0, 0, 70 * alpha / 255));
    canvas_circle(c, cx, cy, size, faded(d == DEED_UPDATE ? RGB(0x1f, 0x6f, 0xeb) : RGB(255, 255, 255), alpha));
    ui_sign(c, SIGN_DOWN, cx, cy, size * 1.3f, faded(d == DEED_UPDATE ? RGB(255, 255, 255) : RGB(0x10, 0x13, 0x18), alpha));
}

static void draw_icon(const struct home* h, struct canvas* c, const struct dock* k, int i, float x, float y, float size, int alpha)
{
    const struct catalog_app* a = &shelf_catalog()->apps[i];
    const char* image = a->icon;
    float w = icon_width(k, size), r = k->round * size / 100;
    struct card at = {.w = (int)icon_width(k, k->size), .h = (int)k->size, .r = k->round * k->size / 100, .shade = k->shade, .shade_col = theme.shade, .line_w = theme.edge_w > 3 ? 3 : theme.edge_w, .line = theme.edge, .whole = k->wide};
    struct card large = at;
    large.w = (int)icon_width(k, k->big), large.h = (int)k->big, large.r = k->round * k->big / 100;
    struct shelf_app s;
    shelf_look(i, &s);
    if(!image)
        canvas_round_rect(c, x, y, w, size, r, faded(a->color, alpha));
    else
        card_between(c, &at, &large, image, x, y, w, alpha + (alpha >> 7));
    float on = h->open[i].v;
    if(on > 0.02f)
        ui_ring(c, x, y, w, size, r, (int)((on > 1 ? 1 : on) * (float)alpha));
    draw_badge(c, a, &s, x, y, w, size, alpha);
}

float home_risen(const struct home* h, int i)
{
    return ui_ease(h->risen * 1.75f - 0.15f * (float)(i < 5 ? i : 5));
}

#define AROUND 24 /* what an icon has around it: its ring, its badge */

void home_dock(const struct home* h, struct canvas* c, const struct dock* k)
{
    float w = home_dock_width(h, k), room = k->room > 0 ? k->room : SCREEN_W - 2 * SAFE_X;
    float wide = w < room ? w : room, left = k->middle ? k->x - wide / 2 : k->right ? k->x - wide : k->x, x = left;
    struct canvas part = *c;
    if(w > room && count() > 1) /* they go by, the chosen one in sight */
    {
        x -= (w - room) * h->at.v / (float)(count() - 1);
        if(k->room > 0)
            part = paint_part(c, 0, 0, (int)(left + room) + AROUND, c->h);
    }
    int cut = k->room > 0 && w > room ? (int)left - AROUND : 0; /* and nothing before that */
    part = paint_part(&part, cut, 0, part.w - cut, part.h);
    for(int i = 0; i < count(); i++)
    {
        float size = icon_size(h, k, i), across = icon_width(k, size), t = home_risen(h, i);
        if(x + across > left - 200 && x < left + room + 200)
            draw_icon(h, &part, k, i, x - (float)cut, (k->stand ? k->y - size : k->y - size / 2) + (1 - t) * 70, size, (int)(t * 255));
        x += across + k->gap;
    }
}
