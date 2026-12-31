#ifndef HALAL_FONT_H
#define HALAL_FONT_H

#include <stddef.h>

#include "canvas.h"

/* Text with FreeType. Each glyph is rendered once per size and kept in a
   cache. A code point missing from the style's face is taken from the
   faces of other scripts (Arabic, Japanese, Chinese, Korean). Text goes
   through app/text.h first: Arabic is joined and every line drawn in the
   order it reads. */

/* The styles a text can have. The first two are the console's own; the
   others are the voices of the themes (art/): they have the letters of the
   languages of Europe, and a text they cannot write whole takes one of the
   first two, rather than two kinds of letters in a word. */
enum font_style
{
    FONT_REGULAR,
    FONT_MEDIUM,
    /* Faces that fill in for the two above, by slot: not styles. */
    FONT_ARABIC,
    FONT_ARABIC_MEDIUM, /* tried first for FONT_MEDIUM */
    FONT_JAPANESE,
    FONT_CHINESE,
    FONT_KOREAN,
    FONT_DAY,           /* titles, clear and round */
    FONT_SERIF,         /* titles of a printed page, */
    FONT_ITALIC,        /* its captions */
    FONT_TEXT,          /* and what one reads there */
    FONT_POSTER,        /* very bold and wide */
    FONT_AIR,           /* very thin and large */
    FONT_FACES,
    FONT_PIXEL = FONT_FACES, /* made of large squares; any script */
    FONT_SIGNS,              /* capitals with the signs of the buttons among them (app/signs.h), */
    FONT_GLOW                /* and the light around them: nothing for a text they cannot write */
};

/* FreeType itself: 0, or a FreeType error code. */
int font_init(void);

/* Loads the face of slot (a font_style or a font_face) from path: 0, or a
   FreeType error code. Text is drawn once the regular face is there; a
   missing medium face is replaced by the regular one. */
int font_add(int slot, const char* path);
/* The letters of FONT_PIXEL (art/pixel.font), which stay the caller's. */
void font_pixels(const void* data, size_t len);

/* Chinese characters take the shapes of the language shown (its code,
   "zh-Hans"): the Chinese face first for Chinese, the Korean one for
   Korean, the Japanese one otherwise. */
void font_prefer(const char* lang);

int font_width(int style, int px, const char* utf8);
/* FONT_SIGNS can write all of it. */
int font_signs(const char* utf8);

/* Draws utf8 with its baseline at y; returns the width drawn. */
int font_draw(struct canvas* c, int style, int px, int x, int y, const char* utf8, color_t col);

/* Same, cut with an ellipsis to fit in max_w pixels (where the line ends:
   on the left for Arabic). */
int font_draw_fit(struct canvas* c, int style, int px, int x, int y, int max_w, const char* utf8, color_t col);

#endif
