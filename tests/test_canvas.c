/* The shapes: never outside their canvas, the same whether one thread
   draws them or several. */
#include <stdlib.h>
#include <string.h>

#include "canvas.h"
#include "check.h"
#include "crew.h"

#define W     700
#define H     400
#define GUARD 0xdeadbeefu

static uint32_t g_px[(H + 2) * (W + 2)];
static uint32_t g_image[300 * 200];

static struct canvas fresh(void)
{
    for(size_t i = 0; i < sizeof(g_px) / sizeof(g_px[0]); i++)
        g_px[i] = GUARD;
    struct canvas c = {g_px + (W + 2) + 1, W, H, W + 2};
    canvas_clear(&c, RGB(200, 180, 160));
    return c;
}

static int guards_kept(void)
{
    for(int x = 0; x < W + 2; x++)
        if(g_px[x] != GUARD || g_px[(H + 1) * (W + 2) + x] != GUARD)
            return 0;
    for(int y = 0; y < H + 2; y++)
        if(g_px[y * (W + 2)] != GUARD || g_px[y * (W + 2) + W + 1] != GUARD)
            return 0;
    return 1;
}

/* Everything, at places and sizes that go past the edges. */
static void draw_all(struct canvas* c, unsigned seed)
{
    static const uint8_t mask[20 * 10] = {[0] = 255, [55] = 128, [199] = 255};
    srand(seed);
    for(int i = 0; i < 60; i++)
    {
        float x = (float)(rand() % 1100) - 200, y = (float)(rand() % 700) - 150, w = (float)(rand() % 900), h = (float)(rand() % 500);
        color_t col = RGBA(rand() & 255, rand() & 255, rand() & 255, rand() & 255);
        float r = (float)(rand() % 40);
        canvas_rect(c, (int)x, (int)y, (int)w, (int)h, col);
        canvas_round_rect(c, x, y, w / 2, h / 2, r, col);
        canvas_round_frame(c, x, y, w, h, r, 3, col);
        canvas_circle(c, x, y, r, col);
        canvas_ring(c, x, y, r, 4, col);
        canvas_tint(c, x, y, w / 3, h / 3, r, col, i & 1);
        canvas_shadow(c, (int)x, (int)y, (int)w, (int)h, 20, 90);
        canvas_line(c, x, y, y, x, 3, col);
        canvas_dot(c, (int)x, (int)y, col);
        canvas_mask(c, (int)x, (int)y, mask, 20, 10, 20, col);
        canvas_image(c, g_image, 300, 300, 200, (int)x, (int)y, rand() % 257);
        canvas_scaled(c, g_image, 300, 200, x, y, w, h, rand() % 257);
        float p[8] = {x, y, x + r, y + 3, x + r, y + r, x, y + r};
        canvas_polygon(c, p, 4, col);
    }
}

int main(void)
{
    static uint32_t alone[(H + 2) * (W + 2)];
    for(size_t i = 0; i < sizeof(g_image) / sizeof(g_image[0]); i++)
        g_image[i] = 0xff000000u | (uint32_t)(i * 2654435761u >> 8);
    struct canvas c = fresh();
    CHECK_EQ_INT(c.px[0], RGB(200, 180, 160));
    draw_all(&c, 5);
    CHECK(guards_kept());
    memcpy(alone, g_px, sizeof(alone));
    CHECK_EQ_INT(crew_start(3), 0);
    for(int i = 0; i < 8; i++)
    {
        c = fresh();
        draw_all(&c, 5);
        CHECK(guards_kept());
        CHECK(memcmp(alone, g_px, sizeof(alone)) == 0);
    }
    /* What a shape covers, to the pixel. */
    c = fresh();
    canvas_rect(&c, 10, 10, 5, 5, RGB(1, 2, 3));
    CHECK(c.px[10 * c.stride + 10] == RGB(1, 2, 3) && c.px[14 * c.stride + 14] == RGB(1, 2, 3));
    CHECK(c.px[15 * c.stride + 14] == RGB(200, 180, 160) && c.px[10 * c.stride + 9] == RGB(200, 180, 160));
    canvas_image(&c, g_image, 300, 300, 200, 100, 100, 256);
    CHECK(c.px[100 * c.stride + 100] == g_image[0] && c.px[299 * c.stride + 399] == g_image[300 * 200 - 1]);
    /* At its own size, a scaled image is the image. */
    canvas_scaled(&c, g_image, 300, 200, 100, 100, 300, 200, 256);
    int same = 0;
    for(int y = 0; y < 199; y++)
        for(int x = 0; x < 299; x++)
            same += c.px[(100 + y) * c.stride + 100 + x] == g_image[y * 300 + x];
    CHECK_EQ_INT(same, 199 * 299);
    float square[8] = {50, 50, 60, 50, 60, 60, 50, 60};
    canvas_polygon(&c, square, 4, RGB(9, 9, 9));
    CHECK(c.px[50 * c.stride + 50] == RGB(9, 9, 9) && c.px[59 * c.stride + 59] == RGB(9, 9, 9));
    CHECK(c.px[60 * c.stride + 59] == RGB(200, 180, 160));
    crew_stop();
    return check_report("test_canvas");
}
