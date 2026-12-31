#include "theme.h"

#include <string.h>

#include "font.h"

#define WHITE     RGB(0xff, 0xff, 0xff)
#define LIGHT(a)  RGBA(0xff, 0xff, 0xff, a)
#define DARK(a)   RGBA(0, 0, 0, a)

const struct theme themes[THEME_COUNT] = {
    [THEME_DAY] = {.id = "day", .name = "theme.day", .title = FONT_DAY, .strong = FONT_MEDIUM, .body = FONT_REGULAR,
                   .matter = MATTER_SHEET, .passage = PASSAGE_FADE, .round = 1,
                   .text = RGB(0x10, 0x13, 0x18), .text2 = RGB(0x5c, 0x65, 0x73), .button = RGB(0x10, 0x13, 0x18), .on_button = WHITE,
                   .tint = RGB(0x1f, 0x6f, 0xeb), .panel = WHITE, .window = WHITE, .line = RGB(0xdc, 0xe1, 0xe8), .key = RGB(0xe6, 0xe9, 0xee), .key_text = RGB(0x3c, 0x44, 0x50),
                   .good = RGB(0x0f, 0x87, 0x5b), .bad = RGB(0xc4, 0x2b, 0x3a), .dim = RGBA(0x10, 0x18, 0x28, 40),
                   .shade = RGBA(0x1a, 0x24, 0x3a, 74), .shade_far = 64, .edge = DARK(20), .edge_w = 1, .lamp = {255, 255, 255}},
    [THEME_CINEMA] = {.id = "cinema", .name = "theme.cinema", .title = FONT_MEDIUM, .strong = FONT_MEDIUM, .body = FONT_REGULAR,
                      .dark = 1, .matter = MATTER_VEIL, .passage = PASSAGE_FADE, .round = 0.6f,
                      .text = WHITE, .text2 = RGB(0xae, 0xb4, 0xbf), .button = WHITE, .on_button = RGB(0x0a, 0x0b, 0x0e),
                      .tint = WHITE, .panel = LIGHT(26), .window = RGB(0x1a, 0x1c, 0x22), .line = LIGHT(44), .key = LIGHT(40), .key_text = WHITE,
                      .good = RGB(0x6f, 0xe0, 0xa8), .bad = RGB(0xff, 0x86, 0x86), .dim = RGBA(4, 5, 7, 90),
                      .shade = DARK(190), .shade_far = 40, .edge = LIGHT(26), .edge_w = 1, .lamp = {40, 60, 120}},
    [THEME_ROOM] = {.id = "room", .name = "theme.room", .title = FONT_MEDIUM, .strong = FONT_MEDIUM, .body = FONT_REGULAR,
                    .dark = 1, .matter = MATTER_VEIL, .passage = PASSAGE_FADE, .round = 0.8f,
                    .text = RGB(0xff, 0xf8, 0xec), .text2 = RGB(0xe2, 0xd2, 0xb8), .button = RGB(0xff, 0xe3, 0xb0), .on_button = RGB(0x2c, 0x1c, 0x0a),
                    .tint = RGB(0xff, 0xc6, 0x6b), .panel = RGBA(0x16, 0x0e, 0x08, 176), .window = RGB(0x2a, 0x1c, 0x11), .line = RGBA(0xff, 0xe3, 0xb0, 50), .key = RGBA(0x16, 0x0e, 0x08, 170), .key_text = RGB(0xff, 0xf0, 0xd8),
                    .good = RGB(0xa9, 0xe5, 0xa6), .bad = RGB(0xff, 0x9d, 0x85), .dim = RGBA(0x0e, 0x08, 0x04, 90),
                    .shade = RGBA(0x0a, 0x05, 0x02, 200), .shade_far = 26, .edge = RGBA(0xff, 0xf0, 0xd8, 40), .edge_w = 1, .lamp = {255, 150, 50}},
    [THEME_PAPER] = {.id = "paper", .name = "theme.paper", .title = FONT_SERIF, .strong = FONT_TEXT, .body = FONT_TEXT,
                     .matter = MATTER_INK, .passage = PASSAGE_FADE, .round = 0,
                     .text = RGB(0x1b, 0x18, 0x14), .text2 = RGB(0x74, 0x6a, 0x5d), .button = RGB(0x1b, 0x18, 0x14), .on_button = RGB(0xf4, 0xef, 0xe4),
                     .tint = RGB(0xc6, 0x3d, 0x25), .panel = RGB(0xfa, 0xf6, 0xed), .window = RGB(0xfa, 0xf6, 0xed), .line = RGBA(0x1b, 0x18, 0x14, 84), .key = RGBA(0x1b, 0x18, 0x14, 26), .key_text = RGB(0x1b, 0x18, 0x14),
                     .good = RGB(0x2c, 0x6b, 0x45), .bad = RGB(0xb0, 0x2b, 0x1c), .dim = RGBA(0x1b, 0x18, 0x14, 20),
                     .shade = 0, .shade_far = 0, .edge = RGB(0x1b, 0x18, 0x14), .edge_w = 2, .lamp = {255, 90, 40}},
    [THEME_GLASS] = {.id = "glass", .name = "theme.glass", .title = FONT_MEDIUM, .strong = FONT_MEDIUM, .body = FONT_REGULAR,
                     .dark = 1, .matter = MATTER_GLASS, .passage = PASSAGE_FADE, .round = 1.5f,
                     .text = WHITE, .text2 = RGB(0xe6, 0xe2, 0xf6), .button = WHITE, .on_button = RGB(0x1b, 0x14, 0x3c),
                     .tint = WHITE, .panel = RGBA(0x14, 0x0f, 0x30, 78), .window = RGBA(0x18, 0x11, 0x38, 150), .line = LIGHT(62), .key = LIGHT(58), .key_text = WHITE,
                     .good = RGB(0xb6, 0xff, 0xd2), .bad = RGB(0xff, 0xc4, 0xc4), .dim = RGBA(0x0c, 0x08, 0x20, 90),
                     .shade = RGBA(0x08, 0x04, 0x20, 130), .shade_far = 52, .edge = LIGHT(70), .edge_w = 2, .lamp = {150, 60, 255}},
    [THEME_PIXEL] = {.id = "pixel", .name = "theme.pixel", .title = FONT_PIXEL, .strong = FONT_PIXEL, .body = FONT_PIXEL,
                     .dark = 1, .matter = MATTER_SQUARES, .passage = PASSAGE_SQUARES, .round = 0,
                     .text = WHITE, .text2 = RGB(0xc4, 0xd0, 0xff), .button = RGB(0xff, 0xd2, 0x3f), .on_button = RGB(0x24, 0x14, 0x40),
                     .tint = RGB(0x5b, 0xe3, 0x6b), .panel = RGB(0x18, 0x1c, 0x44), .window = RGB(0x18, 0x1c, 0x44), .line = RGB(0x4a, 0x55, 0x9c), .key = RGB(0x3a, 0x44, 0x88), .key_text = WHITE,
                     .good = RGB(0x7b, 0xf0, 0x8a), .bad = RGB(0xff, 0x7a, 0x7a), .dim = RGBA(0x0a, 0x0c, 0x24, 90),
                     .shade = 0, .shade_far = 0, .edge = WHITE, .edge_w = 6, .lamp = {80, 255, 90}},
    [THEME_SUMMIT] = {.id = "summit", .name = "theme.summit", .title = FONT_AIR, .strong = FONT_MEDIUM, .body = FONT_REGULAR,
                      .dark = 1, .matter = MATTER_VEIL, .passage = PASSAGE_FADE, .round = 0.7f,
                      .text = WHITE, .text2 = RGB(0xe4, 0xea, 0xf2), .button = WHITE, .on_button = RGB(0x16, 0x26, 0x38),
                      .tint = WHITE, .panel = RGBA(0x0a, 0x16, 0x24, 104), .window = RGB(0x14, 0x24, 0x36), .line = LIGHT(56), .key = RGBA(0x0a, 0x16, 0x24, 110), .key_text = WHITE,
                      .good = RGB(0xc2, 0xf5, 0xd5), .bad = RGB(0xff, 0xc0, 0xb4), .dim = RGBA(0x06, 0x0e, 0x18, 80),
                      .shade = RGBA(0x04, 0x0a, 0x14, 150), .shade_far = 34, .edge = LIGHT(48), .edge_w = 1, .lamp = {60, 160, 255}},
    [THEME_POSTER] = {.id = "poster", .name = "theme.poster", .title = FONT_POSTER, .strong = FONT_MEDIUM, .body = FONT_MEDIUM,
                      .matter = MATTER_BLOCK, .passage = PASSAGE_WIPE, .round = 0,
                      .text = RGB(0x0c, 0x0c, 0x0c), .text2 = RGBA(0x0c, 0x0c, 0x0c, 206), .button = RGB(0x0c, 0x0c, 0x0c), .on_button = WHITE,
                      .tint = RGB(0x0c, 0x0c, 0x0c), .panel = WHITE, .window = WHITE, .line = RGBA(0x0c, 0x0c, 0x0c, 70), .key = RGB(0x0c, 0x0c, 0x0c), .key_text = WHITE,
                      .good = RGB(0x0c, 0x0c, 0x0c), .bad = RGB(0x9a, 0x0a, 0x0a), .dim = 0,
                      .shade = 0, .shade_far = 0, .edge = RGB(0x0c, 0x0c, 0x0c), .edge_w = 6, .lamp = {255, 40, 90}},
    [THEME_WAVES] = {.id = "waves", .name = "theme.waves", .title = FONT_SIGNS, .strong = FONT_MEDIUM, .body = FONT_REGULAR,
                     .dark = 1, .matter = MATTER_VEIL, .passage = PASSAGE_FADE, .live = 1, .round = 0.4f,
                     .text = WHITE, .text2 = RGB(0xc6, 0xd9, 0xf8), .button = WHITE, .on_button = RGB(0x06, 0x26, 0x6e),
                     .tint = RGB(0x4f, 0xe0, 0xc4), .panel = RGBA(0x02, 0x10, 0x3c, 112), .window = RGB(0x0b, 0x2a, 0x78), .line = LIGHT(52), .key = RGBA(0x02, 0x10, 0x3c, 120), .key_text = WHITE,
                     .good = RGB(0x7d, 0xf2, 0xd2), .bad = RGB(0xff, 0xa8, 0xa8), .dim = RGBA(2, 8, 30, 90),
                     .shade = RGBA(0x00, 0x08, 0x26, 150), .shade_far = 30, .edge = LIGHT(60), .edge_w = 1, .lamp = {20, 90, 255}},
};

struct theme theme;
static int g_used;

void theme_use(int id)
{
    g_used = id >= 0 && id < THEME_COUNT ? id : 0;
    theme = themes[g_used];
}

int theme_used(void)
{
    return g_used;
}

int theme_find(const char* id)
{
    for(int i = 0; i < THEME_COUNT; i++)
        if(strcmp(themes[i].id, id) == 0)
            return i;
    return THEME_DAY; /* also for those of the first versions, which are gone */
}

color_t faded(color_t c, int a)
{
    a = a < 0 ? 0 : a > 255 ? 255 : a;
    return (c & 0xffffff) | ((c >> 24) * (unsigned)a / 255) << 24;
}
