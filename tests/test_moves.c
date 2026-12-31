/* The app as one sees it, with images that take their time as they do on
   the console: nothing that was there goes out, nothing comes late, and
   nothing jumps. TEST ROOT GEN. */
#include "app_bench.h"

#include <sys/stat.h>
#include <sys/wait.h>

#include "theme.h"

extern int gallery_lag_us;
extern char gallery_missed[];

#define FRAME_US 16000

static int g_holes, g_frames, g_waited;

/* A frame as the console makes it, at its own pace: what is drawn must
   have all of its images. */
static void see(struct input* in, const char* what)
{
    frame(in);
    if(!app_ready(&g))
    {
        usleep(FRAME_US / 4);
        return;
    }
    if(g.moved || g.opened < 1)
    {
        int turning = g.turn.from < 0 && g.turn.came <= 0; /* it waits, and shows nothing yet */
        app_draw(&g, &g_screen);
        g_frames++;
        g_waited += turning;
        if(gallery_missing() && !turning && g.opened >= 1)
        {
            printf("%s, %s: %d images missing, %s\n", theme.id, what, gallery_missing(), gallery_missed);
            g_holes++;
        }
    }
    usleep(FRAME_US);
}

static void look(int ms, const char* what)
{
    for(; ms > 0; ms -= 16)
        see(&(struct input){0}, what);
}

static void hit(enum key k, int ms, const char* what)
{
    see(&(struct input){.keys = {{.key = k}}, .n = 1}, what);
    look(ms, what);
}

/* What one does in the first minute, in that theme. */
static void walk(int id)
{
    begin(NULL);
    snprintf(g.state.theme, sizeof(g.state.theme), "%s", themes[id].id);
    state_save(&g.state);
    begin(NULL);
    CHECK_EQ_INT(theme_used(), id);
    for(int i = 0; i < 400 && !app_ready(&g); i++)
        see(&(struct input){0}, "the start");
    CHECK(app_ready(&g));
    look(1500, "the first screen");
    hit(KEY_RIGHT, 300, "the next app");
    hit(KEY_RIGHT, 60, "the one after");
    hit(KEY_LEFT, 60, "back");
    hit(KEY_LEFT, 500, "the first app");
    hit(KEY_SQUARE, 700, "its page");
    hit(KEY_RIGHT, 200, "a picture of it");
    hit(KEY_CIRCLE, 700, "out of its page");
    for(int i = 0; i < VIEW_COUNT; i++)
        hit(KEY_R1, 700, "the next view");
    hit(KEY_L1, 60, "a view, quickly");
    hit(KEY_L1, 60, "another");
    hit(KEY_L1, 700, "and another");
    hit(KEY_CIRCLE, 500, "the apps");
}

static void test_nothing_missing(int from, int to)
{
    put_app("QRAN00001", "01.10");
    shelf_scan();
    g_slow = 1;
    gallery_lag_us = 40000;
    for(int id = from; id < to; id++)
        walk(id);
    g_slow = gallery_lag_us = 0;
    CHECK_EQ_INT(g_holes, 0);
    printf("test_moves: %d frames seen, %d of them waiting\n", g_frames, g_waited);
}

/* News of the network change what is said, and not where one is. */
static void test_news(void)
{
    begin(NULL);
    wait_ms(1500);
    press(KEY_RIGHT);
    g.home.slide[1] = 1;
    struct home was = g.home;
    for(int i = 0; i < 3; i++)
    {
        pthread_mutex_lock(&g_shelf.lock);
        g_shelf.changed = 1;
        pthread_mutex_unlock(&g_shelf.lock);
        frame(&(struct input){0});
    }
    CHECK(memcmp(&g.home.open, &was.open, sizeof(was.open)) == 0 && g.home.slide[1] == 1 && g.home.chosen == 1);
    press(KEY_LEFT);
}

/* The first time, one looks around: nothing is asked. */
static void test_first_time(void)
{
    put_app("QRAN00001", "01.00");
    shelf_scan();
    unlink(HALAL_STATE);
    pthread_mutex_lock(&g_shelf.lock);
    g_shelf.news = NEWS_FRESH;
    pthread_mutex_unlock(&g_shelf.lock);
    begin(NULL);
    g_update = (struct update_status){.state = UPDATE_FOUND, .version = "9.9.9", .bytes = 1000000};
    wait_ms(6000);
    CHECK(!notice_open(&g.notice));
    press(KEY_OPTIONS);
    press(KEY_CIRCLE);
    wait_ms(2000);
    CHECK(!notice_open(&g.notice));
    g_update.asked = 1; /* one looked for it */
    wait_ms(300);
    CHECK(notice_open(&g.notice) && g.notice.kind == NOTICE_STATION);
    /* The second time, it is told. */
    begin(NULL);
    wait_ms(6000);
    CHECK(notice_open(&g.notice) && g.notice.kind == NOTICE_APPS);
    pthread_mutex_lock(&g_shelf.lock);
    g_shelf.news = NEWS_NONE;
    pthread_mutex_unlock(&g_shelf.lock);
}

/* The colour in the middle of the picture of each theme. */
static void sample(uint32_t out[THEME_COUNT])
{
    for(int i = 0; i < THEME_COUNT; i++)
    {
        int x, y;
        chooser_middle(i, &x, &y);
        out[i] = g_screen.px[(size_t)(y + 36) * SCREEN_W + (size_t)(x + 50)];
    }
}

/* However fast one goes from a theme to the next, their pictures stay as
   they are, and the screen goes from what it was to what it will be without
   a jump. */
static void test_theme_after_theme(void)
{
    uint32_t was[THEME_COUNT], now[THEME_COUNT];
    begin(NULL);
    wait_ms(1500);
    press(KEY_R1);
    press(KEY_R1);
    wait_ms(1200);
    draw();
    sample(was);
    uint32_t* before = malloc((size_t)SCREEN_W * SCREEN_H * 4);
    int worst = 0, known[THEME_COUNT];
    for(int k = 0; k < THEME_COUNT; k++)
        known[k] = k != g.chooser.chosen;
    for(int i = 0; i < 240; i++)
    {
        memcpy(before, g_screen.px, (size_t)SCREEN_W * SCREEN_H * 4);
        struct input in = {0};
        if(i % 12 == 0 && i < 100)
            in = (struct input){.keys = {{.key = i % 36 == 24 ? KEY_DOWN : KEY_RIGHT}}, .n = 1};
        frame(&in);
        app_draw(&g, &g_screen);
        sample(now);
        for(int k = 0; k < THEME_COUNT; k++)
            if(g.chooser.open[k].v == 0 && k != g.chooser.chosen) /* at rest: as it always was */
            {
                CHECK(!known[k] || now[k] == was[k]);
                was[k] = now[k];
                known[k] = 1;
            }
        /* The left edge of the screen, where there is only the background. */
        for(int y = 200; y < 900; y += 7)
        {
            uint32_t p = before[(size_t)y * SCREEN_W + 20], q = g_screen.px[(size_t)y * SCREEN_W + 20];
            for(int shift = 0; shift < 24; shift += 8)
            {
                int d = abs((int)(p >> shift & 255) - (int)(q >> shift & 255));
                worst = d > worst ? d : worst;
            }
        }
    }
    CHECK(worst < 24);
    CHECK(g.opened >= 1 && theme_used() == g.chooser.chosen);
    /* Out of there before it has settled. */
    frame(&(struct input){.keys = {{.key = KEY_LEFT}}, .n = 1});
    frame(&(struct input){.keys = {{.key = KEY_CIRCLE}}, .n = 1});
    CHECK(g.view == VIEW_HOME && theme_used() == g.chooser.chosen);
    for(int i = 0; i < 80; i++)
    {
        frame(&(struct input){0});
        app_draw(&g, &g_screen);
    }
    CHECK(g.opened >= 1);
    free(before);
}

/* A background that moves by itself: the screen is the same whether all of
   it is drawn again or only what is behind; it stops when it is to. */
static int farthest(const uint32_t* a, const uint32_t* b)
{
    int worst = 0;
    for(size_t i = 0; i < (size_t)SCREEN_W * SCREEN_H; i++)
        for(int shift = 0; shift < 24; shift += 8)
        {
            int d = abs((int)(a[i] >> shift & 255) - (int)(b[i] >> shift & 255));
            worst = d > worst ? d : worst;
        }
    return worst;
}

static int shown_in(int ms)
{
    int n = 0;
    for(; ms > 0; ms -= 16)
    {
        struct input in = {.now = g_now += 16, .dt = 0.016f};
        n += app_frame(&g, &in);
        if(g.flows || g.moved)
            app_draw(&g, &g_screen);
    }
    return n;
}

/* The app is started in that theme. */
static void begin_in(int id)
{
    begin(NULL);
    snprintf(g.state.theme, sizeof(g.state.theme), "%s", themes[id].id);
    state_save(&g.state);
    begin(NULL);
    CHECK_EQ_INT(theme_used(), id);
}

static void test_waves(void)
{
    uint32_t* light = malloc((size_t)SCREEN_W * SCREEN_H * 4);
    begin_in(THEME_WAVES);
    for(int view = 0; view < VIEW_COUNT; view++)
    {
        for(int i = 0; i < 40; i++) /* until nothing else moves */
        {
            wait_ms(64);
            draw();
        }
        int n = shown_in(1600);
        CHECK(n > 40 && n < 60);
        for(int i = 0; i < 6 && !g.taken; i++)
            shown_in(16);
        CHECK(g.taken && !g.moved);
        memcpy(light, g_screen.px, (size_t)SCREEN_W * SCREEN_H * 4);
        g.moved = 1;
        app_draw(&g, &g_screen);
        CHECK(farthest(light, g_screen.px) <= 4);
        press(KEY_R1);
    }
    /* Nobody is there; then somebody is. */
    shown_in(1000);
    g_now += 6 * 60 * 1000;
    CHECK_EQ_INT(shown_in(800), 0);
    app_back(&g);
    CHECK(shown_in(1600) > 20);
    g_now += 6 * 60 * 1000;
    CHECK_EQ_INT(shown_in(800), 0);
    press(KEY_RIGHT);
    CHECK(shown_in(1600) > 20);
    g.state.calm = 1;
    wait_ms(2000);
    draw();
    CHECK_EQ_INT(shown_in(800), 0);
    free(light);
}

/* The mean of a part of the picture of the first theme, for each colour. */
static void mean_of_first(int out[3])
{
    enum { W = 160, H = 80 };
    int left, top;
    chooser_middle(0, &left, &top);
    memset(out, 0, 3 * sizeof(int));
    for(int y = 0; y < H; y++)
        for(int x = 0; x < W; x++)
            for(int k = 0; k < 3; k++)
                out[k] += (int)(g_screen.px[(size_t)(top - H / 2 + y) * SCREEN_W + (size_t)(left - W / 2 + x)] >> (8 * k) & 255);
    for(int k = 0; k < 3; k++)
        out[k] /= W * H;
}

/* One leaves the themes: their pictures go with their page, not before. */
static void test_out_of_the_themes(int from, int to)
{
    int was[3], now[3];
    for(int id = from; id < to; id++)
    {
        begin_in(id);
        wait_ms(1500);
        press(KEY_R1);
        press(KEY_R1);
        wait_ms(800);
        draw();
        mean_of_first(was);
        frame(&(struct input){.keys = {{.key = KEY_R1}}, .n = 1});
        app_draw(&g, &g_screen);
        mean_of_first(now);
        for(int k = 0; k < 3; k++) /* it has only begun to go */
            CHECK(abs(was[k] - now[k]) < 24);
        CHECK_EQ_INT(g.view, VIEW_MENU);
        wait_ms(1200);
        CHECK(g.turn.from < 0 && g.turn.came >= 1);
    }
}

/* ------------------------------------------------------------------ */

static void first_minutes(int k)
{
    test_nothing_missing(k, k + 1);
}
static void ways_out(int k)
{
    test_out_of_the_themes(3 * k, 3 * k + 3 < THEME_COUNT ? 3 * k + 3 : THEME_COUNT);
}
static void small_ones(int k)
{
    (void)k;
    test_news();
    test_first_time();
}
static void theme_after_theme(int k)
{
    (void)k;
    test_theme_after_theme();
}
static void waves(int k)
{
    (void)k;
    test_waves();
}

/* Each part has a folder and a process of its own, and so many of them run
   at the same time. */
static const struct
{
    void (*run)(int k);
    int times;
} kParts[] = {{first_minutes, THEME_COUNT}, {waves, 1}, {theme_after_theme, 1}, {ways_out, (THEME_COUNT + 2) / 3}, {small_ones, 1}};
#define AT_ONCE 7

static int play(const char* gen, size_t part, int k)
{
    char folder[40];
    snprintf(folder, sizeof(folder), "part-%zu-%d", part, k);
    mkdir(folder, 0777);
    if(chdir(folder) != 0)
        return 1;
    bench_open(gen, ROOMY);
    kParts[part].run(k);
    bench_close();
    return check_report("test_moves, a part");
}

int main(int argc, char** argv)
{
    int bad = 0, running = 0, status;
    if(argc < 3)
        return 2;
    for(size_t p = 0; p < sizeof(kParts) / sizeof(kParts[0]); p++)
        for(int k = 0; k < kParts[p].times; k++)
        {
            for(; running >= AT_ONCE; running--)
                bad |= wait(&status) < 0 || status != 0;
            pid_t child = fork();
            if(child == 0)
                exit(play(argv[2], p, k));
            bad |= child < 0;
            running += child > 0;
        }
    for(; running > 0; running--)
        bad |= wait(&status) < 0 || status != 0;
    return bad;
}
