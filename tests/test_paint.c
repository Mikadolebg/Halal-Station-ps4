/* The large strokes, against what they should give, and the pictures made
   of others. */
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "crew.h"
#include "maker.h"
#include "paint.h"

#define W 203
#define H 97

static struct canvas new_canvas(int w, int h, unsigned seed)
{
    struct canvas c = {malloc((size_t)w * (size_t)h * 4), w, h, w};
    for(int i = 0; i < w * h; i++)
        c.px[i] = 0xff000000u | (uint32_t)rand_r(&seed) >> 4;
    return c;
}

/* No more than most between two colours, part by part. */
static int near(uint32_t a, uint32_t b, int most)
{
    for(int k = 0; k < 32; k += 8)
        if(abs((int)(a >> k & 255) - (int)(b >> k & 255)) > most)
            return 0;
    return 1;
}

static void test_changes(void)
{
    struct canvas a = new_canvas(W, H, 1), b = new_canvas(W, H, 2), c = new_canvas(W, H, 3);
    int wrong = 0;
    for(int t = 0; t <= 256; t += 32)
    {
        paint_mix(&c, &a, &b, t);
        for(int i = 0; i < W * H; i++)
            wrong += !near(c.px[i], sprite_mix(a.px[i], b.px[i], (unsigned)t), 1);
    }
    paint_copy(&c, &a);
    CHECK(memcmp(c.px, a.px, W * H * 4) == 0);
    /* At both ends of a change there is the one, then the other; between
       them, nothing else. */
    for(int k = 0; k < 4; k++)
        for(int t = 0; t <= 4; t++)
        {
            if(k == 0)
                paint_dissolve(&c, &a, &b, (float)t / 4, 6);
            else if(k == 1)
                paint_wipe(&c, &a, &b, (float)t / 4);
            else
                paint_sweep(&c, &a, &b, (float)t / 4, 6, k == 2 ? 1 : -1);
            int from_a = 0, from_b = 0;
            for(int i = 0; i < W * H; i++)
                from_a += c.px[i] == a.px[i], from_b += c.px[i] == b.px[i];
            wrong += from_a + from_b < W * H || (t == 0 && from_a < W * H) || (t == 4 && from_b < W * H);
        }
    CHECK_EQ_INT(wrong, 0);
    free(a.px), free(b.px), free(c.px);
}

static void test_over_the_edge(void)
{
    struct canvas c = new_canvas(W, H, 4), plain = new_canvas(40, 30, 5);
    struct sprite s = {40, 30, 0, plain.px, NULL}, soft = {W / 8 + 1, H / 8 + 1, 1, calloc(4, (W / 8 + 1) * (H / 8 + 1)), NULL};
    static const int at[] = {-60, -39, -7, 0, 90, W - 20, W, W + 9};
    for(size_t i = 0; i < sizeof(at) / sizeof(at[0]); i++)
        for(size_t k = 0; k < sizeof(at) / sizeof(at[0]); k++)
        {
            paint_sprite(&c, &s, at[i], at[k], 256 - (int)(i * 30));
            paint_shadow(&c, (float)at[i], (float)at[k], 50, 20, 8, 12, RGBA(0, 0, 0, 90));
            paint_down(&c, at[i], at[k], 60, 40, RGBA(255, 0, 0, 0), RGBA(0, 0, 255, 255));
            paint_across(&c, at[i], at[k], 60, 40, RGBA(255, 0, 0, 200), 0);
            paint_glow(&c, (float)at[i], (float)at[k], 70, 30, RGBA(9, 200, 30, 120));
            struct canvas part = paint_part(&c, at[i], at[k], 50, 50);
            CHECK(part.w >= 0 && part.h >= 0 && part.w <= 50 && part.h <= 50);
            canvas_clear(&part, 0);
        }
    struct canvas wide = new_canvas(W / 8 * 8 + 8, H, 6);
    soft.w = wide.w / 8;
    for(int i = 0; i < soft.w * soft.h; i++)
        soft.px[i] = RGB(100, 150, 200);
    for(size_t i = 0; i < sizeof(at) / sizeof(at[0]); i++)
        paint_glass(&wide, &soft, (float)at[i], (float)at[i] / 3, 120, 60, 20, 0, 256);
    /* Glass without a tint over one colour is that colour, but its edge. */
    paint_glass(&wide, &soft, 10, 10, 160, 80, 20, 0, 256);
    CHECK(near(wide.px[50 * wide.w + 90], RGB(100, 150, 200), 1));
    CHECK_EQ_INT(paint_blur(&soft, 3), 0);
    CHECK(near(soft.px[soft.w * 3 + 5], RGB(100, 150, 200), 1));
    free(c.px), free(plain.px), free(soft.px), free(wide.px);
}

/* An image of one colour, or one that is on its way. */
static int load(const char* name, struct sprite* out)
{
    if(!strcmp(name, "later"))
        return 0;
    if(strcmp(name, "red"))
        return -1;
    *out = (struct sprite){320, 180, 1, malloc(320 * 180 * 4), NULL};
    for(int i = 0; i < 320 * 180; i++)
        out->px[i] = RGB(200, 20, 30);
    return 1;
}

static void test_recipes(void)
{
    char recipe[RECIPE_MOST];
    struct sprite s;
    struct card k = {.w = 100, .h = 60, .r = 10, .shade = 20, .shade_col = RGBA(0, 0, 0, 100), .line_w = 1, .line = RGBA(255, 255, 255, 90)};
    recipe_card(recipe, &k, "red");
    CHECK(maker_knows(recipe) && !maker_knows("red"));
    CHECK_EQ_INT(maker_make(recipe, &s, load), 1);
    int m = card_margin(&k);
    CHECK(s.w == 100 + 2 * m && s.h == 60 + 2 * m && !s.opaque);
    CHECK(near(s.px[s.h / 2 * s.w + s.w / 2], RGB(200, 20, 30), 1)); /* its middle */
    CHECK(s.px[0] >> 24 < 3);                                       /* nothing in its corner */
    CHECK(s.px[(m + 60 + 6) * s.w + s.w / 2] >> 24 > 20);           /* a shade under it */
    sprite_free(&s);
    k.whole = 1;
    recipe_card(recipe, &k, "red");
    CHECK_EQ_INT(maker_make(recipe, &s, load), 1);
    sprite_free(&s);
    recipe_card(recipe, &k, "later");
    CHECK_EQ_INT(maker_make(recipe, &s, load), 0);
    recipe_card(recipe, &k, "none");
    CHECK_EQ_INT(maker_make(recipe, &s, load), -1);
    for(int p = PLATE_DAY; p <= PLATE_BLOCKS; p++)
    {
        recipe_plate(recipe, p, "red", RGB(1, 2, 3));
        int rc = maker_make(recipe, &s, load);
        CHECK(rc == (p == PLATE_ROOM || p == PLATE_ART ? -1 : 1)); /* these two want images of the size of the screen */
        CHECK(rc != 1 || (s.w == 1920 && s.h == 1080 && s.opaque));
        sprite_free(&s);
    }
    recipe_plate(recipe, PLATE_FLAT, NULL, RGB(10, 200, 40));
    recipe_soft(recipe, recipe);
    CHECK_EQ_INT(maker_make(recipe, &s, load), 1);
    CHECK(s.w == 240 && s.h == 135 && near(s.px[500], RGB(10, 200, 40), 1));
    sprite_free(&s);
    recipe_plate(recipe, PLATE_FLAT, NULL, RGB(10, 200, 40));
    recipe_calm(recipe, recipe, RGBA(0, 0, 0, 128));
    CHECK_EQ_INT(maker_make(recipe, &s, load), 1);
    CHECK(s.w == 1920 && near(s.px[9000], RGB(5, 100, 20), 2));
    sprite_free(&s);
    static const char* const bad[] = {"=", "=card", "=card 1 2", "=card 0 0 0 0 0 0 0 0 red", "=card 99999 9 0 0 0 0 0 0 red", "=plate", "=calm", "=soft red", "red"};
    for(size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
        CHECK_EQ_INT(maker_make(bad[i], &s, load), -1);
}

int main(void)
{
    test_changes();
    CHECK_EQ_INT(crew_start(3), 0);
    test_changes();
    test_over_the_edge();
    test_recipes();
    crew_stop();
    return check_report("test_paint");
}
