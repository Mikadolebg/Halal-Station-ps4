/* The letters made of signs, and the waves. */
#include <stdlib.h>
#include <string.h>

#include "canvas.h"
#include "check.h"
#include "input.h"
#include "signs.h"
#include "waves.h"

static void test_letters(void)
{
    static const char all[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-.:'&/+";
    static const int sizes[] = {1, 7, 30, 49, 216};
    for(size_t k = 0; k < sizeof(sizes) / sizeof(sizes[0]); k++)
        for(const char* p = all; *p; p++)
            for(int glow = 0; glow < 2; glow++)
            {
                struct signs_glyph g;
                CHECK(signs_have((uint32_t)*p));
                signs_draw(&g, (uint32_t)*p, sizes[k], glow);
                CHECK(g.bits && g.w > 0 && g.h > 0 && g.advance > 0);
                /* All of it is in there: nothing is cut at its sides. */
                int edge = 0, most = 0;
                for(int i = 0; g.bits && i < g.w * g.h; i++)
                {
                    int x = i % g.w, y = i / g.w, v = g.bits[i];
                    most = v > most ? v : most;
                    if((x == 0 || y == 0 || x == g.w - 1 || y == g.h - 1) && v > edge)
                        edge = v;
                }
                CHECK(edge < 40);
                CHECK(sizes[k] < 30 || most > (glow ? 100 : 250));
                free(g.bits);
            }
    struct signs_glyph space;
    signs_draw(&space, ' ', 100, 0);
    CHECK(!space.bits && space.advance > 0);
    CHECK(signs_have(0x2026));
    CHECK(!signs_have(0x627) && !signs_have(0xe9) && !signs_have(0));
    CHECK_EQ_INT(signs_colour('n', RGBA(1, 2, 3, 77)), RGBA(1, 2, 3, 77));
    CHECK(signs_colour('A', RGBA(1, 2, 3, 77)) >> 24 == 77 && signs_colour('A', RGB(1, 2, 3)) != RGB(1, 2, 3));
}

static struct canvas new_canvas(color_t col)
{
    struct canvas c = {malloc((size_t)SCREEN_W * SCREEN_H * 4), SCREEN_W, SCREEN_H, SCREEN_W};
    canvas_clear(&c, col);
    return c;
}

static int farthest(const struct canvas* a, const struct canvas* b)
{
    int worst = 0;
    for(size_t i = 0; i < (size_t)SCREEN_W * SCREEN_H; i++)
        for(int shift = 0; shift < 24; shift += 8)
        {
            int d = abs((int)(a->px[i] >> shift & 255) - (int)(b->px[i] >> shift & 255));
            worst = d > worst ? d : worst;
        }
    return worst;
}

static void draw_something(struct canvas* c)
{
    canvas_round_rect(c, 100, 90, 900, 700, 60, RGBA(20, 200, 90, 130));
    canvas_circle(c, 1400, 600, 300, RGB(250, 240, 10));
    canvas_rect(c, 0, 1000, SCREEN_W, 80, RGBA(255, 255, 255, 31));
}

static void test_waves(void)
{
    struct canvas ground = new_canvas(RGB(10, 40, 120)), to = new_canvas(0), other = new_canvas(0), over = new_canvas(0);
    static const double at[] = {0, 0.033, 12.5, 4000, 1e7, 3e9};
    for(size_t i = 0; i < sizeof(at) / sizeof(at[0]); i++)
    {
        waves_move(at[i]);
        waves_lay(&to, &ground, NULL, RGB(150, 210, 255), 1);
        CHECK(farthest(&to, &ground) > 30); /* one sees them */
    }
    /* A little later, they are nearly where they were. */
    waves_move(100);
    waves_lay(&to, &ground, NULL, RGB(150, 210, 255), 1);
    waves_move(100.001);
    waves_lay(&other, &ground, NULL, RGB(150, 210, 255), 1);
    CHECK(farthest(&to, &other) < 12);
    waves_lay(&other, &ground, NULL, RGB(150, 210, 255), 0);
    CHECK_EQ_INT(farthest(&ground, &other), 0);
    /* What is over them, taken off its background, then put over another. */
    struct canvas black = new_canvas(RGB(0, 0, 0)), white = new_canvas(RGB(255, 255, 255));
    draw_something(&black);
    draw_something(&white);
    waves_take_off(&over, &black, &white);
    waves_lay(&other, &ground, &over, RGB(150, 210, 255), 1);
    draw_something(&to);
    waves_move(100);
    waves_lay(&other, &ground, &over, RGB(150, 210, 255), 1);
    CHECK(farthest(&to, &other) <= 3);
    free(ground.px), free(to.px), free(other.px), free(over.px), free(black.px), free(white.px);
}

int main(void)
{
    test_letters();
    test_waves();
    return check_report("test_signs");
}
