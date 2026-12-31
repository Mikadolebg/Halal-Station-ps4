#include <string.h>

#include "font.h"

/* Text without FreeType: every byte is half as wide as it is high, and
   draws nothing. */

int font_width(int style, int px, const char* utf8)
{
    (void)style;
    return (int)strlen(utf8) * px / 2;
}

int font_draw(struct canvas* c, int style, int px, int x, int y, const char* utf8, color_t col)
{
    (void)c, (void)x, (void)y, (void)col;
    return font_width(style, px, utf8);
}

int font_draw_fit(struct canvas* c, int style, int px, int x, int y, int max_w, const char* utf8, color_t col)
{
    int w = font_draw(c, style, px, x, y, utf8, col);
    return w < max_w ? w : max_w;
}

void font_prefer(const char* lang)
{
    (void)lang;
}

int font_signs(const char* utf8)
{
    (void)utf8;
    return 1;
}
