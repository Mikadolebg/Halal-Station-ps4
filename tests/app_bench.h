#ifndef HALAL_APP_BENCH_H
#define HALAL_APP_BENCH_H

/* The app on a bench: the console, the network and the hands that hold the
   controller are played by the tests. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "app.h"
#include "check.h"
#include "gallery.h"
#include "i18n.h"
#include "make_package.h"
#include "paths.h"
#include "shelf_parts.h"
#include "ui.h"

int clock_minutes(void)
{
    return 61;
}

static struct app g;
static int g_slow; /* the images take the time they take */
static struct canvas g_screen;
static struct archive g_art, g_bundle;
static long long g_now = 1000;
static struct update_status g_update;
static int g_checked, g_fetched, g_restarted, g_opened, g_open_refused;

static struct update_status u_status(void)
{
    return g_update;
}
static void u_check(int asked)
{
    g_checked++;
    g_update.asked = asked;
}
static void u_fetch(void)
{
    g_fetched++;
    g_update.state = UPDATE_LOADING;
}
static void u_cancel(void)
{
    g_update.state = UPDATE_FOUND;
}
static int u_restart(void)
{
    g_restarted++;
    return 0;
}
static const struct updates kUpdates = {u_status, u_check, u_fetch, u_cancel, u_restart};

static int c_begin(const char* path, const char* title_id, const char* content_id, const char* name, int* task, unsigned* code)
{
    (void)path, (void)title_id, (void)content_id, (void)name;
    *task = 1;
    *code = 0x80990001u;
    return -1;
}
static int c_look(int task, uint64_t* done, uint64_t* total, unsigned* code)
{
    (void)task, (void)done, (void)total, (void)code;
    return -1;
}
static int c_remove(const char* title_id, unsigned* code)
{
    char path[512];
    *code = 0;
    snprintf(path, sizeof(path), HALAL_APPS "/%s/app.pkg", title_id);
    return unlink(path);
}
static int c_open(const char* title_id, unsigned* code)
{
    (void)title_id;
    *code = 0x8094000cu;
    g_opened++;
    return g_open_refused ? -1 : 0;
}
static const struct installer kInstaller = {c_begin, c_look, c_remove, c_open};

static void frame(struct input* in)
{
    in->now = g_now += 16;
    in->dt = 0.016f;
    app_frame(&g, in);
    if(!g_slow) /* what is asked for is there the next time */
        gallery_wait();
}

static inline void wait_ms(int ms)
{
    for(; ms > 0; ms -= 16)
        frame(&(struct input){0});
}

static inline void press(enum key k)
{
    frame(&(struct input){.keys = {{.key = k}}, .n = 1});
    wait_ms(500);
}

static inline void draw(void)
{
    app_draw(&g, &g_screen);
    gallery_wait();
}

static inline void put_app(const char* title_id, const char* version)
{
    char cmd[600], path[512];
    size_t len;
    uint8_t* data = make_package(title_id, version, 6000, 3, &len);
    snprintf(cmd, sizeof(cmd), "mkdir -p " HALAL_APPS "/%s", title_id);
    CHECK_EQ_INT(system(cmd), 0);
    snprintf(path, sizeof(path), HALAL_APPS "/%s/app.pkg", title_id);
    FILE* f = fopen(path, "wb");
    CHECK(f && fwrite(data, 1, len, f) == len);
    if(f)
        fclose(f);
    free(data);
}

static inline void begin(const char* gave_up)
{
    struct app_setup setup = {.state = HALAL_STATE, .console_lang = 2, .updates = &kUpdates, .gave_up = gave_up, .now = g_now};
    app_free(&g);
    memset(&g_update, 0, sizeof(g_update));
    CHECK_EQ_INT(app_init(&g, &setup), 0);
    g.refreshed = 1; /* no network here */
}

#define ROOMY ((size_t)130 << 20) /* bytes, for the images */
#define TIGHT ((size_t)24 << 20)

/* gen: the folder build/build.sh gives. images: what they may take. */
static inline void bench_open(const char* gen, size_t images)
{
    char path[600];
    CHECK_EQ_INT(system("rm -rf " HALAL_ROOT "; mkdir -p " HALAL_HOME " " HALAL_APPS " " HALAL_ROOT "/user/data"), 0);
    snprintf(path, sizeof(path), "%s/art.bin", gen);
    CHECK_EQ_INT(archive_open(&g_art, path), 0);
    snprintf(path, sizeof(path), "%s/catalog.bin", gen);
    CHECK_EQ_INT(archive_open(&g_bundle, path), 0);
    /* An address nobody answers at. */
    struct shelf_setup shelf = {.bundle = &g_bundle, .source = "http://127.0.0.1:9", .releases = "http://127.0.0.1:9", .roots = "", .lang = "en", .installer = &kInstaller};
    CHECK_EQ_INT(shelf_open(&shelf), 0);
    CHECK_EQ_INT(gallery_open(&g_art, images), 0);
    g_screen = (struct canvas){calloc((size_t)SCREEN_W * SCREEN_H, 4), SCREEN_W, SCREEN_H, SCREEN_W};
}

static inline void bench_close(void)
{
    app_free(&g);
    gallery_close();
    shelf_close();
    archive_close(&g_art);
    archive_close(&g_bundle);
    free(g_screen.px);
}

#endif
