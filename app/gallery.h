#ifndef HALAL_GALLERY_H
#define HALAL_GALLERY_H

#include "archive.h"
#include "sprite.h"

/* The images on the screen, unpacked on a thread of their own: a frame
   never waits for one. Those of the app come from its own file, those of
   the catalog from the shelf, and app/maker.h makes others of them, under
   the names it gives. Only the thread of the screen calls these. */

/* bytes: what the images kept may take. 0, or -1. */
int gallery_open(const struct archive* art, size_t bytes);
void gallery_close(void);

/* The image of that name, or NULL while it is on its way, or when there is
   none. *alpha, when it is asked for: 0 to 256, how much of it to show: one
   that was there before it was needed is shown at once, one that comes
   while its place is on the screen comes up. It is good until the next
   gallery_step(). */
const struct sprite* gallery_get(const char* name, int* alpha);
/* One that may be needed soon: after all of those that are. */
void gallery_expect(const char* name);
/* From on to off, all that is asked for is only expected: a screen drawn
   out of sight brings what it takes. */
void gallery_ahead(int on);
/* Those that are expected and not begun are not any more. */
void gallery_forget(void);
/* Nothing is left to bring but what the network has. */
int gallery_idle(void);
/* There is no room for more than what is there: to expect others would only
   send away those that may be needed. */
int gallery_full(void);
/* How many images were asked for, and not there, since gallery_drawing() or
   gallery_ahead(1). */
int gallery_missing(void);
/* The screen is about to be drawn: what is asked for from now on stays
   until the next time it is, since it is what one sees. */
void gallery_drawing(void);
/* Lets go of the images nobody asked for lately when they take too much
   room: 1 when one came, or is coming up. */
int gallery_step(float dt);
/* Those that were not there may be now. */
void gallery_retry(void);
/* Waits for all of those asked for (to draw a screen on a computer). */
void gallery_wait(void);

#endif
