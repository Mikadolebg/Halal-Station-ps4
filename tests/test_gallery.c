/* The images, unpacked while the screen asks for others. TEST ROOT GEN. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "file.h"
#include "gallery.h"
#include "paths.h"
#include "shelf.h"
#include "sprite.h"

static struct archive g_art, g_bundle;

/* path: an image that has holes, and edges one half sees through. */
static void test_damaged(const char* path)
{
    size_t len = 0;
    uint8_t* data = (uint8_t*)file_load(path, 1u << 20, &len);
    struct sprite s;
    unsigned seed = 3;
    CHECK(data != NULL);
    CHECK_EQ_INT(sprite_read(&s, data, len, 1), 0);
    CHECK(s.w == 192 && s.h == 192 && !s.opaque && s.half && s.half->w == 96);
    for(int i = 0; i < s.w * s.h; i++) /* no colour is more than its alpha */
        CHECK((s.px[i] & 255) <= s.px[i] >> 24);
    sprite_free(&s);
    uint8_t* hurt = malloc(len);
    for(int i = 0; i < 400; i++)
    {
        memcpy(hurt, data, len);
        for(int k = 0; k < 6; k++)
            hurt[(size_t)rand_r(&seed) % len] = (uint8_t)rand_r(&seed);
        if(sprite_read(&s, hurt, i % 4 ? len : (size_t)rand_r(&seed) % len, 1) == 0)
            sprite_free(&s);
    }
    free(hurt);
    free(data);
    struct archive a;
    size_t all;
    char* text = file_load(HALAL_ROOT "/bundle", 64u << 20, &all);
    for(int i = 0; text && i < 300; i++)
    {
        uint8_t bad[4096];
        size_t n = all < sizeof(bad) ? all : sizeof(bad);
        memcpy(bad, text, n);
        for(int k = 0; k < 4; k++)
            bad[(size_t)rand_r(&seed) % n] = (uint8_t)rand_r(&seed);
        file_replace(HALAL_ROOT "/hurt", bad, n, 0644);
        if(archive_open(&a, HALAL_ROOT "/hurt") == 0)
        {
            archive_find(&a, "catalog.json", &len);
            archive_close(&a);
        }
    }
    free(text);
}

int main(int argc, char** argv)
{
    char path[600], cmd[700];
    if(argc < 3)
        return 2;
    CHECK_EQ_INT(system("rm -rf " HALAL_ROOT "; mkdir -p " HALAL_HOME " " HALAL_ROOT "/user/data"), 0);
    snprintf(path, sizeof(path), "%s/art.bin", argv[2]);
    CHECK_EQ_INT(archive_open(&g_art, path), 0);
    snprintf(path, sizeof(path), "%s/catalog.bin", argv[2]);
    CHECK_EQ_INT(archive_open(&g_bundle, path), 0);
    snprintf(cmd, sizeof(cmd), "cp %s " HALAL_ROOT "/bundle", path);
    CHECK_EQ_INT(system(cmd), 0);
    snprintf(path, sizeof(path), "%s/tests/shape.webp", argv[1]);
    test_damaged(path);
    struct shelf_setup shelf = {.bundle = &g_bundle, .source = "http://127.0.0.1:9", .releases = "http://127.0.0.1:9", .roots = "", .lang = "en"};
    CHECK_EQ_INT(shelf_open(&shelf), 0);
    CHECK_EQ_INT(gallery_open(&g_art, 24u << 20), 0);
    const struct catalog* cat = shelf_catalog();
    static const char* const art[] = {"look-day.webp", "pixel-0.webp", "=card 90 60 9 12 20000000 1 40ffffff 0 look-glass.webp", "=plate 6 0 pixel-1.webp", "none.webp", "=card nothing"};
    unsigned seed = 9;
    int drawn = 0;
    for(int i = 0; i < 3000; i++)
    {
        const struct catalog_app* a = &cat->apps[(size_t)rand_r(&seed) % (size_t)cat->napps];
        const char* name = rand_r(&seed) % 2 ? art[(size_t)rand_r(&seed) % 6] : a->nscreens ? a->screens[(size_t)rand_r(&seed) % (size_t)a->nscreens].image : a->icon;
        int alpha;
        const struct sprite* s = gallery_get(name, &alpha);
        CHECK(alpha >= 0 && alpha <= 256 && (s || !alpha));
        if(s) /* it is whole, and stays for this frame */
            drawn += (int)(s->px[(size_t)s->w * (size_t)s->h - 1] >> 31) + 1;
        gallery_step(0.016f);
        if(i % 100 == 0)
            gallery_wait();
        if(i % 700 == 0)
            gallery_retry();
    }
    CHECK(drawn > 0);
    CHECK(gallery_get("none.webp", NULL) == NULL);
    gallery_close();
    shelf_close();
    archive_close(&g_art);
    archive_close(&g_bundle);
    return check_report("test_gallery");
}
