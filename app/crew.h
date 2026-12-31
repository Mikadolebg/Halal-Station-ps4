#ifndef HALAL_CREW_H
#define HALAL_CREW_H

/* Threads that share the large areas of the screen with the one that
   draws it: one of the console's cores alone cannot fill two million
   pixels sixty times a second. */

/* They help the thread that calls this one. 0, or -1; until then, and for
   any other thread, crew_rows() does everything itself. */
int crew_start(int helpers);
void crew_stop(void);

/* Calls work(ctx, a, b) on parts of the rows y0 to y1 - 1, all of them
   once, and returns when they are done. width: the pixels of a row; a
   small area is not worth sharing. */
void crew_rows(int y0, int y1, int width, void (*work)(const void* ctx, int y0, int y1), const void* ctx);

#endif
