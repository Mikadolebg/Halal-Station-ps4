#ifndef HALAL_BULK_H
#define HALAL_BULK_H

#include <stddef.h>

/* Memory for what is as large as the screen and stays as long as the app:
   zeros, or NULL. The console has two stores of it, and gives a small app
   less of each than a game: malloc()'s is left to all that is smaller, and
   only used when the other has nothing. It is never given back there. */
void* bulk_get(size_t bytes);
void bulk_free(void* p);

/* What is left of both, for the log and for what adapts to it: 0 when the
   console does not say. */
struct bulk_left
{
    size_t heap, direct;
};
struct bulk_left bulk_left(void);

#endif
