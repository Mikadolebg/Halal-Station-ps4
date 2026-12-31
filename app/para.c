#include "para.h"

#include <stdint.h>
#include <string.h>

#include "font.h"
#include "text.h"

#define LINE_BYTES 512

static int width_of(int style, int px, const char* s, int len)
{
    char line[LINE_BYTES];
    if(len >= LINE_BYTES)
        len = LINE_BYTES - 1;
    memcpy(line, s, (size_t)len);
    line[len] = 0;
    return font_width(style, px, line);
}

/* Bytes of the character at s, and whether a line may end after it. */
static int character(const char* s, int* may_break)
{
    unsigned char c = (unsigned char)*s;
    int n = c < 0x80 ? 1 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4;
    *may_break = c == ' ' || (c >= 0xe3 && c <= 0xed) || c >= 0xf0;
    for(int i = 1; i < n; i++)
        if(!s[i])
            return i;
    return n;
}

/* The bytes of a word that fit, when all of it does not: an address, a
   checksum. */
static int cut_word(int style, int px, const char* text, int len, int width)
{
    int fits = 0, unused;
    for(int n = 0; n < len; fits = n)
    {
        n += character(text + n, &unused);
        if(n >= LINE_BYTES || width_of(style, px, text, n) > width)
            break;
    }
    return fits ? fits : character(text, &unused);
}

/* The bytes of the first line of text. */
static int first_line(int style, int px, const char* text, int width)
{
    int len = 0, fits = 0;
    for(;;)
    {
        int end = !text[len] || text[len] == '\n', may_break = 0, step = end ? 0 : character(text + len, &may_break);
        int upto = text[len] == ' ' || end ? len : len + step;
        if(end || may_break)
        {
            if(upto >= LINE_BYTES || width_of(style, px, text, upto) > width)
                return fits ? fits : cut_word(style, px, text, upto, width);
            fits = upto;
        }
        if(end)
            return fits ? fits : len;
        len += step;
    }
}

void para_cut(struct para* p, int style, int px, const char* text, int width, int most)
{
    p->n = p->more = 0;
    most = most > PARA_LINES ? PARA_LINES : most;
    while(*text == ' ' || *text == '\n')
        text++;
    while(*text)
    {
        if(p->n == most)
        {
            p->more = 1;
            return;
        }
        int len = first_line(style, px, text, width);
        p->at[p->n] = text;
        p->len[p->n++] = len;
        text += len;
        while(*text == ' ')
            text++;
        if(*text == '\n')
            text++;
    }
}

int para_rtl(const struct para* p)
{
    uint32_t cps[TEXT_MAX];
    return p->n && text_rtl(cps, text_decode(p->at[0], cps, TEXT_MAX));
}

/* A line reads the way its paragraph does, whatever its own first letter:
   a mark that is not drawn says so before it. */
#define MARK_BYTES 3
static void directed(char* out, const char* line, int len, int rtl)
{
    memcpy(out, rtl ? "\xe2\x80\x8f" : "\xe2\x80\x8e", MARK_BYTES);
    memcpy(out + MARK_BYTES, line, (size_t)len);
    out[MARK_BYTES + len] = 0;
}

void para_draw(const struct para* p, struct canvas* c, int style, int px, int x, int y, int width, int step, color_t col)
{
    int rtl = para_rtl(p);
    for(int i = 0; i < p->n; i++, y += step)
    {
        char line[LINE_BYTES + MARK_BYTES];
        int len = p->len[i] < LINE_BYTES ? p->len[i] : LINE_BYTES - 1;
        if(y < -px || y > c->h + 2 * px || !len)
            continue;
        directed(line, p->at[i], len, rtl);
        font_draw(c, style, px, rtl ? x + width - font_width(style, px, line) : x, y, line, col);
    }
}
