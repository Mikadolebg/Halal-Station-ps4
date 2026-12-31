#ifndef HALAL_UI_H
#define HALAL_UI_H

#include <stddef.h>
#include <stdint.h>

#include "canvas.h"
#include "hints.h"
#include "para.h"
#include "shelf.h"

/* What the screens share, drawn as the theme in use has it. */

/* What a television may cut off its edges stays empty. */
#define SAFE_X 96
#define SAFE_Y 54

/* The language in use reads from the right. */
int ui_rtl(void);

/* The width of text, max_w when it is cut to it. */
int ui_fitted(int style, int px, const char* text, int max_w);
/* Text centred on cx, or ending at x. */
void ui_centred(struct canvas* c, int style, int px, int cx, int y, int max_w, const char* text, color_t col);
void ui_right(struct canvas* c, int style, int px, int x, int y, int max_w, const char* text, color_t col);
/* On the side of a column, w wide, the language in use begins from; and a
   paragraph the same way. */
void ui_begin(struct canvas* c, int style, int px, int x, int y, int w, const char* text, color_t col);
void ui_para(struct canvas* c, const struct para* p, int style, int px, int x, int y, int w, int step, color_t col);

/* ------------------------------------------------------------------ */
/* What moves                                                          */

/* v goes to goal, most of the way in a tenth of a second: 1 while it
   moves. */
int ui_approach(float* v, float goal, float dt);
/* The same as a spring does it: it takes its speed along when the goal
   changes, and goes a hair too far before it settles. */
struct spring
{
    float v, speed;
};
int ui_spring(struct spring* s, float goal, float dt);
/* 0 to 1, slow at both ends. */
float ui_ease(float t);

/* ------------------------------------------------------------------ */
/* Matter                                                              */

/* A corner of the theme in use: r for DAY. */
float ui_round(float r);
/* A panel, and a window, which nothing shows through. alpha 0 to 255. */
void ui_panel(struct canvas* c, float x, float y, float w, float h, float r, int alpha);
void ui_window(struct canvas* c, float x, float y, float w, float h, float r, int alpha);
/* What says that this one is chosen: around the box, r its corners. */
void ui_ring(struct canvas* c, float x, float y, float w, float h, float r, int alpha);
/* The same for a line of a list. */
void ui_lit(struct canvas* c, float x, float y, float w, float h, float r);
/* A progress bar, part 0 to 1. */
void ui_bar(struct canvas* c, float x, float y, float w, float h, float part, int alpha);

/* A button of the screen, on when it is chosen, with the controller's own
   in it (G_NONE: without). part: how far its work is, less than 0 for
   none. Its width is given by ui_button_width(). */
#define BUTTON_H 74
int ui_button_width(enum glyph g, const char* label);
void ui_button(struct canvas* c, enum glyph g, const char* label, float x, float y, float w, int on, float part, int alpha);

/* Without the size it ends with, when it is too long for a button that
   wide. */
void ui_shorten(char* label, enum glyph g, float w);

/* Small signs, s pixels large around a point. */
enum sign
{
    SIGN_CHECK,
    SIGN_DOWN, /* to bring */
    SIGN_PHONE,
    SIGN_WEB,
    SIGN_PAGE
};
void ui_sign(struct canvas* c, enum sign sign, float cx, float cy, float s, color_t col);
/* The mark of Halal Station: two bars and what is between them. */
void ui_mark(struct canvas* c, float x, float y, float h, color_t bars, color_t dot);

/* "6.6 MB", in the language in use. */
void ui_size(uint64_t bytes, char* out, size_t cap);

/* ------------------------------------------------------------------ */
/* What can be done with an app now, the same wherever it is shown.    */

enum deed
{
    DEED_NONE,
    DEED_INSTALL,
    DEED_UPDATE,
    DEED_OPEN,
    DEED_CANCEL
};

enum deed ui_deed(const struct catalog_app* a, const struct shelf_app* s);
/* What its button says: "Install - 6.6 MB", or how its work goes. */
void ui_deed_label(enum deed d, const struct shelf_app* s, char* out, size_t cap);
/* Where the app is: "Installed - 1.1", with its colour. */
color_t ui_state(const struct catalog_app* a, const struct shelf_app* s, char* out, size_t cap);
/* How far its work is, 0 to 1. */
float ui_part(const struct shelf_app* s);
int ui_at_work(const struct shelf_app* s);

#endif
