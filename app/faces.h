#ifndef HALAL_FACES_H
#define HALAL_FACES_H

#include "archive.h"

/* Loads the letters of the themes, which come with the images of the app.
   The console's FreeType is asked to open files, as for its own fonts: they
   are put in folder first, once for each version of them. After
   font_init(). How many are missing: the themes do without. */
int faces_load(const struct archive* art, const char* folder);

#endif
