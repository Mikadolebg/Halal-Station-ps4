#include "font.h"

#include <stdlib.h>
#include <string.h>

#include <ft2build.h>
#include FT_FREETYPE_H

#include "file.h" /* le32 */
#include "signs.h"
#include "text.h"

#ifdef HALAL_PS4
/* The OpenOrbis copy of freetype.h leaves these out (its proto-include.h
   declares them along with Sony's internal structures): the standard
   FreeType prototypes. */
FT_Error FT_Init_FreeType(FT_Library* alibrary);
FT_Error FT_New_Face(FT_Library library, const char* path, FT_Long face_index, FT_Face* aface);
FT_UInt FT_Get_Char_Index(FT_Face face, FT_ULong charcode);
FT_Error FT_Load_Glyph(FT_Face face, FT_UInt glyph_index, FT_Int32 load_flags);
#endif

#define CJK_FACES 3

/* Unhinted outlines. The console's FreeType keeps its hinting modules
   (pshinter, autofit) in libSceFreeTypeHinter, which the FreeType module
   loaded here does not bring; at these sizes, unhinted text reads as well
   on a television. */
#define LOAD_FLAGS (FT_LOAD_RENDER | FT_LOAD_NO_HINTING)

/* Open addressing; flushed when three quarters full. A screen of text uses
   a few hundred glyphs per size. */
#define CACHE_SIZE 8192

#define ELLIPSIS 0x2026

struct glyph
{
    uint32_t cp;
    uint16_t px;
    uint8_t style;
    uint8_t used;
    int16_t left, top; /* bitmap position from the pen, top above the baseline */
    uint16_t w, h;
    int advance; /* in 64ths of a pixel */
    uint8_t* bits;
};

static FT_Library g_lib;
static FT_Face g_face[FONT_FACES];
static int g_face_px[FONT_FACES];
static struct glyph g_cache[CACHE_SIZE];
static size_t g_cached;
static int g_cjk[CJK_FACES] = {FONT_JAPANESE, FONT_CHINESE, FONT_KOREAN};

int font_init(void)
{
    return FT_Init_FreeType(&g_lib);
}

int font_add(int slot, const char* path)
{
    if(slot < 0 || slot >= FONT_FACES || !g_lib)
        return -1;
    FT_Face f;
    int rc = FT_New_Face(g_lib, path, 0, &f);
    if(rc != 0)
        return rc;
    g_face[slot] = f;
    return 0;
}

/* The face a style draws with: the medium one may be missing. */
static int face_of(int style)
{
    return style < FONT_FACES && g_face[style] ? style : FONT_REGULAR;
}

/* The style of the console that is nearest to one of the themes. */
static int plain_of(int style)
{
    return style == FONT_REGULAR || style == FONT_TEXT || style == FONT_ITALIC || style == FONT_AIR ? FONT_REGULAR : FONT_MEDIUM;
}

/* What says how a line reads, and is not drawn (app/para.c). */
static int is_mark(uint32_t cp)
{
    return cp == 0x200e || cp == 0x200f || cp == 0xa0;
}

/* The style that writes all of the line: that one, or the console's. */
static int style_for(int style, const uint32_t* cps, size_t n)
{
    if(style == FONT_SIGNS || style == FONT_GLOW)
    {
        for(size_t i = 0; i < n; i++)
            if(!is_mark(cps[i]) && !signs_have(cps[i]))
                return FONT_MEDIUM;
        return style;
    }
    if(style < FONT_DAY || style >= FONT_FACES)
        return style;
    if(!g_face[style])
        return plain_of(style);
    for(size_t i = 0; i < n; i++)
        if(cps[i] > ' ' && cps[i] != ELLIPSIS && !is_mark(cps[i]) && !FT_Get_Char_Index(g_face[style], cps[i]))
            return plain_of(style);
    return style;
}

static void flush_cache(void)
{
    for(size_t i = 0; i < CACHE_SIZE; i++)
    {
        free(g_cache[i].bits);
        g_cache[i].bits = NULL;
        g_cache[i].used = 0;
    }
    g_cached = 0;
}

void font_prefer(const char* lang)
{
    int order[CJK_FACES] = {FONT_JAPANESE, FONT_CHINESE, FONT_KOREAN};
    if(!strncmp(lang, "zh", 2))
        order[0] = FONT_CHINESE, order[1] = FONT_JAPANESE;
    else if(!strcmp(lang, "ko"))
        order[0] = FONT_KOREAN, order[2] = FONT_JAPANESE;
    if(memcmp(order, g_cjk, sizeof(order)) != 0)
    {
        memcpy(g_cjk, order, sizeof(order));
        flush_cache();
    }
}

/* The face holding cp for style, and its glyph index there; the style's
   own face and index 0 (its "missing" glyph) when none has it. */
static int face_for(int style, uint32_t cp, FT_UInt* index)
{
    int chain[3 + CJK_FACES], n = 0;
    chain[n++] = face_of(style);
    if(style == FONT_MEDIUM || style == FONT_PIXEL)
        chain[n++] = FONT_ARABIC_MEDIUM;
    chain[n++] = FONT_ARABIC;
    for(int i = 0; i < CJK_FACES; i++)
        chain[n++] = g_cjk[i];
    for(int i = 0; i < n; i++)
        if(g_face[chain[i]] && (*index = FT_Get_Char_Index(g_face[chain[i]], cp)) != 0)
            return chain[i];
    *index = 0;
    return chain[0];
}

static int set_size(int face, int px)
{
    if(g_face_px[face] == px)
        return 0;
    if(FT_Set_Pixel_Sizes(g_face[face], 0, (FT_UInt)px) != 0)
        return -1;
    g_face_px[face] = px;
    return 0;
}

/* The letters of the transliterations of Arabic that the console's fonts
   lack, made of ones they have. */
enum making
{
    SMALL_RAISED, /* the letter alone, small and high */
    DOT_BELOW,
    LINE_BELOW,
    SAME_AS
};

static const struct made
{
    uint32_t cp;
    uint8_t how;
    uint16_t from;
} kMade[] = {
    {0x1d9c, SMALL_RAISED, 'c'}, /* the ayn, as a raised c */
    {0x1e0c, DOT_BELOW, 'D'},    {0x1e0d, DOT_BELOW, 'd'}, {0x1e24, DOT_BELOW, 'H'},  {0x1e25, DOT_BELOW, 'h'},
    {0x1e62, DOT_BELOW, 'S'},    {0x1e63, DOT_BELOW, 's'}, {0x1e6c, DOT_BELOW, 'T'},  {0x1e6d, DOT_BELOW, 't'},
    {0x1e92, DOT_BELOW, 'Z'},    {0x1e93, DOT_BELOW, 'z'}, {0x1e6e, LINE_BELOW, 'T'}, {0x1e6f, LINE_BELOW, 't'},
    {0x1e0e, LINE_BELOW, 'D'},   {0x1e0f, LINE_BELOW, 'd'}, {0x2be, SAME_AS, 0x2019}, {0x2bf, SAME_AS, 0x2018},
};

static const struct made* made_of(uint32_t cp)
{
    for(size_t i = 0; i < sizeof(kMade) / sizeof(kMade[0]); i++)
        if(kMade[i].cp == cp)
            return &kMade[i];
    return NULL;
}

/* A mark drawn under the letter g holds: a dot, or a line as wide as
   three. */
static void add_below(struct glyph* g, int px, int wide)
{
    int size = px / 9 > 2 ? px / 9 : 2, w = wide ? 3 * size : size, at = px / 9; /* from the baseline down */
    int x = g->left + ((int)g->w - w) / 2, foot = at + size, h = g->top + foot;
    if((int)g->w < w || h <= (int)g->h || !g->bits)
        return;
    uint8_t* bits = calloc((size_t)g->w, (size_t)h);
    if(!bits)
        return;
    memcpy(bits, g->bits, (size_t)g->w * g->h);
    for(int row = h - size; row < h; row++)
        memset(bits + (size_t)row * g->w + (x - g->left), 255, (size_t)w);
    free(g->bits);
    g->bits = bits;
    g->h = (uint16_t)h;
}

static void render(struct glyph* g, int style, int px, uint32_t cp);

static void make(struct glyph* g, int style, int px, const struct made* m)
{
    render(g, style, m->how == SMALL_RAISED ? px * 64 / 100 : px, m->from);
    if(m->how == SMALL_RAISED)
        g->top = (int16_t)(g->top + px * 34 / 100);
    else if(m->how != SAME_AS)
        add_below(g, px, m->how == LINE_BELOW);
}

/* Large letters stand closer to each other, in 64ths of a pixel. Not those
   that are joined. */
static int tracking(int style, int px, uint32_t cp)
{
    if(cp >= 0x590 || px < 44)
        return 0;
    return -px * (style == FONT_POSTER ? 2 : 1);
}

/* ------------------------------------------------------------------ */
/* Letters made of squares                                             */

/* art/pixel.font: "HPIX", how many letters, sixteen bytes for each, then
   their squares, a byte each (tools/art/fonts.py). */
#define PIXEL_HEAD  8
#define PIXEL_ENTRY 16
#define SQUARE      3 /* the smallest there are */
#define HARD        104 /* what of a square an outline has to cover */

static const uint8_t* g_pixels;
static size_t g_pixels_len, g_pixels_n;

void font_pixels(const void* data, size_t len)
{
    const uint8_t* p = data;
    g_pixels = NULL;
    if(!p || len < PIXEL_HEAD || memcmp(p, "HPIX", 4) != 0)
        return;
    g_pixels_n = le32(p + 4);
    g_pixels_len = len;
    if(g_pixels_n <= (len - PIXEL_HEAD) / PIXEL_ENTRY)
        g_pixels = p;
}

/* Of the sizes the letters come in, the one that makes px with the largest
   squares, and how large these are. */
static int squares_for(int px, int* square)
{
    static const int sizes[] = {9, 10, 11, 16};
    int best = 9;
    *square = SQUARE;
    for(size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++)
        for(int k = SQUARE; k <= 16; k++)
            if(abs(sizes[i] * k - px) < abs(best * *square - px))
                best = sizes[i], *square = k;
    return best;
}

static const uint8_t* pixel_entry(uint32_t cp, int size)
{
    for(size_t i = 0; g_pixels && i < g_pixels_n; i++)
    {
        const uint8_t* e = g_pixels + PIXEL_HEAD + i * PIXEL_ENTRY;
        if(le32(e) == cp && e[4] == size)
            return e;
    }
    return NULL;
}

/* w by h bytes, each made a square. */
static void enlarge(struct glyph* g, const uint8_t* from, int w, int h, int square)
{
    g->bits = malloc((size_t)(w * square) * (size_t)(h * square));
    if(!g->bits)
        return;
    g->w = (uint16_t)(w * square);
    g->h = (uint16_t)(h * square);
    for(int y = 0; y < g->h; y++)
        for(int x = 0; x < g->w; x++)
            g->bits[(size_t)y * g->w + (size_t)x] = from[(y / square) * w + x / square];
}

static void render_pixels(struct glyph* g, int px, uint32_t cp)
{
    int square, size = squares_for(px, &square);
    const uint8_t* e = pixel_entry(cp, size);
    if(e)
    {
        int w = e[7], h = e[8];
        size_t at = PIXEL_HEAD + g_pixels_n * PIXEL_ENTRY + le32(e + 12);
        g->left = (int16_t)((int8_t)e[5] * square);
        g->top = (int16_t)((int8_t)e[6] * square);
        g->advance = e[9] * square * 64;
        if(w && h && at + (size_t)(w * h) <= g_pixels_len)
            enlarge(g, g_pixels + at, w, h, square);
        return;
    }
    /* Another script: its outline in small, each point there or not. Two
       pixels wide, to stay readable. */
    struct glyph small = {0};
    square = px < 60 ? 2 : px / 24;
    render(&small, FONT_MEDIUM, px / square, cp);
    for(size_t i = 0; small.bits && i < (size_t)small.w * small.h; i++)
        small.bits[i] = small.bits[i] > HARD ? 255 : 0;
    g->left = (int16_t)(small.left * square);
    g->top = (int16_t)(small.top * square);
    g->advance = small.advance * square;
    if(small.bits)
        enlarge(g, small.bits, small.w, small.h, square);
    free(small.bits);
}

static void render(struct glyph* g, int style, int px, uint32_t cp)
{
    if(style == FONT_PIXEL)
    {
        render_pixels(g, px, cp);
        return;
    }
    if(style == FONT_SIGNS || style == FONT_GLOW)
    {
        struct signs_glyph s;
        signs_draw(&s, cp, px, style == FONT_GLOW);
        g->bits = s.bits;
        g->w = (uint16_t)s.w, g->h = (uint16_t)s.h;
        g->left = (int16_t)s.left, g->top = (int16_t)s.top;
        g->advance = s.advance;
        return;
    }
    FT_UInt index;
    int face = face_for(style, cp, &index);
    const struct made* m = index ? NULL : made_of(cp);
    if(m)
    {
        make(g, style, px, m);
        return;
    }
    if(set_size(face, px) != 0 || FT_Load_Glyph(g_face[face], index, LOAD_FLAGS) != 0)
        return;
    FT_GlyphSlot s = g_face[face]->glyph;
    g->advance = (int)s->advance.x + tracking(style, px, cp);
    g->left = (int16_t)s->bitmap_left;
    g->top = (int16_t)s->bitmap_top;
    if(s->bitmap.pixel_mode != FT_PIXEL_MODE_GRAY || !s->bitmap.width || !s->bitmap.rows || !s->bitmap.buffer)
        return;
    g->w = (uint16_t)s->bitmap.width;
    g->h = (uint16_t)s->bitmap.rows;
    g->bits = malloc((size_t)g->w * g->h);
    if(!g->bits)
    {
        g->w = g->h = 0;
        return;
    }
    for(unsigned y = 0; y < g->h; y++)
        memcpy(g->bits + (size_t)y * g->w, s->bitmap.buffer + (ptrdiff_t)y * s->bitmap.pitch, g->w);
}

static const struct glyph* glyph(int style, int px, uint32_t cp)
{
    if(g_cached >= CACHE_SIZE * 3 / 4)
        flush_cache();
    size_t h = ((size_t)cp * 2654435761u ^ (size_t)px * 40503u ^ (size_t)style * 977u) & (CACHE_SIZE - 1);
    for(;; h = (h + 1) & (CACHE_SIZE - 1))
    {
        struct glyph* g = &g_cache[h];
        if(!g->used)
        {
            memset(g, 0, sizeof(*g));
            g->used = 1;
            g->cp = cp;
            g->px = (uint16_t)px;
            g->style = (uint8_t)style;
            g_cached++;
            render(g, style, px, cp);
            return g;
        }
        if(g->cp == cp && g->px == px && g->style == style)
            return g;
    }
}

static int width_of(int style, int px, const uint32_t* cps, size_t n)
{
    int w = 0;
    for(size_t i = 0; i < n; i++)
        w += glyph(style, px, cps[i])->advance;
    return (w + 32) >> 6;
}

/* The first n code points of logical, then the ellipsis when cut, as
   drawn: into line, their count. */
static size_t lay_out(const uint32_t* logical, size_t n, int cut, uint32_t* line)
{
    memcpy(line, logical, n * sizeof(*line));
    if(cut)
        line[n++] = ELLIPSIS;
    return text_visual(line, n);
}

int font_signs(const char* utf8)
{
    uint32_t cps[TEXT_MAX];
    size_t n = text_decode(utf8, cps, TEXT_MAX - 1);
    return style_for(FONT_SIGNS, cps, n) == FONT_SIGNS;
}

int font_width(int style, int px, const char* utf8)
{
    if(!g_face[FONT_REGULAR])
        return 0;
    /* As much of the text as font_draw_fit draws. */
    uint32_t line[TEXT_MAX];
    size_t n = text_decode(utf8, line, TEXT_MAX - 1);
    style = style_for(style, line, n);
    n = text_visual(line, n);
    return width_of(style, px, line, n);
}

int font_draw(struct canvas* c, int style, int px, int x, int y, const char* utf8, color_t col)
{
    return font_draw_fit(c, style, px, x, y, 0, utf8, col);
}

static void draw_glyph(struct canvas* c, const struct glyph* g, int x, int y, color_t col)
{
    if(g->bits)
        canvas_mask(c, x + g->left, y - g->top, g->bits, g->w, g->h, g->w, col);
}

int font_draw_fit(struct canvas* c, int style, int px, int x, int y, int max_w, const char* utf8, color_t col)
{
    if(!g_face[FONT_REGULAR])
        return 0;
    uint32_t logical[TEXT_MAX], line[TEXT_MAX];
    size_t n = text_decode(utf8, logical, TEXT_MAX - 1);
    int wanted = style;
    style = style_for(style, logical, n);
    if(wanted == FONT_GLOW && style != wanted)
        return 0;
    size_t len = lay_out(logical, n, 0, line);
    if(max_w > 0 && width_of(style, px, line, len) > max_w)
    {
        /* The longest beginning that fits with the ellipsis, cut in the
           order the text reads: kept fits, kept + 1 does not. */
        size_t kept = 0, over = n;
        while(over - kept > 1)
        {
            size_t mid = (kept + over) / 2;
            if(width_of(style, px, line, lay_out(logical, mid, 1, line)) <= max_w)
                kept = mid;
            else
                over = mid;
        }
        while(kept > 0 && logical[kept - 1] == ' ')
            kept--;
        len = lay_out(logical, kept, 1, line);
    }
    int pen = 0;
    for(size_t i = 0; i < len; i++)
    {
        const struct glyph* g = glyph(style, px, line[i]);
        draw_glyph(c, g, x + ((pen + 32) >> 6), y, style == FONT_SIGNS || style == FONT_GLOW ? signs_colour(g->cp, col) : col);
        pen += g->advance;
    }
    return (pen + 32) >> 6;
}
