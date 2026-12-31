#include "menu.h"

#include <stdio.h>
#include <string.h>

#include "font.h"
#include "i18n.h"
#include "para.h"
#include "shelf.h"
#include "sprite.h"
#include "theme.h"
#include "ui.h"
#include "version.h"

#define TOP    190
#define ROW_H  122
#define LIST_W 1010
#define PAD    40
#define VALUE_W 340
#define SIDE_X 1210
#define SIDE_W 614
#define SPREAD 34
#define CODE   220

static const char* const kNames[MENU_ROWS] = {"menu.language", "menu.motion", "menu.apps", "menu.station", "menu.check"};
static const char* const kWhat[MENU_ROWS] = {"menu.language_what", "menu.motion_what", "menu.apps_what", "menu.station_what", "menu.check_what"};

static int is_on(const struct state* s, int row)
{
    return row == MENU_CALM ? !s->calm : row == MENU_QUIET_APPS ? !s->quiet_apps : row == MENU_QUIET_STATION ? !s->quiet_station : 0;
}

void menu_init(struct menu* m, struct state* state, int carried, const char* stopped)
{
    *m = (struct menu){.state = state, .carried = carried, .stopped = stopped};
    for(int i = 0; i < MENU_ROWS; i++)
        m->knob[i].v = (float)is_on(state, i);
    qr_make(&m->site, HALAL_SITE);
}

enum menu_wish menu_press(struct menu* m, const struct press* p)
{
    int side = p->key == KEY_RIGHT ? 1 : p->key == KEY_LEFT ? -1 : 0, go = p->key == KEY_CROSS && !p->repeat;
    if(p->key == KEY_DOWN || p->key == KEY_UP)
    {
        m->row += p->key == KEY_DOWN ? 1 : -1;
        m->row = m->row < 0 ? 0 : m->row >= MENU_ROWS ? MENU_ROWS - 1 : m->row;
        return MENU_NOTHING;
    }
    if(!side && !go)
        return MENU_NOTHING;
    struct state* s = m->state;
    switch(m->row)
    {
    case MENU_LANGUAGE:
    {
        int n = (int)i18n_lang_count, to = (i18n_in_use() + (side ? side : 1) + n) % n;
        s->lang = i18n_sony(to);
        return MENU_CHANGED;
    }
    case MENU_CALM: s->calm = !s->calm; return MENU_CHANGED;
    case MENU_QUIET_APPS: s->quiet_apps = !s->quiet_apps; return MENU_CHANGED;
    case MENU_QUIET_STATION: s->quiet_station = !s->quiet_station; return MENU_CHANGED;
    default: return go ? MENU_LOOK : MENU_NOTHING;
    }
}

int menu_step(struct menu* m, float dt, int calm)
{
    int moved = ui_approach(&m->at, (float)m->row, calm ? 9 : dt);
    for(int i = 0; i < MENU_ROWS; i++)
    {
        if(calm)
            m->knob[i] = (struct spring){(float)is_on(m->state, i), 0};
        moved |= ui_spring(&m->knob[i], (float)is_on(m->state, i), dt);
    }
    return moved;
}

/* ------------------------------------------------------------------ */

#define SWITCH_W 78
#define SWITCH_H 44

static void draw_switch(struct canvas* c, float x, float y, float on)
{
    float r = theme.round > 0 ? SWITCH_H / 2.0f : 0, part = on < 0 ? 0 : on > 1 ? 1 : on;
    canvas_round_rect(c, x, y, SWITCH_W, SWITCH_H, r, faded(theme.text, 60));
    canvas_round_rect(c, x, y, SWITCH_W, SWITCH_H, r, faded(theme.tint, (int)(part * 255)));
    float at = x + 5 + on * (SWITCH_W - SWITCH_H), side = SWITCH_H - 10;
    /* On a light switch, what slides is of the colour of a button's words. */
    color_t knob = sprite_mix(RGB(255, 255, 255), theme.tint == theme.button ? theme.on_button : RGB(255, 255, 255), (unsigned)(part * 256));
    canvas_round_rect(c, at, y + 5, side, side, theme.round > 0 ? side / 2 : 0, knob | 0xff000000u);
}

static void draw_value(const struct menu* m, const struct notice* n, struct canvas* c, int row, int edge, int y)
{
    char text[160];
    int rtl = ui_rtl();
    if(row == MENU_CALM || row == MENU_QUIET_APPS || row == MENU_QUIET_STATION)
    {
        draw_switch(c, rtl ? (float)edge : (float)edge - SWITCH_W, (float)y - SWITCH_H / 2.0f, m->knob[row].v);
        return;
    }
    if(row == MENU_LANGUAGE)
        snprintf(text, sizeof(text), "%s", i18n_langs[i18n_in_use()].name);
    else if(shelf_news() == NEWS_ASKING)
        snprintf(text, sizeof(text), "%s", T("update.checking"));
    else if(shelf_news() == NEWS_LOST)
        snprintf(text, sizeof(text), "%s", T("news.lost"));
    else
        notice_told(n, text, sizeof(text));
    if(rtl)
        font_draw_fit(c, theme.strong, 28, edge, y + 10, VALUE_W, text, theme.text);
    else
        ui_right(c, theme.strong, 28, edge, y + 10, VALUE_W, text, theme.text);
}

static void draw_about(const struct menu* m, struct canvas* c)
{
    char text[200];
    struct para p;
    int rtl = ui_rtl(), x = SIDE_X, w = SIDE_W, y = TOP + 6;
    if(theme.matter == MATTER_GLASS || theme.matter == MATTER_SQUARES)
        ui_panel(c, SIDE_X - SPREAD, TOP - 12, SIDE_W + SPREAD + 26, 5 * ROW_H + 24, 26, 255);
    ui_mark(c, rtl ? (float)(x + w - 76) : (float)x, (float)y + 14, 76, theme.text, RGB(0x1f, 0xc4, 0x6b));
    y += 164;
    ui_begin(c, theme.title, 48, x, y, w, "Halal Station", theme.text);
    snprintf(text, sizeof(text), "%s \xc2\xb7 %s", HALAL_VERSION, T(m->carried ? "about.complete" : "about.light"));
    ui_begin(c, theme.body, 26, x, y += 44, w, text, theme.text2);
    if(m->stopped)
    {
        snprintf(text, sizeof(text), "Last start stopped at: %s", m->stopped);
        font_draw_fit(c, theme.body, 22, x, y += 32, w, text, theme.bad);
    }
    para_cut(&p, theme.body, 25, T(m->carried ? "about.complete_what" : "about.light_what"), w, 5);
    ui_para(c, &p, theme.body, 25, x, y += 52, w, 37, theme.text);
    float at = (float)(TOP + 5 * ROW_H - CODE - 8);
    int tw = w - CODE - 34;
    qr_draw(&m->site, c, rtl ? (float)(x + w - CODE) : (float)x, at, CODE, 255);
    para_cut(&p, theme.body, 25, T("about.site"), tw, 6);
    ui_para(c, &p, theme.body, 25, rtl ? x : x + CODE + 34, (int)at + 34, tw, 37, theme.text2);
}

void menu_draw(const struct menu* m, const struct notice* n, struct canvas* c)
{
    int rtl = ui_rtl(), hard = theme.matter == MATTER_INK || theme.matter == MATTER_BLOCK;
    if(!hard)
        ui_panel(c, SAFE_X, TOP - 12, LIST_W, MENU_ROWS * ROW_H + 24, 26, 255);
    for(int i = 1; i < MENU_ROWS; i++)
        canvas_rect(c, SAFE_X + PAD, TOP + i * ROW_H - 1, LIST_W - 2 * PAD, theme.matter == MATTER_BLOCK ? 3 : 1, theme.line);
    ui_lit(c, SAFE_X + 12, TOP + m->at * ROW_H + 3, LIST_W - 24, ROW_H - 6, 18);
    for(int i = 0; i < MENU_ROWS; i++)
    {
        int y = TOP + i * ROW_H, text_w = LIST_W - 2 * PAD - VALUE_W - 20, x = rtl ? SAFE_X + LIST_W - PAD - text_w : SAFE_X + PAD;
        struct para p;
        para_cut(&p, theme.body, 24, T(kWhat[i]), text_w, 2);
        ui_begin(c, theme.strong, 30, x, y + (p.n > 1 ? 39 : 52), text_w, T(kNames[i]), theme.text);
        ui_para(c, &p, theme.body, 24, x, y + (p.n > 1 ? 73 : 90), text_w, 31, theme.text2);
        draw_value(m, n, c, i, rtl ? SAFE_X + PAD : SAFE_X + LIST_W - PAD, y + ROW_H / 2);
    }
    draw_about(m, c);
}
