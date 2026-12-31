#include "mates.h"

#include <stdio.h>
#include <string.h>

#include "cards.h"
#include "font.h"
#include "i18n.h"
#include "maker.h"
#include "paint.h"
#include "theme.h"
#include "ui.h"

#define TOP    190
#define ROW_H  128
#define LIST_W 800
#define ROWS   6 /* that fit */
#define ICON   76

#define PHONE_X 1010
#define PHONE_W 372
#define PHONE_H 662
#define SIDE_X  1440
#define SIDE_W  384
#define CODE    300
#define SPREAD  34

struct mate
{
    const struct catalog_app* app;
    const struct companion* it;
};

static int all_of(struct mate* out, int most)
{
    const struct catalog* cat = shelf_catalog();
    int n = 0;
    for(int i = 0; i < cat->napps; i++)
        for(int k = 0; k < cat->apps[i].ncompanions && n < most; k++)
            out[n++] = (struct mate){&cat->apps[i], &cat->apps[i].companions[k]};
    return n;
}

#define MOST (CATALOG_APPS * CATALOG_COMPANIONS)

void mates_init(struct mates* m)
{
    memset(m, 0, sizeof(*m));
    m->coded = -1;
}

void mates_choose(struct mates* m, int app)
{
    struct mate all[MOST];
    int n = all_of(all, MOST);
    for(int i = 0; i < n; i++)
        if(all[i].app == &shelf_catalog()->apps[app])
        {
            m->chosen = i;
            m->came = 0;
            return;
        }
}

void mates_press(struct mates* m, const struct press* p)
{
    struct mate all[MOST];
    int n = all_of(all, MOST), was = m->chosen;
    m->chosen += p->key == KEY_DOWN && m->chosen < n - 1 ? 1 : p->key == KEY_UP && m->chosen > 0 ? -1 : 0;
    if(m->chosen != was)
        m->came = 0;
}

int mates_step(struct mates* m, float dt, int calm)
{
    struct mate all[MOST];
    int n = all_of(all, MOST), first = m->chosen < ROWS - 1 ? 0 : m->chosen - ROWS + 2;
    m->chosen = m->chosen >= n ? n - 1 : m->chosen;
    if(first > n - ROWS)
        first = n > ROWS ? n - ROWS : 0;
    if(m->coded != m->chosen && m->chosen >= 0)
    {
        qr_make(&m->code, all[m->chosen].it->url);
        m->coded = m->chosen;
    }
    int moved = ui_approach(&m->at, (float)m->chosen, calm ? 9 : dt);
    moved |= ui_approach(&m->scroll, (float)first, calm ? 9 : dt);
    return moved | ui_approach(&m->came, 1, calm ? 9 : dt * 0.6f);
}

static enum sign sign_of(const char* kind)
{
    return !strcmp(kind, "web") ? SIGN_WEB : !strcmp(kind, "pdf") ? SIGN_PAGE : SIGN_PHONE;
}

static const char* word_of(const char* kind)
{
    return T(!strcmp(kind, "web") ? "mates.web" : !strcmp(kind, "pdf") ? "mates.pdf" : "mates.android");
}

static void draw_icon(struct canvas* c, const struct catalog_app* a, int x, int y)
{
    struct card k = {.w = ICON, .h = ICON, .r = ui_round(17), .line_w = 1, .line = theme.edge};
    if(a->icon)
        card_lay_over(c, &k, a->icon, (float)x, (float)y, 256, theme.line);
}

static void draw_row(const struct mate* m, struct canvas* c, float y)
{
    int rtl = ui_rtl(), x = rtl ? SAFE_X + 24 : SAFE_X + ICON + 52, w = LIST_W - ICON - 76;
    draw_icon(c, m->app, rtl ? SAFE_X + LIST_W - 24 - ICON : SAFE_X + 24, (int)y + (ROW_H - ICON) / 2);
    struct para p;
    para_cut(&p, theme.body, 24, m->it->says, w, 2);
    ui_begin(c, theme.strong, 30, x, (int)y + (p.n > 1 ? 43 : 56), w, m->it->name, theme.text);
    ui_para(c, &p, theme.body, 24, x, (int)y + (p.n > 1 ? 77 : 93), w, 31, theme.text2);
}

static const struct card kPhone = {.w = PHONE_W, .h = PHONE_H, .r = 46};

static void draw_phone(const struct mates* m, const struct mate* it, struct canvas* c, int alpha)
{
    /* Its frame, thin and dark, whatever the theme. */
    float y = TOP + 6 + (1 - ui_ease(m->came)) * 40, x = PHONE_X, r = kPhone.r;
    paint_shadow(c, x - 10, y + 24, PHONE_W + 20, PHONE_H, r, 40, RGBA(0, 0, 0, 70 * alpha / 255));
    canvas_round_rect(c, x - 11, y - 11, PHONE_W + 22, PHONE_H + 22, r + 11, faded(RGB(0x0c, 0x0d, 0x10), alpha));
    canvas_round_frame(c, x - 11, y - 11, PHONE_W + 22, PHONE_H + 22, r + 11, 2, faded(RGB(0x6b, 0x70, 0x78), alpha));
    if(it->it->image)
        card_lay(c, &kPhone, it->it->image, x, y, alpha + (alpha >> 7));
}

/* The address without its beginning, on as many lines as it takes: it has
   no spaces to be cut at. */
static void draw_address(struct canvas* c, const char* url, int x, int y, int w, int alpha)
{
    while(*url && y < TOP + PHONE_H + 10)
    {
        char part[96];
        int n = 0, last = 0;
        for(; url[n] && n < 95; n++)
        {
            part[n] = url[n];
            part[n + 1] = 0;
            if(font_width(theme.body, 23, part) > w)
                break;
            last = url[n] == '/' || url[n] == '-' ? n + 1 : last;
        }
        n = url[n] && last ? last : n;
        part[n] = 0;
        font_draw(c, theme.body, 23, x, y, part, faded(theme.text2, alpha));
        url += n;
        y += 32;
    }
}

static void draw_side(const struct mates* m, const struct mate* it, struct canvas* c, int alpha)
{
    struct para p;
    int y = TOP + 6, x = SIDE_X, w = SIDE_W;
    qr_draw(&m->code, c, (float)x, (float)y, CODE, alpha);
    y += CODE + 56;
    ui_sign(c, sign_of(it->it->kind), (float)x + 16, (float)y - 9, 34, faded(theme.text, alpha));
    font_draw_fit(c, theme.strong, 28, x + 48, y, w - 48, word_of(it->it->kind), faded(theme.text, alpha));
    y += 48;
    para_cut(&p, theme.body, 26, T("mates.scan"), w, 3);
    ui_para(c, &p, theme.body, 26, x, y, w, 36, faded(theme.text, alpha));
    draw_address(c, it->it->url + 8, x, y + p.n * 36 + 14, w, alpha);
}

void mates_draw(const struct mates* m, struct canvas* c)
{
    struct mate all[MOST];
    int n = all_of(all, MOST);
    if(!n)
    {
        ui_centred(c, theme.body, 32, SCREEN_W / 2, SCREEN_H / 2, 1200, T("mates.none"), theme.text);
        return;
    }
    int rows = n < ROWS ? n : ROWS, alpha = (int)(ui_ease(m->came) * 255);
    if(theme.matter != MATTER_INK && theme.matter != MATTER_BLOCK)
    {
        ui_panel(c, SAFE_X, TOP - 12, LIST_W, (float)(rows * ROW_H) + 24, 26, 255);
        if(theme.matter == MATTER_GLASS || theme.matter == MATTER_SQUARES)
            ui_panel(c, PHONE_X - SPREAD - 11, TOP - SPREAD - 6, SCREEN_W - SAFE_X + 16 - (PHONE_X - SPREAD - 11), PHONE_H + 2 * SPREAD + 12, 26, 255);
    }
    struct canvas view = paint_part(c, 0, TOP - 12, c->w, rows * ROW_H + 24);
    float lit = 12 + (m->at - m->scroll) * ROW_H;
    ui_lit(&view, SAFE_X + 12, lit + 4, LIST_W - 24, ROW_H - 8, 18);
    for(int i = 0; i < n; i++)
    {
        float y = 12 + ((float)i - m->scroll) * ROW_H;
        if(y > -ROW_H && y < (float)view.h)
            draw_row(&all[i], &view, y);
    }
    if(m->chosen < 0 || m->chosen >= n)
        return;
    for(int i = 0; i < n; i++)
        if(all[i].it->image)
            card_expect(&kPhone, all[i].it->image);
    draw_phone(m, &all[m->chosen], c, alpha);
    draw_side(m, &all[m->chosen], c, alpha);
}
