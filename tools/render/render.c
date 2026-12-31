/* Plays the app on a computer: reads a script of what the controller does
   and writes images of the screen, with the console's fonts.

     render FILES FONTS OUT < script

   FILES holds art.bin and catalog.bin. A line of the script:
     start [key=value ...]   a new launch: theme (its id), lang (the console's
                             number), calm, carried, first (it was
                             never opened before)
     app ID [key=value ...]  what the console has of it: here (a version),
                             offer (a version), size (MB), task, trouble (the
                             numbers of store/shelf.h), code, done (percent),
                             carried
     news N                  store/shelf.h
     update STATE WHY DONE   what is known of a later Halal Station: the
                             numbers of update/update.h, and how much of it is
                             there, in percent
     press KEY [times]       up down left right cross circle square triangle
                             l1 r1 options
     stick y ms              the right stick
     wait ms
     bench                   what each part of the screen costs
     shot NAME               OUT/NAME.ppm, everything drawn and at rest
     now NAME                the same, as it is at this frame */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "app.h"
#include "crew.h"
#include "faces.h"
#include "font.h"
#include "gallery.h"
#include "paint.h"
#include "paths.h"
#include "plates.h"
#include "shelf_parts.h"
#include "theme.h"
#include "ui.h"

#define FRAME_MS 16
#define IMAGES_BYTES (130u << 20) /* as on the console */

static struct app g_app;
static struct canvas g_screen;
static struct archive g_art, g_bundle;
static const char* g_out;
static long long g_now;
static struct update_status g_update;
/* Images of the air alone, and whole ones. */
static double g_total[2], g_worst;
static int g_drawn[2];

int clock_minutes(void)
{
    return 20 * 60 + 41;
}

static struct update_status update_told(void)
{
    return g_update;
}

static void nothing(void)
{
}

static void nothing_asked(int asked)
{
    (void)asked;
}

static int no_restart(void)
{
    return 0;
}

static const struct updates kUpdates = {update_told, nothing_asked, nothing, nothing, no_restart};

static double clock_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6;
}

static void frame(struct input* in)
{
    g_now += FRAME_MS;
    in->now = g_now;
    in->dt = FRAME_MS / 1000.0f;
    if(!app_frame(&g_app, in))
        return;
    int whole = g_app.moved;
    double t = clock_ms();
    app_draw(&g_app, &g_screen);
    t = clock_ms() - t;
    g_total[whole] += t;
    g_worst = t > g_worst ? t : g_worst;
    g_drawn[whole]++;
    gallery_wait();
}

static void wait_ms(int ms)
{
    for(; ms > 0; ms -= FRAME_MS)
        frame(&(struct input){0});
}

static int key_of(const char* name)
{
    static const char* const names[KEY_COUNT] = {"",   "up", "down", "left", "right", "cross", "circle",  "square", "triangle",
                                                 "l1", "r1", "l2",   "r2",   "l3",    "r3",    "options", "pad"};
    for(int k = 1; k < KEY_COUNT; k++)
        if(strcmp(names[k], name) == 0)
            return k;
    fprintf(stderr, "no key %s\n", name);
    exit(1);
}

static void shot(const char* name, int settled)
{
    char path[600];
    if(settled)
        wait_ms(1600);
    app_draw(&g_app, &g_screen);
    snprintf(path, sizeof(path), "%s/%s.ppm", g_out, name);
    FILE* f = fopen(path, "wb");
    if(!f)
        exit(1);
    fprintf(f, "P6\n%d %d\n255\n", SCREEN_W, SCREEN_H);
    static unsigned char rgb[SCREEN_W * SCREEN_H * 3];
    for(size_t i = 0; i < (size_t)SCREEN_W * SCREEN_H; i++)
    {
        uint32_t p = g_screen.px[i];
        rgb[3 * i] = (unsigned char)(p >> 16), rgb[3 * i + 1] = (unsigned char)(p >> 8), rgb[3 * i + 2] = (unsigned char)p;
    }
    fwrite(rgb, 1, sizeof(rgb), f);
    fclose(f);
    printf("%s: at rest %.1f ms, moving %.1f ms (%d), %.1f at worst\n", name, g_total[0] / (g_drawn[0] + 1e-9), g_total[1] / (g_drawn[1] + 1e-9), g_drawn[1], g_worst);
    memset(g_total, 0, sizeof(g_total));
    memset(g_drawn, 0, sizeof(g_drawn));
    g_worst = 0;
}

/* What the screen costs, drawn many times: all of it, a change of
   background, and showing it again. */
static void bench(void)
{
    struct app* a = &g_app;
    double t[3] = {0};
    enum { TIMES = 60 };
    for(int i = 0; i < TIMES; i++)
    {
        double at = clock_ms(), was = at;
        a->moved = 1;
        app_draw(a, &g_screen);
        t[0] += (at = clock_ms()) - was, was = at;
        app_draw(a, &g_screen);
        t[1] += (at = clock_ms()) - was, was = at;
        paint_mix(&a->layer, plates_draw(), &a->still, 100);
        t[2] += (at = clock_ms()) - was;
    }
    printf("%s: all %.2f, shown again %.2f, a mix %.2f ms\n", theme.id, t[0] / TIMES, t[1] / TIMES, t[2] / TIMES);
}

static void start(char* args)
{
    struct app_setup setup = {.console_lang = 1, .updates = &kUpdates, .state = HALAL_STATE};
    char theme[24] = "day";
    int calm = 0, first = 0;
    for(char* a = strtok(args, " \n"); a; a = strtok(NULL, " \n"))
    {
        char* value = strchr(a, '=');
        if(!value)
            continue;
        *value++ = 0;
        if(!strcmp(a, "theme")) snprintf(theme, sizeof(theme), "%s", value);
        else if(!strcmp(a, "lang")) setup.console_lang = atoi(value);
        else if(!strcmp(a, "calm")) calm = atoi(value);
        else if(!strcmp(a, "first")) first = atoi(value);
        else if(!strcmp(a, "carried")) setup.carried = atoi(value);
    }
    FILE* f = fopen(HALAL_STATE, "w");
    fprintf(f, "lang -1\ntheme %s\ncalm %d\nknown %d\n", theme, calm, !first);
    fclose(f);
    memset(&g_update, 0, sizeof(g_update));
    app_free(&g_app);
    if(app_init(&g_app, &setup) != 0)
        exit(1);
    g_app.refreshed = 1; /* nothing is asked of the network */
}

static void set_app(char* args)
{
    char* id = strtok(args, " \n");
    pthread_mutex_lock(&g_shelf.lock);
    struct slot* s = shelf_slot(id);
    struct heard* h = s ? shelf_heard(id, 1) : NULL;
    if(!h)
    {
        fprintf(stderr, "no app %s\n", id);
        exit(1);
    }
    s->task = s->here = 0;
    for(char* a = strtok(NULL, " \n"); a; a = strtok(NULL, " \n"))
    {
        char* value = strchr(a, '=');
        if(!value)
            continue;
        *value++ = 0;
        int v = atoi(value);
        if(!strcmp(a, "here")) s->here = v >= 0 && strcmp(value, "no"), s->package.build = release_build(value);
        else if(!strcmp(a, "offer")) h->live = s->known, h->live.build = release_build(value), snprintf(h->live.version, sizeof(h->live.version), "%s", value);
        else if(!strcmp(a, "size")) h->live.size = (uint64_t)v * 1000000;
        else if(!strcmp(a, "task")) s->task = v, s->total = shelf_best(s, &v)->size;
        else if(!strcmp(a, "trouble")) s->trouble = v;
        else if(!strcmp(a, "code")) s->code = (unsigned)strtoul(value, NULL, 16);
        else if(!strcmp(a, "done")) s->done = s->total * (uint64_t)v / 100;
        else if(!strcmp(a, "carried")) h->carried = *shelf_best(s, &v);
    }
    pthread_mutex_unlock(&g_shelf.lock);
}

static void run(char* line)
{
    char *command = strtok(line, " \n"), *rest = strtok(NULL, "\n");
    if(!command || command[0] == '#')
        return;
    rest = rest ? rest : command + strlen(command);
    if(!strcmp(command, "start")) start(rest);
    else if(!strcmp(command, "app")) set_app(rest);
    else if(!strcmp(command, "news")) g_shelf.news = atoi(rest);
    else if(!strcmp(command, "wait")) wait_ms(atoi(rest));
    else if(!strcmp(command, "shot")) shot(rest, 1);
    else if(!strcmp(command, "now")) shot(rest, 0);
    else if(!strcmp(command, "update"))
    {
        int part = 0;
        g_update = (struct update_status){.version = "0.9.4", .bytes = 1450000};
        sscanf(rest, "%d %d %d", &g_update.state, &g_update.why, &part);
        g_update.done = g_update.bytes * (uint64_t)part / 100;
    }
    else if(!strcmp(command, "bench")) bench();
    else if(!strcmp(command, "press"))
    {
        char key[16];
        int times = 1;
        sscanf(rest, "%15s %d", key, &times);
        for(; times > 0; times--)
        {
            struct input in = {.keys = {{.key = key_of(key)}}, .n = 1};
            frame(&in);
            wait_ms(64);
        }
    }
    else if(!strcmp(command, "stick"))
    {
        float y = 0;
        int ms = 0;
        sscanf(rest, "%f %d", &y, &ms);
        for(; ms > 0; ms -= FRAME_MS)
            frame(&(struct input){.right = {0, y}});
    }
    else
    {
        fprintf(stderr, "no command %s\n", command);
        exit(1);
    }
}

static void load_fonts(const char* folder)
{
    static const char* const files[FONT_KOREAN + 1] = {
        [FONT_REGULAR] = "SST-Roman.otf",       [FONT_MEDIUM] = "SST-Medium.otf",          [FONT_ARABIC] = "SSTArabic-Roman.otf",
        [FONT_ARABIC_MEDIUM] = "SSTArabic-Medium.otf", [FONT_JAPANESE] = "SSTJpPro-Regular.otf", [FONT_CHINESE] = "DFHEI5-SONY.ttf",
        [FONT_KOREAN] = "SCEPS4Yoongd-Medium.otf",
    };
    char path[600];
    int bad = font_init();
    for(int i = 0; i <= FONT_KOREAN; i++)
    {
        snprintf(path, sizeof(path), "%s/%s", folder, files[i]);
        bad |= font_add(i, path);
    }
    if(bad)
        fprintf(stderr, "a font is missing in %s\n", folder);
    if(faces_load(&g_art, HALAL_ROOT "/faces") != 0)
        fprintf(stderr, "the letters of a theme are missing in art.bin\n");
}

int main(int argc, char** argv)
{
    char path[600], line[1000];
    if(argc != 4)
        return 2;
    g_out = argv[3];
    mkdir(HALAL_ROOT, 0777);
    mkdir(HALAL_ROOT "/user", 0777);
    mkdir(HALAL_ROOT "/user/home", 0777);
    mkdir(HALAL_HOME, 0777);
    snprintf(path, sizeof(path), "%s/art.bin", argv[1]);
    int bad = archive_open(&g_art, path);
    snprintf(path, sizeof(path), "%s/catalog.bin", argv[1]);
    bad |= archive_open(&g_bundle, path);
    load_fonts(argv[2]);
    struct shelf_setup shelf = {.bundle = &g_bundle, .source = SHELF_SOURCE, .releases = SHELF_RELEASES, .lang = "en"};
    if(bad || shelf_open(&shelf) != 0 || gallery_open(&g_art, IMAGES_BYTES) != 0)
        return 1;
    crew_start(3);
    g_screen = (struct canvas){calloc((size_t)SCREEN_W * SCREEN_H, 4), SCREEN_W, SCREEN_H, SCREEN_W};
    while(fgets(line, sizeof(line), stdin))
        run(line);
    crew_stop();
    gallery_close();
    shelf_close();
    archive_close(&g_art);
    archive_close(&g_bundle);
    app_free(&g_app);
    free(g_screen.px);
    return 0;
}
