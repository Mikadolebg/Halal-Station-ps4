#ifndef HALAL_PLATES_H
#define HALAL_PLATES_H

#include "canvas.h"
#include "theme.h"

/* What is behind everything: a picture as large as the screen, made by
   app/maker.h, and the way from one to the next. There is one screen, and
   one of these. */

/* 0, or -1 without memory. */
int plates_open(void);
void plates_close(void);

/* What the theme in use puts there. image: a screen of the app (or NULL),
   color: its own, place: which one it is on the shelf. calm: for the
   screens one reads on. */
void plates_of_app(char* recipe, const char* image, color_t color, int place, int calm);

/* That one is to be there, as soon as it is made: the change takes that
   long. At once: without a change. */
void plates_want(const char* recipe, enum passage passage, float seconds);
void plates_at_once(void);
/* Asks for one that may come next. */
void plates_expect(const char* recipe);
/* 1 when what is there changed. */
int plates_step(float dt);
/* The one that was asked for is all there. */
int plates_ready(void);
/* What is there now: good until the next call; or drawn in to, which is
   faster while it changes. */
const struct canvas* plates_draw(void);
void plates_draw_in(struct canvas* to);

/* Where theme.live says so, waves run over it: time passes for them. */
void plates_move(float dt);
/* What is there, and over, whose colours are multiplied by their alpha. */
void plates_draw_under(struct canvas* to, const struct canvas* over);
/* Until it is called with 0, that colour is there instead. */
void plates_blank(color_t col);

/* A pane of glass over it. */
void plates_glass(struct canvas* c, float x, float y, float w, float h, float r, color_t tint, int alpha);

#endif
