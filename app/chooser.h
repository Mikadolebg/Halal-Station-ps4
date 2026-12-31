#ifndef HALAL_CHOOSER_H
#define HALAL_CHOOSER_H

#include "canvas.h"
#include "input.h"
#include "theme.h"
#include "ui.h"

/* The themes, each as a small picture of the screen it makes: the app
   takes the one that is chosen at once. Those pictures and what says which
   one is chosen are the same in every theme, and are drawn over the change
   from one to the next: they are what one's eyes hold on to. */
struct chooser
{
    int chosen;
    struct spring x, y; /* the cursor, in columns and rows */
    struct spring open[THEME_COUNT];
};

void chooser_init(struct chooser* h, int theme);
/* 1 when another one is chosen. */
int chooser_press(struct chooser* h, const struct press* p);
int chooser_step(struct chooser* h, float dt, int calm);
/* What is under the pictures, as the theme in use has it; and them. */
void chooser_draw(const struct chooser* h, struct canvas* c);
void chooser_draw_looks(const struct chooser* h, struct canvas* c);
/* The nearest to the chosen one, from 0: what may be chosen next. Less than
   0 when there is none. */
int chooser_near(const struct chooser* h, int n);
/* The middle of a picture that is not chosen. */
void chooser_middle(int i, int* x, int* y);

#endif
