#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "font.h"
#include "i18n.h"
#include "paint.h"
#include "plates.h"
#include "theme.h"

#define BUTTON_PX  28
#define GLYPH      36
#define MEGABYTE   1000000u
#define SQUARE     6 /* the pixels of the theme that has large ones */

int ui_rtl(void)
{
    return i18n_langs[i18n_in_use()].rtl;
}

int ui_fitted(int style, int px, const char* text, int max_w)
{
    int w = font_width(style, px, text);
    return w < max_w ? w : max_w;
}

void ui_centred(struct canvas* c, int style, int px, int cx, int y, int max_w, const char* text, color_t col)
{
    font_draw_fit(c, style, px, cx - ui_fitted(style, px, text, max_w) / 2, y, max_w, text, col);
}

void ui_right(struct canvas* c, int style, int px, int x, int y, int max_w, const char* text, color_t col)
{
    font_draw_fit(c, style, px, x - ui_fitted(style, px, text, max_w), y, max_w, text, col);
}

void ui_begin(struct canvas* c, int style, int px, int x, int y, int w, const char* text, color_t col)
{
    if(ui_rtl())
        ui_right(c, style, px, x + w, y, w, text, col);
    else
        font_draw_fit(c, style, px, x, y, w, text, col);
}

void ui_para(struct canvas* c, const struct para* p, int style, int px, int x, int y, int w, int step, color_t col)
{
    char line[600];
    if(!ui_rtl() || para_rtl(p))
    {
        para_draw(p, c, style, px, x, y, w, step, col);
        return;
    }
    for(int i = 0; i < p->n; i++) /* a name in Latin letters, in a page of Arabic */
    {
        snprintf(line, sizeof(line), "%.*s", p->len[i], p->at[i]);
        ui_right(c, style, px, x + w, y + i * step, w, line, col);
    }
}

/* ------------------------------------------------------------------ */

int ui_approach(float* v, float goal, float dt)
{
    float was = *v, k = 1.0f - expf(-dt * 15.0f);
    *v += (goal - *v) * k;
    if(fabsf(goal - *v) < 0.0015f * (1.0f + fabsf(goal)))
        *v = goal;
    return *v != was;
}

/* How hard the spring pulls, and what holds it back: it goes a hundredth
   too far, and rests after a third of a second. */
#define PULL 420.0f
#define HOLD 33.0f
#define STEP 0.004f

int ui_spring(struct spring* s, float goal, float dt)
{
    if(s->v == goal && s->speed == 0)
        return 0;
    for(float left = dt > 0.05f ? 0.05f : dt; left > 0; left -= STEP)
    {
        float t = left < STEP ? left : STEP;
        s->speed += ((goal - s->v) * PULL - s->speed * HOLD) * t;
        s->v += s->speed * t;
    }
    if(fabsf(goal - s->v) < 0.0008f && fabsf(s->speed) < 0.02f)
        *s = (struct spring){goal, 0};
    return 1;
}

float ui_ease(float t)
{
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return t * t * (3 - 2 * t);
}

/* ------------------------------------------------------------------ */

float ui_round(float r)
{
    return r * theme.round;
}

/* A box of large pixels: its corners are missing one. */
static void squares(struct canvas* c, float fx, float fy, float fw, float fh, color_t fill, color_t line)
{
    int x = (int)fx, y = (int)fy, w = (int)fw, h = (int)fh, s = SQUARE;
    canvas_rect(c, x + s, y + s, w - 2 * s, h - 2 * s, fill);
    canvas_rect(c, x + s, y, w - 2 * s, s, line);
    canvas_rect(c, x + s, y + h - s, w - 2 * s, s, line);
    canvas_rect(c, x, y + s, s, h - 2 * s, line);
    canvas_rect(c, x + w - s, y + s, s, h - 2 * s, line);
}

static void lines(struct canvas* c, float x, float y, float w, float h, float t, color_t col)
{
    canvas_round_frame(c, x, y, w, h, 0, t, col);
}

static void matter(struct canvas* c, float x, float y, float w, float h, float r, color_t col, int alpha)
{
    switch(theme.matter)
    {
    case MATTER_SHEET:
        paint_shadow(c, x, y + 10, w, h, r, 34, faded(RGBA(0x1a, 0x24, 0x3a, 40), alpha));
        canvas_round_rect(c, x, y, w, h, r, faded(col, alpha));
        break;
    case MATTER_GLASS: plates_glass(c, x, y, w, h, r, col, alpha + (alpha >> 7)); break;
    case MATTER_INK:
        canvas_rect(c, (int)x, (int)y, (int)w, (int)h, faded(col, alpha));
        lines(c, x, y, w, h, 2, faded(theme.text, alpha));
        break;
    case MATTER_BLOCK:
        canvas_rect(c, (int)x, (int)y, (int)w, (int)h, faded(col, alpha));
        lines(c, x, y, w, h, 6, faded(theme.text, alpha));
        break;
    case MATTER_SQUARES: squares(c, x, y, w, h, faded(col, alpha), faded(RGB(0xff, 0xff, 0xff), alpha)); break;
    default:
        canvas_round_rect(c, x, y, w, h, r, faded(col, alpha));
        canvas_round_frame(c, x, y, w, h, r, 1.5f, faded(theme.line, alpha));
        break;
    }
}

void ui_panel(struct canvas* c, float x, float y, float w, float h, float r, int alpha)
{
    matter(c, x, y, w, h, ui_round(r), theme.panel, alpha);
}

void ui_window(struct canvas* c, float x, float y, float w, float h, float r, int alpha)
{
    matter(c, x, y, w, h, ui_round(r), theme.window, alpha);
}

void ui_ring(struct canvas* c, float x, float y, float w, float h, float r, int alpha)
{
    if(alpha <= 0)
        return;
    if(theme.matter == MATTER_SQUARES)
    {
        squares(c, x - 12, y - 12, w + 24, h + 24, 0, faded(theme.button, alpha));
        return;
    }
    int hard = theme.matter == MATTER_INK || theme.matter == MATTER_BLOCK;
    float apart = hard ? 8 : 5, t = theme.matter == MATTER_BLOCK ? 8 : theme.matter == MATTER_INK ? 3 : 4, out = apart + t;
    canvas_round_frame(c, x - out, y - out, w + 2 * out, h + 2 * out, r > 0 ? r + out : 0, t, faded(theme.matter == MATTER_INK ? theme.tint : theme.button, alpha));
}

void ui_lit(struct canvas* c, float x, float y, float w, float h, float r)
{
    if(theme.matter == MATTER_SQUARES)
    {
        squares(c, x, y, w, h, faded(theme.button, 40), theme.button);
        return;
    }
    r = ui_round(r);
    canvas_round_rect(c, x, y, w, h, r, faded(theme.text, theme.dark ? 48 : 24));
    if(theme.matter == MATTER_BLOCK || theme.matter == MATTER_INK)
        canvas_round_frame(c, x, y, w, h, r, theme.matter == MATTER_BLOCK ? 6 : 2, theme.text);
}

void ui_bar(struct canvas* c, float x, float y, float w, float h, float part, int alpha)
{
    part = part < 0 ? 0 : part > 1 ? 1 : part;
    float r = theme.round > 0 ? h / 2 : 0;
    canvas_round_rect(c, x, y, w, h, r, faded(theme.line, alpha));
    if(part > 0)
        canvas_round_rect(c, x, y, w * part < h ? h : w * part, h, r, faded(theme.tint, alpha));
}

/* ------------------------------------------------------------------ */

int ui_button_width(enum glyph g, const char* label)
{
    int w = font_width(theme.strong, BUTTON_PX, label), sign = g ? hint_glyph_width(g, GLYPH) + 14 : 0;
    return w + sign + (g ? 60 : 84);
}

void ui_shorten(char* label, enum glyph g, float w)
{
    char* size = strstr(label, " \xc2\xb7 ");
    if(size && (float)ui_button_width(g, label) > w)
        *size = 0;
}

static float button_corner(void)
{
    return theme.round <= 0 ? 0 : theme.round < 0.7f ? 14 : BUTTON_H / 2.0f;
}

static void button_back(struct canvas* c, float x, float y, float w, int on, int alpha)
{
    float r = button_corner();
    color_t col = faded(theme.button, alpha);
    if(theme.matter == MATTER_SQUARES)
        squares(c, x, y, w, BUTTON_H, on ? col : faded(theme.panel, alpha), on ? col : faded(theme.line, alpha));
    else if(on)
        canvas_round_rect(c, x, y, w, BUTTON_H, r, col);
    else if(theme.matter == MATTER_GLASS)
        plates_glass(c, x, y, w, BUTTON_H, r, RGBA(0xff, 0xff, 0xff, 46), alpha + (alpha >> 7));
    else
    {
        canvas_round_rect(c, x, y, w, BUTTON_H, r, faded(theme.matter == MATTER_VEIL ? theme.panel : theme.window, alpha));
        canvas_round_frame(c, x, y, w, BUTTON_H, r, theme.matter == MATTER_BLOCK ? 5 : 2, faded(theme.matter == MATTER_BLOCK || theme.matter == MATTER_INK ? theme.text : theme.line, alpha));
    }
}

void ui_button(struct canvas* c, enum glyph g, const char* label, float x, float y, float w, int on, float part, int alpha)
{
    int sign = g ? hint_glyph_width(g, GLYPH) + 14 : 0, room = (int)w - 36 - sign, text = ui_fitted(theme.strong, BUTTON_PX, label, room);
    int at = (int)x + ((int)w - text - sign) / 2;
    color_t ink = faded(on ? theme.on_button : theme.text, alpha);
    button_back(c, x, y, w, on, alpha);
    if(part >= 0)
    {
        /* Its work fills it from the left. */
        struct canvas done = paint_part(c, (int)x, (int)y, (int)(w * (part > 1 ? 1 : part)), BUTTON_H);
        color_t fill = faded(on ? theme.on_button : theme.text, alpha * 56 / 255);
        if(theme.matter == MATTER_SQUARES)
            canvas_rect(&done, SQUARE, SQUARE, (int)w - 2 * SQUARE, BUTTON_H - 2 * SQUARE, fill);
        else
            canvas_round_rect(&done, 0, 0, w, BUTTON_H, button_corner(), fill);
    }
    if(g)
        hint_glyph(c, g, GLYPH, at, (int)y + BUTTON_H / 2, ink);
    font_draw_fit(c, theme.strong, BUTTON_PX, at + sign, (int)y + BUTTON_H / 2 + 10, room, label, ink);
}

void ui_sign(struct canvas* c, enum sign sign, float cx, float cy, float s, color_t col)
{
    float t = s * .1f;
    switch(sign)
    {
    case SIGN_CHECK:
        canvas_line(c, cx - s * .3f, cy + s * .02f, cx - s * .08f, cy + s * .24f, t * 1.2f, col);
        canvas_line(c, cx - s * .1f, cy + s * .24f, cx + s * .32f, cy - s * .22f, t * 1.2f, col);
        break;
    case SIGN_DOWN:
        canvas_line(c, cx, cy - s * .32f, cx, cy + s * .24f, t * 1.2f, col);
        canvas_line(c, cx - s * .24f, cy + s * .02f, cx, cy + s * .28f, t * 1.2f, col);
        canvas_line(c, cx + s * .24f, cy + s * .02f, cx, cy + s * .28f, t * 1.2f, col);
        break;
    case SIGN_WEB:
        canvas_ring(c, cx, cy, s * .45f, t * .7f, col);
        canvas_line(c, cx - s * .42f, cy, cx + s * .42f, cy, t * .6f, col);
        canvas_round_frame(c, cx - s * .2f, cy - s * .43f, s * .4f, s * .86f, s * .2f, t * .6f, col);
        break;
    case SIGN_PAGE:
        canvas_round_frame(c, cx - s * .32f, cy - s * .42f, s * .64f, s * .84f, s * .08f, t * .7f, col);
        for(int i = 0; i < 3; i++)
            canvas_line(c, cx - s * .16f, cy + s * (.17f * (float)i - .17f), cx + s * (i == 2 ? .02f : .16f), cy + s * (.17f * (float)i - .17f), t * .6f, col);
        break;
    default:
        canvas_round_frame(c, cx - s * .26f, cy - s * .44f, s * .52f, s * .88f, s * .12f, t * .7f, col);
        canvas_line(c, cx - s * .07f, cy + s * .31f, cx + s * .07f, cy + s * .31f, t * .6f, col);
        break;
    }
}

void ui_mark(struct canvas* c, float x, float y, float h, color_t bars, color_t dot)
{
    float w = h * .28f, r = theme.round > 0 ? w / 2 : 0;
    canvas_round_rect(c, x, y, w, h, r, bars);
    canvas_round_rect(c, x + h * .72f, y, w, h, r, bars);
    if(r > 0)
        canvas_circle(c, x + h * .5f, y + h * .5f, h * .13f, dot);
    else
        canvas_rect(c, (int)(x + h * .37f), (int)(y + h * .37f), (int)(h * .26f), (int)(h * .26f), dot);
}

void ui_size(uint64_t bytes, char* out, size_t cap)
{
    unsigned tenths = (unsigned)((bytes * 10 + MEGABYTE / 2) / MEGABYTE);
    if(tenths >= 1000)
        snprintf(out, cap, T("size.whole"), (tenths + 5) / 10);
    else
        snprintf(out, cap, T("size.tenths"), tenths / 10, tenths % 10);
}

/* ------------------------------------------------------------------ */

int ui_at_work(const struct shelf_app* s)
{
    return s->task == TASK_WAITING || s->task == TASK_BRINGING || s->task == TASK_INSTALLING || s->task == TASK_REMOVING;
}

enum deed ui_deed(const struct catalog_app* a, const struct shelf_app* s)
{
    if(s->task == TASK_WAITING || s->task == TASK_BRINGING)
        return DEED_CANCEL;
    if(ui_at_work(s))
        return DEED_NONE;
    if(s->here && s->newer)
        return DEED_UPDATE;
    if(s->here)
        return DEED_OPEN;
    (void)a;
    return s->offer.build ? DEED_INSTALL : DEED_NONE;
}

static const char* percent(const struct shelf_app* s, char* out, size_t cap)
{
    snprintf(out, cap, "%d %%", (int)(ui_part(s) * 100));
    return out;
}

void ui_deed_label(enum deed d, const struct shelf_app* s, char* out, size_t cap)
{
    char size[32];
    ui_size(s->offer.size, size, sizeof(size));
    switch(d)
    {
    case DEED_INSTALL: snprintf(out, cap, "%s \xc2\xb7 %s", T(s->task == TASK_FAILED ? "app.again" : "app.install"), size); break;
    case DEED_UPDATE: snprintf(out, cap, T("app.update"), s->offer.version); break;
    case DEED_OPEN: snprintf(out, cap, "%s", T("app.open")); break;
    case DEED_CANCEL: snprintf(out, cap, "%s", s->task == TASK_WAITING ? T("state.waiting") : percent(s, size, sizeof(size))); break;
    default: snprintf(out, cap, "%s", T(s->task == TASK_REMOVING ? "app.removing" : s->task == TASK_INSTALLING ? "app.wait" : "app.soon")); break;
    }
}

static const char* trouble_text(const struct shelf_app* s)
{
    switch(s->trouble)
    {
    case TROUBLE_NO_ANSWER: return T("trouble.no_answer");
    case TROUBLE_DAMAGED: return T("trouble.damaged");
    case TROUBLE_DISK: return T("trouble.disk");
    case TROUBLE_NOTHING: return T("trouble.nothing");
    default: return T("trouble.refused");
    }
}

color_t ui_state(const struct catalog_app* a, const struct shelf_app* s, char* out, size_t cap)
{
    char done[32], total[32];
    switch(s->task)
    {
    case TASK_WAITING: snprintf(out, cap, "%s", T("state.waiting")); return theme.text2;
    case TASK_BRINGING:
        ui_size(s->done, done, sizeof(done));
        ui_size(s->total, total, sizeof(total));
        snprintf(out, cap, T(s->carried ? "state.copying" : "state.bringing"), done, total);
        return theme.text;
    case TASK_INSTALLING: snprintf(out, cap, "%s", T("state.installing")); return theme.text;
    case TASK_REMOVING: snprintf(out, cap, "%s", T("app.removing")); return theme.text;
    case TASK_FAILED:
        if(s->trouble == TROUBLE_REFUSED && s->code)
            snprintf(out, cap, "%s (0x%08X)", trouble_text(s), s->code);
        else
            snprintf(out, cap, "%s", trouble_text(s));
        return theme.bad;
    default: break;
    }
    if(s->here && s->newer)
    {
        snprintf(out, cap, T("state.newer"), s->offer.version, s->version);
        return theme.text;
    }
    if(s->here)
    {
        snprintf(out, cap, "%s%s%s", T("state.here"), s->version[0] ? " \xc2\xb7 " : "", s->version);
        return theme.good;
    }
    if(!s->offer.build)
    {
        snprintf(out, cap, "%s", T("state.soon"));
        return theme.text;
    }
    snprintf(out, cap, "%s \xc2\xb7 %s", T(s->carried ? "state.carried" : "state.absent"), s->offer.version);
    (void)a;
    return theme.text2;
}

/* Bringing it is most of the way; the console's part, the rest. */
#define BROUGHT 0.8f

float ui_part(const struct shelf_app* s)
{
    float part = s->total ? (float)((double)s->done / (double)s->total) : 0;
    part = part > 1 ? 1 : part;
    if(s->task == TASK_BRINGING)
        return part * BROUGHT;
    if(s->task == TASK_INSTALLING)
        return BROUGHT + part * (1 - BROUGHT);
    return s->here ? 1.0f : 0.0f;
}
