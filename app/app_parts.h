#ifndef HALAL_APP_PARTS_H
#define HALAL_APP_PARTS_H

#include "app.h"

/* What app/app.c, app/screen.c and app/ahead.c share. */

/* Nothing goes away, and what comes is all there. */
int turn_done(const struct turn* t);
/* Where what comes is, in pixels from its place, and how much of it
   shows: 0 to 1. */
float turn_at(const struct turn* t);
float turn_part(const struct turn* t);

/* A view as it will be, drawn out of sight: 1 when none of its images is
   missing. They are asked for before all others. */
int screen_ready(struct app* a);
/* Keeps in a->old what the screen shows now, or its view alone, without
   what is at the top. */
void screen_keep(struct app* a);
void screen_keep_view(struct app* a);
/* The pictures of the themes are drawn over everything, since they are the
   same in all of them. */
int screen_looks_apart(const struct app* a);

/* The background an app has in the theme in use; calm: behind words. */
void app_plate(const struct app* a, int app, int slide, int calm, char* recipe);

/* Nothing moves: draws out of sight, one at a time, what may be shown
   next, so that its images are there and its letters are drawn. */
void ahead_draw(struct app* a);
/* The apps beside the first one, and its page, all at once: before
   anything shows. */
void ahead_begin(struct app* a);

#endif
