#include "dialog.h"

#include "font.h"
#include "para.h"
#include "theme.h"
#include "ui.h"

#define WIDTH     880
#define PAD       56
#define INNER     (WIDTH - 2 * PAD)
#define TITLE_PX  44
#define TEXT_PX   29
#define TEXT_STEP 42
#define TICK      34
#define IN_RATE   7.0f
#define DEAF_MS   350 /* a key meant for what was there before is not an answer */

void dialog_open(struct dialog* d, long long now)
{
    if(d->open)
        return;
    d->open = 1;
    d->row = d->button = 0;
    d->since = now;
}

void dialog_close(struct dialog* d)
{
    d->open = 0;
}

static int press(struct dialog* d, const struct dialog_words* w, const struct press* p)
{
    d->button = d->button >= w->nbuttons ? w->nbuttons - 1 : d->button < 0 ? 0 : d->button;
    d->row = w->tick ? d->row : 0;
    switch(p->key)
    {
    case KEY_LEFT:
    case KEY_RIGHT:
        if(!d->row)
            d->button = p->key == KEY_RIGHT && w->nbuttons > 1;
        break;
    case KEY_DOWN: d->row = w->tick != NULL; break;
    case KEY_UP: d->row = 0; break;
    case KEY_CIRCLE: return p->repeat || !w->nbuttons ? DIALOG_NONE : w->buttons[w->nbuttons - 1].act;
    case KEY_CROSS:
        if(p->repeat)
            break;
        return d->row ? DIALOG_TICK : w->nbuttons ? w->buttons[d->button].act : DIALOG_NONE;
    default: break;
    }
    return DIALOG_NONE;
}

int dialog_input(struct dialog* d, const struct dialog_words* w, const struct input* in)
{
    for(int i = 0; i < in->n && d->open; i++)
    {
        int act = in->now - d->since > DEAF_MS ? press(d, w, &in->keys[i]) : DIALOG_NONE;
        if(act != DIALOG_NONE)
            return act;
    }
    return DIALOG_NONE;
}

int dialog_step(struct dialog* d, float dt)
{
    float goal = d->open ? 1.0f : 0.0f, was = d->shown;
    if(goal != was)
        d->shown += goal > was ? dt * IN_RATE : -dt * IN_RATE;
    d->shown = d->shown > 1 ? 1 : d->shown < 0 ? 0 : d->shown;
    return d->shown != was;
}

/* ------------------------------------------------------------------ */

static void draw_tick(const struct dialog* d, const struct dialog_words* w, struct canvas* c, int x, int y, int alpha)
{
    int rtl = ui_rtl(), box = rtl ? x + INNER - TICK : x, text = rtl ? x : x + TICK + 20, room = INNER - TICK - 20;
    float r = theme.round > 0 ? 9 : 0;
    if(d->row)
        ui_lit(c, (float)x - 20, (float)y - 18, INNER + 40, 104, 18);
    if(w->ticked)
        canvas_round_rect(c, (float)box, (float)y, TICK, TICK, r, faded(theme.button, alpha));
    else
        canvas_round_frame(c, (float)box, (float)y, TICK, TICK, r, 2.5f, faded(theme.text2, alpha));
    if(w->ticked)
        ui_sign(c, SIGN_CHECK, (float)box + TICK / 2.0f, (float)y + TICK / 2.0f, 30, faded(theme.on_button, alpha));
    ui_begin(c, theme.body, 27, text, y + 26, room, w->tick, faded(theme.text, alpha));
    ui_begin(c, theme.body, 24, text, y + 62, room, w->tick_what, faded(theme.text2, alpha));
}

void dialog_draw(struct dialog* d, const struct dialog_words* w, struct canvas* c)
{
    if(d->shown <= 0)
        return;
    if(w)
        d->last = *w;
    w = &d->last;
    float k = ui_ease(d->shown);
    int alpha = (int)(255 * k);
    canvas_rect(c, 0, 0, c->w, c->h, faded(theme.dim, alpha));
    if(!w->title)
        return;
    struct para p;
    para_cut(&p, theme.body, TEXT_PX, w->text, INNER, 14);
    int text_h = p.n * TEXT_STEP, bar_h = w->bar ? 46 : 0, tick_h = w->tick ? 122 : 0, buttons_h = w->nbuttons ? 30 + BUTTON_H : 0;
    int height = 118 + text_h + bar_h + buttons_h + tick_h + PAD - 8;
    int x = (SCREEN_W - WIDTH) / 2, y = (SCREEN_H - height) / 2 + (int)((1 - k) * 46);
    ui_window(c, (float)x, (float)y, WIDTH, (float)height, 32, alpha);
    x += PAD;
    ui_begin(c, theme.title == FONT_AIR || theme.title == FONT_POSTER || theme.title == FONT_SIGNS ? theme.strong : theme.title, TITLE_PX, x, y + 86, INNER, w->title, faded(theme.text, alpha));
    y += 118;
    ui_para(c, &p, theme.body, TEXT_PX, x, y + TEXT_PX, INNER, TEXT_STEP, faded(theme.text2, alpha));
    y += text_h;
    if(w->bar)
        ui_bar(c, (float)x, (float)y + 24, INNER, 12, w->part, alpha);
    y += bar_h + 30;
    int gap = 20, each = (INNER - gap) / 2;
    for(int i = 0; i < w->nbuttons; i++)
        ui_button(c, G_NONE, w->buttons[i].label, (float)(x + i * (each + gap)), (float)y, (float)each, !(d->row && w->tick) && i == d->button, -1, alpha);
    if(w->tick)
        draw_tick(d, w, c, x, y + BUTTON_H + 38, alpha);
}
